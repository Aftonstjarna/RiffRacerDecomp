#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// Freestanding test support.  No 32-bit C/C++ runtime library is linked.
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i != count; ++i) d[i] = s[i];
    return destination;
}
extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i != count; ++i) d[i] = static_cast<unsigned char>(value);
    return destination;
}

extern "C" void test_write(const char*, unsigned);
extern "C" riff::WorkerThreadCreateB* __attribute__((thiscall))
original_worker_thread_create_b(riff::WorkerThreadCreateB*);

// Exact test-owned fixture: all import slots used by the original live in
// [0x92d000, 0x92dfff].  The trusted linker places this section at 0x92d000.
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

namespace {

enum {
    BUFFER_SIZE = 0x1100,
    OBJECT_OFFSET = 16,
    OFF_VTABLE = 0x000,
    OFF_PRIORITY = 0x004,
    OFF_HANDLE = 0x008,
    OFF_THREAD_ID = 0x00c,
    OFF_CS = 0x010,
    OFF_EVENT1 = 0x028,
    OFF_EVENT2 = 0x02c,
    OFF_FIELD30 = 0x030,
    OFF_FIELD34 = 0x034,
    OFF_FIELD38 = 0x038,
    OFF_FIELD3C = 0x03c,
    OFF_FIELD40 = 0x040,
    OFF_FIELD44 = 0x044,
    OFF_FIELD1048 = 0x1048,
    OFF_FIELD104C = 0x104c,
    OFF_FIELD104D = 0x104d,
    WORKER_ENTRY_TOKEN = 0x0048dc50
};

struct Case {
    uint32_t seed;
    uint32_t cs_return;
    uint32_t event1;
    uint32_t event2;
    uint32_t handle;
    bool mutate_mode;
    uint32_t mode_after_begin;
    bool write_id;
    uint32_t new_id;
    int32_t priority_return;
};

struct Run {
    unsigned char actual[BUFFER_SIZE];
    unsigned char expected[BUFFER_SIZE];
    unsigned stage;
    unsigned errors;
    unsigned cs_calls;
    unsigned event_calls;
    unsigned begin_calls;
    unsigned priority_calls;
    uint32_t cs_return;
    uint32_t event1;
    uint32_t event2;
    uint32_t handle;
    uint32_t mode_after_begin;
    uint32_t new_id;
    bool mutate_mode;
    bool write_id;
    int32_t priority_return;
    int32_t seen_priority;
    uint32_t seen_handle;
};

Run* current_run;
static Run original_fixture;
static Run implementation_fixture;

inline uintptr_t address_of(const void* p) {
    return reinterpret_cast<uintptr_t>(p);
}

bool same_bytes(const unsigned char* a, const unsigned char* b, unsigned count) {
    for (unsigned i = 0; i != count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

uint32_t get_word(const unsigned char* base, unsigned offset) {
    uint32_t value = 0;
    for (unsigned i = 0; i != 4; ++i)
        value |= static_cast<uint32_t>(base[offset + i]) << (8u * i);
    return value;
}

void put_word(unsigned char* base, unsigned offset, uint32_t value) {
    for (unsigned i = 0; i != 4; ++i)
        base[offset + i] = static_cast<unsigned char>(value >> (8u * i));
}

riff::WorkerThreadCreateB* object_of(Run& run) {
    return reinterpret_cast<riff::WorkerThreadCreateB*>(
        run.actual + OBJECT_OFFSET);
}

void fill_pattern(unsigned char* bytes, uint32_t seed) {
    for (unsigned i = 0; i != BUFFER_SIZE; ++i) {
        if (seed == 0) bytes[i] = 0;
        else if (seed == 1) bytes[i] = 0xff;
        else if (seed == 2) bytes[i] = static_cast<unsigned char>(i * 37u + 11u);
        else bytes[i] = static_cast<unsigned char>((i * 73u + seed * 29u) ^ (i >> 2));
    }
}

void apply_cs_pattern(unsigned char* base, uint32_t spin) {
    for (unsigned i = 0; i != 24; ++i)
        base[OBJECT_OFFSET + OFF_CS + i] =
            static_cast<unsigned char>(0x40u + i * 3u + (spin & 0xffu));
}

void apply_post_cs_expected(unsigned char* base) {
    put_word(base, OBJECT_OFFSET + OFF_FIELD30, 0xffffffffu);
    put_word(base, OBJECT_OFFSET + OFF_FIELD34, 0xffffffffu);
    put_word(base, OBJECT_OFFSET + OFF_FIELD38, 0);
    put_word(base, OBJECT_OFFSET + OFF_FIELD3C, 0);
    put_word(base, OBJECT_OFFSET + OFF_FIELD40, 0);
    put_word(base, OBJECT_OFFSET + OFF_FIELD44, 0);
    put_word(base, OBJECT_OFFSET + OFF_FIELD1048, 0);
    base[OBJECT_OFFSET + OFF_FIELD104C] = 0;
    base[OBJECT_OFFSET + OFF_FIELD104D] = 0;
}

void prepare(Run& run, const Case& c) {
    fill_pattern(run.actual, c.seed);
    fill_pattern(run.expected, c.seed);
    run.stage = 0;
    run.errors = 0;
    run.cs_calls = 0;
    run.event_calls = 0;
    run.begin_calls = 0;
    run.priority_calls = 0;
    run.cs_return = c.cs_return;
    run.event1 = c.event1;
    run.event2 = c.event2;
    run.handle = c.handle;
    run.mode_after_begin = c.mode_after_begin;
    run.new_id = c.new_id;
    run.mutate_mode = c.mutate_mode;
    run.write_id = c.write_id;
    run.priority_return = c.priority_return;
    run.seen_priority = 0x5a5a5a5a;
    run.seen_handle = 0x5a5a5a5au;

    // These four stores precede the critical-section call in the original.
    put_word(run.expected, OBJECT_OFFSET + OFF_THREAD_ID, 0);
    put_word(run.expected, OBJECT_OFFSET + OFF_PRIORITY, 0);
    put_word(run.expected, OBJECT_OFFSET + OFF_HANDLE, 0);
    put_word(run.expected, OBJECT_OFFSET + OFF_VTABLE, 0x00a05a8cu);
}

int32_t RR_STDCALL cs_callback(void* critical_section, uint32_t spin_count) {
    Run* run = current_run;
    if (!run) return 0;
    ++run->cs_calls;
    if (run->stage != 0) ++run->errors;
    if (critical_section !=
        static_cast<void*>(run->actual + OBJECT_OFFSET + OFF_CS))
        ++run->errors;
    if (spin_count != 0x80001000u) ++run->errors;
    if (!same_bytes(run->actual, run->expected, BUFFER_SIZE)) ++run->errors;

    // Model the observable CS initialization without relying on a Windows CRT.
    apply_cs_pattern(run->actual, spin_count);
    apply_cs_pattern(run->expected, spin_count);
    apply_post_cs_expected(run->expected);
    run->stage = 1;
    return static_cast<int32_t>(run->cs_return);
}

uint32_t RR_STDCALL event_callback(void* security_attributes, int32_t manual_reset,
                                   int32_t initial_state, const char* name) {
    Run* run = current_run;
    if (!run) return 0;
    ++run->event_calls;
    if (security_attributes != 0 || manual_reset != 0 || initial_state != 0 || name != 0)
        ++run->errors;
    if (!same_bytes(run->actual, run->expected, BUFFER_SIZE)) ++run->errors;
    if (run->stage == 1) {
        run->stage = 2;
        put_word(run->expected, OBJECT_OFFSET + OFF_EVENT1, run->event1);
        return run->event1;
    }
    if (run->stage == 2) {
        run->stage = 3;
        put_word(run->expected, OBJECT_OFFSET + OFF_EVENT2, run->event2);
        return run->event2;
    }
    ++run->errors;
    return 0;
}

uint32_t RR_CDECL begin_thread_callback(void* security, uint32_t stack_size,
                                        riff::WorkerEntryFunction start_address,
                                        void* argument, uint32_t init_flag,
                                        uint32_t* thread_id) {
    Run* run = current_run;
    if (!run) return 0xffffffffu;
    ++run->begin_calls;
    if (run->stage != 3) ++run->errors;
    if (security || stack_size || init_flag) ++run->errors;
    if (address_of(reinterpret_cast<const void*>(start_address)) !=
        static_cast<uintptr_t>(WORKER_ENTRY_TOKEN))
        ++run->errors;
    if (argument != static_cast<void*>(object_of(*run))) ++run->errors;
    if (thread_id != reinterpret_cast<uint32_t*>(
            run->actual + OBJECT_OFFSET + OFF_THREAD_ID))
        ++run->errors;
    if (get_word(run->actual, OBJECT_OFFSET + OFF_HANDLE) != 0) ++run->errors;
    if (get_word(run->actual, OBJECT_OFFSET + OFF_EVENT1) != run->event1)
        ++run->errors;
    if (get_word(run->actual, OBJECT_OFFSET + OFF_EVENT2) != run->event2)
        ++run->errors;
    if (!same_bytes(run->actual, run->expected, BUFFER_SIZE)) ++run->errors;

    if (run->mutate_mode) {
        put_word(run->actual, OBJECT_OFFSET + OFF_PRIORITY,
                 run->mode_after_begin);
        put_word(run->expected, OBJECT_OFFSET + OFF_PRIORITY,
                 run->mode_after_begin);
    }
    if (run->write_id) {
        *thread_id = run->new_id;
        put_word(run->expected, OBJECT_OFFSET + OFF_THREAD_ID, run->new_id);
    }
    put_word(run->expected, OBJECT_OFFSET + OFF_HANDLE, run->handle);
    run->stage = 4;
    return run->handle;
}

int32_t RR_STDCALL set_priority_callback(uint32_t handle, int32_t priority) {
    Run* run = current_run;
    if (!run) return 0;
    ++run->priority_calls;
    if (run->stage != 4) ++run->errors;
    if (handle != run->handle) ++run->errors;
    if (!same_bytes(run->actual, run->expected, BUFFER_SIZE)) ++run->errors;
    run->seen_handle = handle;
    run->seen_priority = priority;
    run->stage = 5;
    return run->priority_return;
}

void install_callbacks() {
    *reinterpret_cast<riff::InitializeCriticalSectionFunction*>(
        oracle_iat + 0x07c) = cs_callback;
    *reinterpret_cast<riff::CreateEventAFunction*>(oracle_iat + 0x114) =
        event_callback;
    *reinterpret_cast<riff::BeginThreadExFunction*>(oracle_iat + 0x37c) =
        begin_thread_callback;
    *reinterpret_cast<riff::SetThreadPriorityFunction*>(oracle_iat + 0x0d8) =
        set_priority_callback;

    riff::worker_thread_create_b_services.initialize_critical_section =
        cs_callback;
    riff::worker_thread_create_b_services.create_event = event_callback;
    riff::worker_thread_create_b_services.begin_thread = begin_thread_callback;
    riff::worker_thread_create_b_services.set_thread_priority =
        set_priority_callback;
    riff::worker_thread_create_b_services.thread_entry =
        reinterpret_cast<riff::WorkerEntryFunction>(
            static_cast<uintptr_t>(WORKER_ENTRY_TOKEN));
}

riff::WorkerThreadCreateB* run_original(Run& run) {
    current_run = &run;
    return original_worker_thread_create_b(object_of(run));
}

riff::WorkerThreadCreateB* run_recovered(Run& run) {
    current_run = &run;
    return object_of(run)->initialize();
}

bool verify(Run& run, const Case& c, riff::WorkerThreadCreateB* result) {
    bool ok = true;
    const unsigned final_stage = c.handle == 0xffffffffu ? 4u : 5u;
    if (run.errors) ok = false;
    if (run.stage != final_stage) ok = false;
    if (run.cs_calls != 1) ok = false;
    if (run.event_calls != 2) ok = false;
    if (run.begin_calls != 1) ok = false;
    if (run.priority_calls != (c.handle == 0xffffffffu ? 0u : 1u)) ok = false;
    if (result != object_of(run)) ok = false;
    if (!same_bytes(run.actual, run.expected, BUFFER_SIZE)) ok = false;

    const uint32_t mode = c.mutate_mode ? c.mode_after_begin : 0;
    const uint32_t expected_id = c.write_id ? c.new_id : 0;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_VTABLE) != 0x00a05a8cu)
        ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_PRIORITY) != mode) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_HANDLE) != c.handle) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_THREAD_ID) != expected_id)
        ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_EVENT1) != c.event1) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_EVENT2) != c.event2) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD30) != 0xffffffffu)
        ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD34) != 0xffffffffu)
        ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD38) != 0) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD3C) != 0) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD40) != 0) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD44) != 0) ok = false;
    if (get_word(run.actual, OBJECT_OFFSET + OFF_FIELD1048) != 0) ok = false;
    if (run.actual[OBJECT_OFFSET + OFF_FIELD104C] != 0) ok = false;
    if (run.actual[OBJECT_OFFSET + OFF_FIELD104D] != 0) ok = false;

    if (c.handle != 0xffffffffu) {
        const int32_t expected_priority =
            mode == 0 ? -1 : (mode == 2 ? 1 : 0);
        if (run.seen_handle != c.handle) ok = false;
        if (run.seen_priority != expected_priority) ok = false;
    }
    return ok;
}

