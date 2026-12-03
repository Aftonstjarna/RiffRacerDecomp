// GCC/i386 differential harness for the recovered wsNetworkHTTP constructor.
//
// The trusted stage assembles the accepted references and links them at their
// original virtual addresses:
//   original_network_parse_object_construct_59ed70 at 0x59ed70
//   original_u32_vector_reallocate                 at 0x426800
// This harness also declares exactly the two audited shared data fixtures it
// uses: .shared_iat (4096 bytes at 0x92d000) and .shared_cookie (4 bytes at
// 0xbaabc0).  All import callbacks are controlled test doubles, not CRT, OS or
// allocator implementations.

#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// Test-only placement new; this freestanding harness has no C++ runtime.
void* operator new(size_t, void* storage) { return storage; }

using rr::recovered::U32Vector;
using rr::recovered::wsNetworkHTTP;

extern "C" {
void test_write(const char* text, unsigned length);
int test_install_fs(void* storage);
unsigned test_get_fs_head();

// The original constructor returns this in EAX; the sole caller at 0x56fb75
// stores that result.
wsNetworkHTTP* RR_RECOVERED_THISCALL
original_network_parse_object_construct_59ed70(wsNetworkHTTP* self);

// Accepted dependency: thiscall, one stack argument, RET 4.
void RR_RECOVERED_THISCALL original_u32_vector_reallocate(U32Vector* self,
                                                          uint32_t capacity);
}

extern "C" {
// Exact declared sizes.  These are test-owned, non-executable data fixtures.
__attribute__((section(".shared_iat"), used, aligned(4)))
unsigned char shared_iat[4096];

__attribute__((section(".shared_cookie"), used, aligned(4)))
uint32_t shared_cookie = 0x12345678u;
}

// ---------------------------------------------------------------------------
// Freestanding memory support (no 32-bit C/C++ runtime is linked).
// ---------------------------------------------------------------------------
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < count; ++i)
        d[i] = static_cast<unsigned char>(value);
    return destination;
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool equal_bytes(const void* first, const void* second,
                        unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(first);
    const unsigned char* b = static_cast<const unsigned char*>(second);
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) d[i] = value;
}

static uint32_t address_of(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

static uint32_t load_u32(const unsigned char* bytes, unsigned offset) {
    return static_cast<uint32_t>(bytes[offset]) |
           (static_cast<uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<uint32_t>(bytes[offset + 3]) << 24);
}

static void store_u32(unsigned char* bytes, unsigned offset, uint32_t value) {
    bytes[offset] = static_cast<unsigned char>(value);
    bytes[offset + 1] = static_cast<unsigned char>(value >> 8);
    bytes[offset + 2] = static_cast<unsigned char>(value >> 16);
    bytes[offset + 3] = static_cast<unsigned char>(value >> 24);
}

static void print_hex32(uint32_t value) {
    static const char kDigits[] = "0123456789abcdef";
    char text[8];
    for (unsigned i = 0; i < 8; ++i)
        text[i] = kDigits[(value >> (28 - 4 * i)) & 15u];
    test_write(text, 8);
}

static int fail(unsigned code) {
    test_write("FAIL ", 5);
    print_hex32(code);
    test_write("\n", 1);
    return static_cast<int>(code);
}

// ---------------------------------------------------------------------------
// Test allocator, import callbacks and ordered event log.
// ---------------------------------------------------------------------------
enum { EVENT_MAX = 64 };

struct Event {
    uint32_t kind;  // 1 operator new, 2 memmove, 3 operator delete
    uint32_t a;
    uint32_t b;
    uint32_t c;
};

static unsigned char alloc_pool[4096] __attribute__((aligned(16)));
static uint32_t alloc_top;
static Event events[EVENT_MAX];
static unsigned event_count;

static void record_event(uint32_t kind, uint32_t a, uint32_t b, uint32_t c) {
    if (event_count < EVENT_MAX) {
        Event& event = events[event_count++];
        event.kind = kind;
        event.a = a;
        event.b = b;
        event.c = c;
    }
}

extern "C" void* test_operator_new(uint32_t size) {
    const uint32_t offset = (alloc_top + 15u) & ~15u;
    if (offset > static_cast<uint32_t>(sizeof(alloc_pool)) ||
        size > static_cast<uint32_t>(sizeof(alloc_pool)) - offset) {
        return 0;
    }
    alloc_top = offset + size;
    fill_bytes(alloc_pool + offset, size, 0xc3);
    record_event(1, size, address_of(alloc_pool + offset), 0);
    return alloc_pool + offset;
}

extern "C" void test_operator_delete(void* pointer) {
    record_event(3, address_of(pointer), 0, 0);
}

extern "C" void* test_memmove(void* destination, const void* source,
                              uint32_t count) {
    record_event(2, address_of(destination), address_of(source), count);
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    const uintptr_t di = reinterpret_cast<uintptr_t>(d);
    const uintptr_t si = reinterpret_cast<uintptr_t>(s);
    if (di < si) {
        for (uint32_t i = 0; i < count; ++i) d[i] = s[i];
    } else if (di > si) {
        for (uint32_t i = count; i != 0; --i) d[i - 1] = s[i - 1];
    }
    return destination;
}

extern "C" void test_bad_alloc() { __builtin_trap(); }

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(function));
    unsigned char* p = shared_iat + offset;
    for (unsigned i = 0; i < 4; ++i)
        p[i] = static_cast<unsigned char>(raw >> (8 * i));
}

