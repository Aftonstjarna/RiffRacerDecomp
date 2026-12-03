#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Original reference oracle.  The accepted assembly at VA 0x0055BE40 is a
// thiscall factory: ECX = decoder context, plain RET, caller-pushed dword not
// read by the body.
// ---------------------------------------------------------------------------
extern "C" rr::recovered::DecodeWorker* RR_THISCALL
original_decode_worker_create(rr::recovered::DecodeWorkerContext* context);

extern "C" void test_write(const char*, unsigned);

// ---------------------------------------------------------------------------
// Engine-wide readiness flag read by the original at VA 0x00BFCD24.  The
// recovered routine reads a portable engine global; the test sets both that
// global and the original's fixed fixture word before each call so the two
// implementations observe the same value.
// ---------------------------------------------------------------------------
extern "C" { uint32_t g_decode_worker_ready; }

// Audited shared test fixtures: non-executable, test-owned data only.
__attribute__((section(".shared_iat"), used, aligned(4)))
unsigned char shared_iat[4096] = {};

__attribute__((section(".shared_globals"), used, aligned(4)))
unsigned char shared_globals[0x1f000] = {};

namespace {

typedef rr::recovered::DecodeWorker Worker;
typedef rr::recovered::DecodeWorkerContext Context;

const size_t kObjectBytes = rr::recovered::kDecodeWorkerObjectBytes;
const size_t kFlagOffset = rr::recovered::kDecodeWorkerCreatedOffset;

unsigned char object_storage[kObjectBytes] __attribute__((aligned(16)));

Worker* object() { return reinterpret_cast<Worker*>(object_storage); }
Context context_a;
Context context_b;

// Trace shared by every controlled dependency.
struct Trace {
    unsigned alloc_calls;
    size_t alloc_size;
    unsigned free_calls;
    void* free_arg;
    unsigned construct_calls;
    unsigned initialize_calls;
    unsigned destroy_calls;
    Worker* construct_this;
    Worker* initialize_this;
    Worker* destroy_this;
    Context* construct_context;
    unsigned order_count;
    unsigned char order[8];
};

Trace trace;
int allocation_succeeds = 1;
int initialize_result = 1;

void trace_reset() {
    trace.alloc_calls = 0;
    trace.alloc_size = 0;
    trace.free_calls = 0;
    trace.free_arg = 0;
    trace.construct_calls = 0;
    trace.initialize_calls = 0;
    trace.destroy_calls = 0;
    trace.construct_this = 0;
    trace.initialize_this = 0;
    trace.destroy_this = 0;
    trace.construct_context = 0;
    trace.order_count = 0;
    for (unsigned i = 0; i < 8; ++i) trace.order[i] = 0;
}

void push_order(unsigned char step) {
    if (trace.order_count < 8) trace.order[trace.order_count++] = step;
}

// Controlled CRT allocator.  Both the recovered source and the accepted
// original import slot 0x0092D39C reach this callback.
extern "C" void* malloc(size_t bytes) {
    ++trace.alloc_calls;
    trace.alloc_size = bytes;
    if (!allocation_succeeds) return 0;
    return object_storage;
}

extern "C" void free(void* block) {
    ++trace.free_calls;
    trace.free_arg = block;
    push_order(4);
}

// No 32-bit C/C++ runtime is linked; provide the small support routines GCC
// might emit.  They are also useful for the byte comparisons below.
extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* out = static_cast<unsigned char*>(destination);
    while (count-- != 0) *out++ = static_cast<unsigned char>(value);
    return destination;
}

extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* out = static_cast<unsigned char*>(destination);
    const unsigned char* in = static_cast<const unsigned char*>(source);
    while (count-- != 0) *out++ = *in++;
    return destination;
}

void fill_object(uint32_t preexisting_flag) {
    for (size_t i = 0; i < kObjectBytes; ++i)
        object_storage[i] = static_cast<unsigned char>((i * 37u + 11u) & 0xffu);
    uint32_t* flag = reinterpret_cast<uint32_t*>(object_storage + kFlagOffset);
    *flag = preexisting_flag;
}