void write_text(const char* text) {
    unsigned length = 0;
    while (text[length]) ++length;
    test_write(text, length);
}

bool compare_run_logs(const Run& a, const Run& b) {
    return a.stage == b.stage && a.errors == b.errors &&
           a.cs_calls == b.cs_calls && a.event_calls == b.event_calls &&
           a.begin_calls == b.begin_calls &&
           a.priority_calls == b.priority_calls &&
           a.seen_priority == b.seen_priority &&
           a.seen_handle == b.seen_handle &&
           same_bytes(a.actual, b.actual, BUFFER_SIZE);
}

} // namespace

extern "C" int test_main() {
    const bool oracle_mapped =
        address_of(oracle_iat) == static_cast<uintptr_t>(0x0092d000u);
    install_callbacks();

    static const uint32_t seeds[] = {0u, 1u, 2u, 0x13579bdfu};
    static const uint32_t cs_returns[] = {0u, 1u};
    static const uint32_t event_pairs[][2] = {
        {0u, 0u},
        {0xffffffffu, 0xffffffffu},
        {0x12345678u, 0x87654321u}
    };
    static const uint32_t handles[] = {0u, 1u, 0x80000000u, 0xffffffffu};
    static const uint32_t modes[] = {
        0u, 1u, 2u, 3u, 0x7fffffffu, 0xffffffffu
    };
    static const int32_t priority_returns[] = {0, -7};

    unsigned failures = 0;
    unsigned cases = 0;

    for (unsigned si = 0; si != sizeof(seeds) / sizeof(seeds[0]); ++si)
    for (unsigned ci = 0; ci != sizeof(cs_returns) / sizeof(cs_returns[0]); ++ci)
    for (unsigned ei = 0; ei != sizeof(event_pairs) / sizeof(event_pairs[0]); ++ei)
    for (unsigned hi = 0; hi != sizeof(handles) / sizeof(handles[0]); ++hi)
    for (unsigned mi = 0; mi != sizeof(modes) / sizeof(modes[0]); ++mi)
    for (unsigned wi = 0; wi != 2; ++wi)
    for (unsigned pi = 0; pi != sizeof(priority_returns) / sizeof(priority_returns[0]); ++pi) {
        Case c;
        c.seed = seeds[si];
        c.cs_return = cs_returns[ci];
        c.event1 = event_pairs[ei][0];
        c.event2 = event_pairs[ei][1];
        c.handle = handles[hi];
        c.mutate_mode = true;
        c.mode_after_begin = modes[mi];
        c.write_id = wi != 0;
        c.new_id = 0xfedcba98u ^ (seeds[si] * 0x01010101u);
        c.priority_return = priority_returns[pi];

        prepare(implementation_fixture, c);
        riff::WorkerThreadCreateB* recovered = run_recovered(implementation_fixture);
        if (!verify(implementation_fixture, c, recovered)) ++failures;

        if (oracle_mapped) {
            prepare(original_fixture, c);
            riff::WorkerThreadCreateB* original = run_original(original_fixture);
            if (!verify(original_fixture, c, original)) ++failures;
            if (!compare_run_logs(original_fixture, implementation_fixture))
                ++failures;
        }
        ++cases;
    }

    if (cases != 2304) ++failures;
    if (failures) {
        write_text(oracle_mapped
            ? "FAIL: worker-thread-create-b differential cases\n"
            : "FAIL: worker-thread-create-b recovered model cases\n");
        return 2;
    }
    if (oracle_mapped) {
        write_text("PASS: worker-thread-create-b direct original comparisons\n");
    } else {
        write_text("LIMIT: worker-thread-create-b oracle_iat not mapped; "
                   "recovered model cases only\n");
    }
    return 0;
}