// ---------------------------------------------------------------------------
// Recovered dependency forwarding and test state.
// ---------------------------------------------------------------------------
static unsigned recovered_reallocate_calls;
static uint32_t recovered_reallocate_capacity;
static bool recovered_reallocate_bad;

namespace rr {
namespace recovered {

void RR_RECOVERED_THISCALL U32Vector::reallocate(uint32_t new_capacity) {
    ++recovered_reallocate_calls;
    recovered_reallocate_capacity = new_capacity;
    if (new_capacity != 0x20u) recovered_reallocate_bad = true;
    original_u32_vector_reallocate(this, new_capacity);
}

}  // namespace recovered
}  // namespace rr

static const unsigned kBufferBytes = 128;
static unsigned char initial_bytes[kBufferBytes] __attribute__((aligned(16)));
static unsigned char oracle_bytes[kBufferBytes] __attribute__((aligned(16)));
static unsigned char candidate_bytes[kBufferBytes] __attribute__((aligned(16)));
static unsigned char oracle_image[kBufferBytes] __attribute__((aligned(16)));
static unsigned char oracle_pool[sizeof(alloc_pool)] __attribute__((aligned(16)));

static Event oracle_events[EVENT_MAX];
static unsigned oracle_event_count;
static uint32_t oracle_alloc_top;

static uint32_t fs_storage[8] __attribute__((aligned(16)));
static uint32_t fs_expected_head;

static void reset_run() {
    alloc_top = 0;
    event_count = 0;
    recovered_reallocate_calls = 0;
    recovered_reallocate_capacity = 0;
    recovered_reallocate_bad = false;
    fill_bytes(alloc_pool, sizeof(alloc_pool), 0x5a);
}

static bool fs_state_ok() {
    if (test_get_fs_head() != fs_expected_head) return false;
    for (unsigned i = 1; i < 8; ++i)
        if (fs_storage[i] != 0xabcdef00u + i) return false;
    return true;
}

static void build_initial(unsigned seed, unsigned offset, bool stale_fields) {
    for (unsigned i = 0; i < kBufferBytes; ++i) {
        const unsigned mixed = (i * 97u + seed * 131u) ^ (seed >> 1);
        initial_bytes[i] = static_cast<unsigned char>(mixed);
    }
    if (stale_fields) {
        store_u32(initial_bytes, offset + 0x00, 0x33333333u);
        store_u32(initial_bytes, offset + 0x04, 0xdeadbeefu);
        store_u32(initial_bytes, offset + 0x08, 0x11111111u);
        store_u32(initial_bytes, offset + 0x0c, 0x22222222u);
    }
}

// Independent expectation for the final object and the untouched bytes.
static bool expected_image_ok(const unsigned char* image,
                              const unsigned char* initial, unsigned offset,
                              unsigned calls) {
    const uint32_t pool_base = address_of(alloc_pool);
    const uint32_t expected_begin = pool_base + (calls - 1u) * 0x80u;
    const unsigned char* object = image + offset;

    if (load_u32(object, 0x00) != wsNetworkHTTP::kPrimaryVtable) return false;
    if (load_u32(object, 0x04) != expected_begin) return false;
    if (load_u32(object, 0x08) != expected_begin) return false;
    if (load_u32(object, 0x0c) != expected_begin + 0x80u) return false;

    for (unsigned i = 0; i < kBufferBytes; ++i) {
        if (i >= offset && i < offset + 0x10) continue;
        if (image[i] != initial[i]) return false;
    }
    return true;
}