uint32_t object_flag() {
    return *reinterpret_cast<const uint32_t*>(object_storage + kFlagOffset);
}

bool object_unchanged(const unsigned char* snapshot) {
    for (size_t i = 0; i < kObjectBytes; ++i)
        if (object_storage[i] != snapshot[i]) return false;
    return true;
}

bool object_unchanged_except_flag(const unsigned char* snapshot) {
    for (size_t i = 0; i < kObjectBytes; ++i) {
        if (i >= kFlagOffset && i < kFlagOffset + 4) continue;
        if (object_storage[i] != snapshot[i]) return false;
    }
    return true;
}

Context* context_for(int kind) {
    if (kind == 1) return &context_a;
    if (kind == 2) return &context_b;
    return 0;
}

void set_original_ready(uint32_t value) {
    *reinterpret_cast<uint32_t*>(shared_globals + 0xcd24) = value;
}

uint32_t original_ready() {
    return *reinterpret_cast<const uint32_t*>(shared_globals + 0xcd24);
}

// Results both implementations are expected to expose for the branches the
// oracle can safely execute.
struct Result {
    Worker* returned;
    unsigned alloc_calls;
    size_t alloc_size;
    unsigned free_calls;
    unsigned construct_calls;
    unsigned initialize_calls;
    unsigned destroy_calls;
    uint32_t ready_after;   // the gate global observed after the call
    uint32_t created_flag;  // object dword at +0x6EDC after the call
    int status;
};

Result make_result(Worker* returned) {
    Result result;
    result.returned = returned;
    result.alloc_calls = trace.alloc_calls;
    result.alloc_size = trace.alloc_size;
    result.free_calls = trace.free_calls;
    result.construct_calls = trace.construct_calls;
    result.initialize_calls = trace.initialize_calls;
    result.destroy_calls = trace.destroy_calls;
    result.ready_after = g_decode_worker_ready;
    result.created_flag = object_flag();
    result.status = 0;
    return result;
}

Result run_recovered(uint32_t ready, int alloc_ok, int init_result,
                     int context_kind, uint32_t preexisting_flag) {
    fill_object(preexisting_flag);
    unsigned char snapshot[kObjectBytes];
    for (size_t i = 0; i < kObjectBytes; ++i) snapshot[i] = object_storage[i];

    g_decode_worker_ready = ready;
    allocation_succeeds = alloc_ok;
    initialize_result = init_result;
    trace_reset();

    Context* context = context_for(context_kind);
    Worker* returned = Worker::create(context);

    Result result = make_result(returned);

    if (ready == 0) {
        if (returned != 0 || trace.alloc_calls != 0 ||
            trace.construct_calls != 0 || trace.initialize_calls != 0 ||
            trace.destroy_calls != 0 || trace.free_calls != 0 ||
            trace.order_count != 0 || g_decode_worker_ready != 0 ||
            !object_unchanged(snapshot)) {
            result.status = 1;
        }
        return result;
    }

    if (!alloc_ok) {
        if (returned != 0 || trace.alloc_calls != 1 ||
            trace.alloc_size != kObjectBytes ||
            trace.construct_calls != 0 || trace.initialize_calls != 0 ||
            trace.destroy_calls != 0 || trace.free_calls != 0 ||
            trace.order_count != 0 || g_decode_worker_ready != ready ||
            !object_unchanged(snapshot)) {
            result.status = 2;
        }
        return result;
    }

    if (init_result == 1) {
        if (returned != object() || trace.alloc_calls != 1 ||
            trace.alloc_size != kObjectBytes ||
            trace.construct_calls != 1 || trace.construct_this != object() ||
            trace.construct_context != context ||
            trace.initialize_calls != 1 || trace.initialize_this != object() ||
            trace.destroy_calls != 0 || trace.free_calls != 0 ||
            trace.order_count != 2 || trace.order[0] != 1 ||
            trace.order[1] != 2 || object_flag() != 1 ||
            g_decode_worker_ready != ready ||
            !object_unchanged_except_flag(snapshot)) {
            result.status = 3;
        }
        return result;
    }

    // initialize() returned anything other than exactly 1.
    if (returned != 0 || trace.alloc_calls != 1 ||
        trace.alloc_size != kObjectBytes ||
        trace.construct_calls != 1 || trace.construct_this != object() ||
        trace.construct_context != context ||
        trace.initialize_calls != 1 || trace.initialize_this != object() ||
        trace.destroy_calls != 1 || trace.destroy_this != object() ||
        trace.free_calls != 1 || trace.free_arg != object_storage ||
        trace.order_count != 4 || trace.order[0] != 1 ||
        trace.order[1] != 2 || trace.order[2] != 3 || trace.order[3] != 4 ||
        object_flag() != preexisting_flag || g_decode_worker_ready != ready ||
        !object_unchanged(snapshot)) {
        result.status = 4;
    }
    return result;
}

Result run_oracle(uint32_t ready, int alloc_ok, int context_kind) {
    set_original_ready(ready);
    allocation_succeeds = alloc_ok;
    trace_reset();

    Context* context = context_for(context_kind);
    Worker* returned = original_decode_worker_create(context);

    Result result = make_result(returned);
    result.ready_after = original_ready();
    result.created_flag = *reinterpret_cast<const uint32_t*>(object_storage + kFlagOffset);

    // The accepted original must not run construction helpers on these paths.
    if (trace.construct_calls != 0 || trace.initialize_calls != 0 ||
        trace.destroy_calls != 0 || trace.free_calls != 0 ||
        trace.order_count != 0) {
        result.status = 1;
    }
    return result;
}

bool same_result(const Result& a, const Result& b) {
    return a.returned == b.returned && a.alloc_calls == b.alloc_calls &&
           a.alloc_size == b.alloc_size && a.free_calls == b.free_calls &&
           a.construct_calls == b.construct_calls &&
           a.initialize_calls == b.initialize_calls &&
           a.destroy_calls == b.destroy_calls &&
           a.ready_after == b.ready_after;
}

int compare_safe_branch(uint32_t ready, int alloc_ok, int context_kind,
                        uint32_t preexisting_flag) {
    // Run the oracle first, then the recovered routine, so the oracle cannot
    // accidentally benefit from state written by the recovered routine.
    Result original = run_oracle(ready, alloc_ok, context_kind);
    if (original.status != 0) return 1;
    if (original.returned != 0) return 1;
    if (ready == 0) {
        if (original.alloc_calls != 0) return 2;
    } else {
        if (original.alloc_calls != 1 ||
            original.alloc_size != kObjectBytes)
            return 3;
    }
    if (original.free_calls != 0 || original.construct_calls != 0 ||
        original.initialize_calls != 0 || original.destroy_calls != 0)
        return 4;
    if (original.ready_after != ready) return 5;

    Result recovered = run_recovered(ready, alloc_ok, 1, context_kind,
                                     preexisting_flag);
    if (recovered.status != 0) return 6;
    if (!same_result(original, recovered)) return 7;
    if (recovered.returned != 0) return 8;
    if (recovered.ready_after != ready) return 9;
    return 0;
}

} // namespace

// Controlled helper implementations for the three un-recovered dependencies.
// ABI: construct receives ECX=object, EDX=context; initialize/destroy receive
// ECX=object; all are plain RET.
namespace rr {
namespace recovered {

void RR_FASTCALL DecodeWorker::construct(DecodeWorkerContext* context) {
    ++trace.construct_calls;
    trace.construct_this = this;
    trace.construct_context = context;
    push_order(1);
}

int RR_THISCALL DecodeWorker::initialize() {
    ++trace.initialize_calls;
    trace.initialize_this = this;
    push_order(2);
    return initialize_result;
}

void RR_THISCALL DecodeWorker::destroy() {
    ++trace.destroy_calls;
    trace.destroy_this = this;
    push_order(3);
}

} // namespace recovered
} // namespace rr