// Independent expectation for the ordered import events.  Every constructor
// call clears the three header words and then reallocates exactly 32 elements.
static bool expected_events_ok(const Event* log, unsigned count,
                               unsigned calls) {
    if (count != calls * 2u) return false;
    const uint32_t pool_base = address_of(alloc_pool);
    for (unsigned i = 0; i < calls; ++i) {
        const uint32_t block = pool_base + i * 0x80u;
        const Event& alloc = log[i * 2u];
        const Event& move = log[i * 2u + 1u];
        if (alloc.kind != 1 || alloc.a != 0x80u || alloc.b != block ||
            alloc.c != 0)
            return false;
        if (move.kind != 2 || move.a != block || move.b != 0 || move.c != 0)
            return false;
    }
    return true;
}

static int check_case(unsigned seed, unsigned offset, bool stale_fields,
                      unsigned calls, uint32_t cookie, bool use_constructor) {
    build_initial(seed, offset, stale_fields);
    copy_bytes(oracle_bytes, initial_bytes, kBufferBytes);
    copy_bytes(candidate_bytes, initial_bytes, kBufferBytes);

    wsNetworkHTTP* const oracle_object =
        reinterpret_cast<wsNetworkHTTP*>(oracle_bytes + offset);
    wsNetworkHTTP* const candidate_object =
        reinterpret_cast<wsNetworkHTTP*>(candidate_bytes + offset);

    // Run the accepted original from the prepared state.
    shared_cookie = cookie;
    reset_run();
    if (!fs_state_ok()) return 1;

    wsNetworkHTTP* returned = oracle_object;
    for (unsigned i = 0; i < calls; ++i) {
        returned = original_network_parse_object_construct_59ed70(
            oracle_object);
        if (returned != oracle_object) return 2;
        if (!fs_state_ok()) return 3;
        if (shared_cookie != cookie) return 4;
    }

    if (!expected_image_ok(oracle_bytes, initial_bytes, offset, calls))
        return 5;
    if (!expected_events_ok(events, event_count, calls)) return 6;

    copy_bytes(oracle_image, oracle_bytes, kBufferBytes);
    copy_bytes(oracle_pool, alloc_pool, sizeof(alloc_pool));
    oracle_event_count = event_count;
    oracle_alloc_top = alloc_top;
    for (unsigned i = 0; i < event_count; ++i) oracle_events[i] = events[i];

    // Run the recovered source from the identical prepared state.
    shared_cookie = cookie;
    reset_run();
    if (!fs_state_ok()) return 7;

    returned = candidate_object;
    if (use_constructor) {
        if (calls != 1u) return 8;
        returned = ::new (static_cast<void*>(candidate_object)) wsNetworkHTTP();
    } else {
        for (unsigned i = 0; i < calls; ++i)
            returned = candidate_object->construct();
    }
    if (returned != candidate_object) return 9;
    if (!fs_state_ok()) return 10;
    if (shared_cookie != cookie) return 11;
    if (recovered_reallocate_calls != calls) return 12;
    if (recovered_reallocate_capacity != 0x20u) return 13;
    if (recovered_reallocate_bad) return 14;

    if (!equal_bytes(candidate_bytes, oracle_image, kBufferBytes)) return 15;
    if (!equal_bytes(alloc_pool, oracle_pool, sizeof(alloc_pool))) return 16;
    if (event_count != oracle_event_count) return 17;
    for (unsigned i = 0; i < event_count; ++i) {
        if (events[i].kind != oracle_events[i].kind ||
            events[i].a != oracle_events[i].a ||
            events[i].b != oracle_events[i].b ||
            events[i].c != oracle_events[i].c)
            return 18;
    }
    if (alloc_top != oracle_alloc_top) return 19;

    if (!expected_image_ok(candidate_bytes, initial_bytes, offset, calls))
        return 20;
    if (!expected_events_ok(events, event_count, calls)) return 21;
    return 0;
}

extern "C" int test_main() {
    if (address_of(shared_iat) != 0x92d000u) return fail(0x1001);
    if (address_of(&shared_cookie) != 0xbaabc0u) return fail(0x1002);

    // The two reference routines use these exact PE IAT slots:
    //   0x92d4b4 operator new(unsigned)
    //   0x92d4a4 memmove
    //   0x92d4b0 operator delete(void*)
    //   0x92d164 std::_Xbad_alloc()
    bind_slot(0x4b4u, &test_operator_new);
    bind_slot(0x4a4u, &test_memmove);
    bind_slot(0x4b0u, &test_operator_delete);
    bind_slot(0x164u, &test_bad_alloc);

    fs_storage[0] = 0x1a2b3c4du;
    fs_expected_head = fs_storage[0];
    for (unsigned i = 1; i < 8; ++i) fs_storage[i] = 0xabcdef00u + i;
    if (test_install_fs(fs_storage) != 0) return fail(0x1003);
    if (!fs_state_ok()) return fail(0x1004);

    unsigned case_index = 0;

    // Deterministic byte prefills at the normal 16-aligned object offset.
    for (unsigned seed = 0; seed < 48; ++seed, ++case_index) {
        const int code = check_case(seed, 16, false, 1,
                                    0x8f1bbcdcu ^ (seed * 0x01010101u),
                                    false);
        if (code != 0) return fail(0x2000u + (case_index << 8) + code);
    }

    // Object alignments from 0 to 15 (4-byte steps) and varied prefill.
    static const unsigned kOffsets[] = {0,  4,  8,  12, 20, 24, 28, 32,
                                        48, 64, 80, 96, 100, 104};
    for (unsigned i = 0;
         i < static_cast<unsigned>(sizeof(kOffsets) / sizeof(kOffsets[0]));
         ++i, ++case_index) {
        const int code = check_case(1000u + i, kOffsets[i], false, 1,
                                    0xffffffffu - i, false);
        if (code != 0) return fail(0x3000u + (case_index << 8) + code);
    }

    // Stale vtable/pointer words must be overwritten without being freed.
    for (unsigned i = 0; i < 6; ++i, ++case_index) {
        const int code = check_case(2000u + i, kOffsets[i * 2u], true, 1,
                                    0x01020304u + i, false);
        if (code != 0) return fail(0x4000u + (case_index << 8) + code);
    }

    // Repeated construction: fields reset, old block leaked, new block taken.
    for (unsigned i = 0; i < 4; ++i, ++case_index) {
        const unsigned calls = 2u + (i & 1u);
        const int code = check_case(3000u + i, kOffsets[i], true, calls,
                                    0x55667788u + i, false);
        if (code != 0) return fail(0x5000u + (case_index << 8) + code);
    }

    // All-zero and all-ones prefills.
    for (unsigned pattern = 0; pattern < 2; ++pattern, ++case_index) {
        build_initial(4000u + pattern, 16, false);
        fill_bytes(initial_bytes, kBufferBytes, pattern == 0 ? 0x00 : 0xff);
        copy_bytes(oracle_bytes, initial_bytes, kBufferBytes);
        copy_bytes(candidate_bytes, initial_bytes, kBufferBytes);

        wsNetworkHTTP* const oracle_object =
            reinterpret_cast<wsNetworkHTTP*>(oracle_bytes + 16);
        wsNetworkHTTP* const candidate_object =
            reinterpret_cast<wsNetworkHTTP*>(candidate_bytes + 16);

        shared_cookie = 0x0badf00du;
        reset_run();
        wsNetworkHTTP* returned =
            original_network_parse_object_construct_59ed70(oracle_object);
        if (returned != oracle_object || !fs_state_ok()) return fail(0x6001);
        if (!expected_image_ok(oracle_bytes, initial_bytes, 16, 1))
            return fail(0x6002);
        if (!expected_events_ok(events, event_count, 1)) return fail(0x6003);
        copy_bytes(oracle_image, oracle_bytes, kBufferBytes);
        copy_bytes(oracle_pool, alloc_pool, sizeof(alloc_pool));

        reset_run();
        returned = candidate_object->construct();
        if (returned != candidate_object || !fs_state_ok())
            return fail(0x6004);
        if (!equal_bytes(candidate_bytes, oracle_image, kBufferBytes))
            return fail(0x6005);
        if (!equal_bytes(alloc_pool, oracle_pool, sizeof(alloc_pool)))
            return fail(0x6006);
        if (!expected_image_ok(candidate_bytes, initial_bytes, 16, 1))
            return fail(0x6007);
        if (!expected_events_ok(events, event_count, 1))
            return fail(0x6008);
    }

    // The idiomatic constructor path must match the original as well.
    for (unsigned i = 0; i < 4; ++i, ++case_index) {
        const int code = check_case(5000u + i, kOffsets[i * 3u], i != 0u, 1,
                                    0x31415926u + i, true);
        if (code != 0) return fail(0x7000u + (case_index << 8) + code);
    }

    if (!fs_state_ok()) return fail(0x8001);
    test_write("PASS: wsNetworkHTTP constructor differential cases\n", 51);
    return 0;
}