extern "C" int test_main() {
    g_decode_worker_ready = 0;

    // Bind the original's fixed malloc/free IAT slots (0x0092D39C and
    // 0x0092D3A4, both inside the 4096-byte shared fixture).
    *reinterpret_cast<void**>(shared_iat + 0x39c) =
        reinterpret_cast<void*>(&malloc);
    *reinterpret_cast<void**>(shared_iat + 0x3a4) =
        reinterpret_cast<void*>(&free);

    const uint32_t ready_values[] = {0u, 1u, 2u, 0x80000000u, 0xffffffffu};
    const int init_results[] = {0, 1, -1, 2, 0x7fffffff};
    const uint32_t flags[] = {0u, 0xdeadbeefu};

    // Full recovered-path coverage, including the success branch that the
    // accepted original cannot execute here (its constructor/destructor
    // dependencies are outside this bounded reference set).
    for (unsigned r = 0; r < 5; ++r) {
        for (int alloc_ok = 0; alloc_ok < 2; ++alloc_ok) {
            for (unsigned i = 0; i < 5; ++i) {
                for (int ctx = 0; ctx < 3; ++ctx) {
                    for (unsigned f = 0; f < 2; ++f) {
                        for (unsigned repeat = 0; repeat < 2; ++repeat) {
                            Result got = run_recovered(ready_values[r],
                                                       alloc_ok, init_results[i],
                                                       ctx, flags[f]);
                            if (got.status != 0) return 9;
                            if (ready_values[r] == 0) {
                                if (got.returned != 0 || got.alloc_calls != 0 ||
                                    got.construct_calls != 0 ||
                                    got.initialize_calls != 0 ||
                                    got.destroy_calls != 0 ||
                                    got.free_calls != 0 ||
                                    got.created_flag != flags[f])
                                    return 10;
                            } else if (!alloc_ok) {
                                if (got.returned != 0 || got.alloc_calls != 1 ||
                                    got.alloc_size != kObjectBytes ||
                                    got.construct_calls != 0 ||
                                    got.initialize_calls != 0 ||
                                    got.destroy_calls != 0 ||
                                    got.free_calls != 0 ||
                                    got.created_flag != flags[f])
                                    return 11;
                            } else if (init_results[i] == 1) {
                                if (got.returned != object() ||
                                    got.alloc_calls != 1 ||
                                    got.alloc_size != kObjectBytes ||
                                    got.construct_calls != 1 ||
                                    got.initialize_calls != 1 ||
                                    got.destroy_calls != 0 ||
                                    got.free_calls != 0 ||
                                    got.created_flag != 1)
                                    return 12;
                            } else {
                                if (got.returned != 0 || got.alloc_calls != 1 ||
                                    got.alloc_size != kObjectBytes ||
                                    got.construct_calls != 1 ||
                                    got.initialize_calls != 1 ||
                                    got.destroy_calls != 1 ||
                                    got.free_calls != 1 ||
                                    got.created_flag != flags[f])
                                    return 13;
                            }
                        }
                    }
                }
            }
        }
    }

    // Direct oracle comparison for the two original branches that can run
    // without the un-recovered constructor/destructor references.
    unsigned comparisons = 0;
    for (unsigned r = 0; r < 5; ++r) {
        for (int alloc_ok = 0; alloc_ok < 2; ++alloc_ok) {
            // A successful allocation in the original would enter 0x00589EC0,
            // which is not part of the accepted reference set; only gate and
            // allocation-failure paths are executable here.
            if (ready_values[r] != 0 && alloc_ok) continue;
            for (int ctx = 0; ctx < 3; ++ctx) {
                for (unsigned f = 0; f < 2; ++f) {
                    int status = compare_safe_branch(ready_values[r], alloc_ok,
                                                     ctx, flags[f]);
                    if (status != 0) return 100 + status;
                    ++comparisons;
                }
            }
        }
    }

    if (comparisons != 36) return 200;

    const char pass[] = "PASS: decode-worker-create oracle gate/alloc-failure "
                        "comparisons and recovered success/cleanup paths\n";
    test_write(pass, sizeof(pass) - 1);
    return 0;
}
