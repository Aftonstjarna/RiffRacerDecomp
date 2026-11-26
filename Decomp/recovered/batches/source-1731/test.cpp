#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Freestanding test support.  No libc or C++ runtime is linked.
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

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

static void write_hex(uint32_t value) {
    char text[9];
    text[8] = '\n';
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned digit = (value >> (28 - i * 4)) & 0xfu;
        text[i] = static_cast<char>(digit < 10 ? '0' + digit
                                               : 'A' + digit - 10);
    }
    test_write(text, 9);
}

// ---------------------------------------------------------------------------
// Accepted original reference: 0x52c880..0x52c9a1 (290 registered bytes).
// The first entry is the exported symbol; the second is the adjacent
// _Reserve helper at 0x52c910 inside the same accepted extent.
// ---------------------------------------------------------------------------
extern "C" void RIFF_THISCALL original_request_resource_vector_reallocate(
    RequestResourceVector*, uint32_t);

typedef void (RIFF_THISCALL* EnsureSpareFunction)(RequestResourceVector*,
                                                 uint32_t);
static const EnsureSpareFunction original_request_resource_ensure_spare =
    reinterpret_cast<EnsureSpareFunction>(
        static_cast<uintptr_t>(0x52c910u));

// A local test harness may link a test-only copy of the accepted 40-byte
// range-copy helper at 0x52c9b0.  The weak marker makes full original
// reallocation execution opt-in: without that mapping the original would call
// unmapped code, so only the safe no-growth path is compared directly.
extern "C" unsigned char local_range_copy_marker[] __attribute__((weak));

// ---------------------------------------------------------------------------
// Fixed-address import fixture: exactly 4096 bytes at 0x92d000.  Only the
// slots used by these routines are bound:
//   0x92d4b0 cdecl operator delete
//   0x92d4b4 cdecl operator new
//   0x92d164 std::_Xbad_alloc (no arguments)
//   0x92d168 std::_Xlength_error(char const*)
// ---------------------------------------------------------------------------
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

enum { EVENT_CAPACITY = 512, ELEMENT_BYTES = 40, MAX_ELEMENTS = 8 };

struct ImportEvent {
    uint32_t kind; // 1 new, 2 delete
    uint32_t a;
    uint32_t b;
};

static ImportEvent events[EVENT_CAPACITY];
static unsigned event_count;
static unsigned event_overflow;

static unsigned char allocator_pool[32768] __attribute__((aligned(16)));
static uint32_t allocator_used;

static unsigned new_calls;
static unsigned delete_calls;
static unsigned bad_alloc_calls;
static unsigned length_error_calls;
static uint32_t last_new_size;
static uint32_t last_delete_address;

static unsigned helper_calls;
static uint32_t helper_first;
static uint32_t helper_last;
static uint32_t helper_destination;

static uint32_t address_of(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

static void record_event(uint32_t kind, uint32_t a, uint32_t b) {
    if (event_count < EVENT_CAPACITY) {
        ImportEvent& event = events[event_count++];
        event.kind = kind;
        event.a = a;
        event.b = b;
    } else {
        ++event_overflow;
    }
}

extern "C" void* test_operator_new(uint32_t size) {
    ++new_calls;
    last_new_size = size;
    uint32_t offset = (allocator_used + 15u) & ~15u;
    if (offset > static_cast<uint32_t>(sizeof(allocator_pool)) ||
        size > static_cast<uint32_t>(sizeof(allocator_pool)) - offset) {
        record_event(1, size, 0);
        return 0;
    }
    allocator_used = offset + size;
    for (uint32_t i = 0; i < size; ++i)
        allocator_pool[offset + i] = 0xc3;
    const uint32_t result = address_of(allocator_pool + offset);
    record_event(1, size, result);
    return allocator_pool + offset;
}

extern "C" void test_operator_delete(void* pointer) {
    ++delete_calls;
    last_delete_address = address_of(pointer);
    record_event(2, last_delete_address, 0);
}

extern "C" void test_bad_alloc() { ++bad_alloc_calls; }
extern "C" void test_length_error(const char*) { ++length_error_calls; }

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(function));
    unsigned char* p = oracle_iat + offset;
    for (unsigned i = 0; i < 4; ++i)
        p[i] = static_cast<unsigned char>(raw >> (8 * i));
}

// ---------------------------------------------------------------------------
// Integration dependencies used by the recovered members.  The range copy
// reproduces the original helper's running-destination behavior exactly; it
// is test support, not expanded recovered scope.
// ---------------------------------------------------------------------------
extern "C" uint32_t request_resource_allocate(uint32_t byte_count) {
    return address_of(test_operator_new(byte_count));
}

extern "C" void request_resource_deallocate(uint32_t address) {
    test_operator_delete(reinterpret_cast<void*>(
        static_cast<uintptr_t>(address)));
}

extern "C" void request_resource_bad_alloc() { test_bad_alloc(); }

extern "C" void request_resource_length_error(const char*) {
    test_length_error(0);
}

extern "C" uint32_t request_resource_move_range(uint32_t first,
                                                 uint32_t last,
                                                 uint32_t destination) {
    ++helper_calls;
    helper_first = first;
    helper_last = last;
    helper_destination = destination;

    uint32_t source = first;
    uint32_t target = destination;
    if (source == last) return target;
    do {
        if (target != 0) {
            const unsigned char* s = reinterpret_cast<const unsigned char*>(
                static_cast<uintptr_t>(source));
            unsigned char* d = reinterpret_cast<unsigned char*>(
                static_cast<uintptr_t>(target));
            for (unsigned i = 0; i < ELEMENT_BYTES; ++i) d[i] = s[i];
        }
        source += ELEMENT_BYTES;
        target += ELEMENT_BYTES;
    } while (source != last);
    return target;
}

// ---------------------------------------------------------------------------
// Test-owned storage and guarded vector header.
// ---------------------------------------------------------------------------
enum {
    GUARD_BYTES = 64,
    STORAGE_BYTES = GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES + GUARD_BYTES
};

static unsigned char storage[STORAGE_BYTES] __attribute__((aligned(4)));

struct GuardedHeader {
    uint32_t before;
    RequestResourceVector vector;
    uint32_t after;
};

static GuardedHeader header;
static uint32_t expected_fs_head;

struct Snapshot {
    uint32_t guard_before;
    uint32_t vector_begin;
    uint32_t vector_end;
    uint32_t vector_capacity;
    uint32_t guard_after;
    unsigned char storage_copy[STORAGE_BYTES];
    unsigned char pool_copy[sizeof(allocator_pool)];
    ImportEvent event_copy[EVENT_CAPACITY];
    unsigned event_count_copy;
    unsigned event_overflow_copy;
    unsigned new_calls_copy;
    unsigned delete_calls_copy;
    unsigned bad_alloc_calls_copy;
    unsigned length_error_calls_copy;
    uint32_t last_new_size_copy;
    uint32_t last_delete_address_copy;
};

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool bytes_equal(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i)
        if (x[i] != y[i]) return false;
    return true;
}

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) d[i] = value;
}

static void init_record(unsigned index) {
    unsigned char* p = storage + GUARD_BYTES + index * ELEMENT_BYTES;
    for (unsigned i = 0; i < ELEMENT_BYTES; ++i)
        p[i] = static_cast<unsigned char>(0x11u + index * 0x20u + i * 3u);
}

static void reset_imports() {
    event_count = 0;
    event_overflow = 0;
    new_calls = 0;
    delete_calls = 0;
    bad_alloc_calls = 0;
    length_error_calls = 0;
    last_new_size = 0xffffffffu;
    last_delete_address = 0xffffffffu;
    helper_calls = 0;
    helper_first = 0xffffffffu;
    helper_last = 0xffffffffu;
    helper_destination = 0xffffffffu;
    allocator_used = 0;
    fill_bytes(allocator_pool, sizeof(allocator_pool), 0x5a);
    fill_bytes(events, sizeof(events), 0);
}

struct CaseSpec {
    bool zero_header;
    uint32_t begin;
    uint32_t end;
    uint32_t capacity_end;
    uint32_t capacity;
    uint32_t old_size; // only for normal headers
};

static CaseSpec normal_case(uint32_t old_size, uint32_t capacity,
                            int32_t slack) {
    CaseSpec c;
    c.zero_header = false;
    c.begin = address_of(storage) + GUARD_BYTES;
    c.end = c.begin + old_size * ELEMENT_BYTES;
    c.capacity_end = c.end + static_cast<uint32_t>(slack) * ELEMENT_BYTES;
    c.capacity = capacity;
    c.old_size = old_size;
    return c;
}

static CaseSpec zero_case(uint32_t capacity) {
    CaseSpec c;
    c.zero_header = true;
    c.begin = 0;
    c.end = 0;
    c.capacity_end = 0;
    c.capacity = capacity;
    c.old_size = 0;
    return c;
}

static CaseSpec raw_case(uint32_t begin, uint32_t end, uint32_t capacity_end,
                         uint32_t capacity) {
    CaseSpec c;
    c.zero_header = false;
    c.begin = begin;
    c.end = end;
    c.capacity_end = capacity_end;
    c.capacity = capacity;
    c.old_size = 0;
    return c;
}

static void prepare(const CaseSpec& c) {
    header.before = 0xa5a5a5a5u;
    header.after = 0x5a5a5a5au;
    fill_bytes(storage, sizeof(storage), 0x5a);
    fill_bytes(storage, GUARD_BYTES, 0xa5);
    fill_bytes(storage + GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES,
               GUARD_BYTES, 0x5a);
    for (uint32_t i = 0; i < c.old_size && i < MAX_ELEMENTS; ++i)
        init_record(i);

    header.vector.begin = c.begin;
    header.vector.end = c.end;
    header.vector.capacity_end = c.capacity_end;

    reset_imports();
}

static void capture(Snapshot& s) {
    s.guard_before = header.before;
    s.vector_begin = header.vector.begin;
    s.vector_end = header.vector.end;
    s.vector_capacity = header.vector.capacity_end;
    s.guard_after = header.after;
    copy_bytes(s.storage_copy, storage, sizeof(storage));
    copy_bytes(s.pool_copy, allocator_pool, sizeof(allocator_pool));
    copy_bytes(s.event_copy, events, sizeof(events));
    s.event_count_copy = event_count;
    s.event_overflow_copy = event_overflow;
    s.new_calls_copy = new_calls;
    s.delete_calls_copy = delete_calls;
    s.bad_alloc_calls_copy = bad_alloc_calls;
    s.length_error_calls_copy = length_error_calls;
    s.last_new_size_copy = last_new_size;
    s.last_delete_address_copy = last_delete_address;
}

static bool snapshots_equal(const Snapshot& a, const Snapshot& b) {
    if (a.guard_before != b.guard_before ||
        a.vector_begin != b.vector_begin || a.vector_end != b.vector_end ||
        a.vector_capacity != b.vector_capacity ||
        a.guard_after != b.guard_after ||
        a.event_count_copy != b.event_count_copy ||
        a.event_overflow_copy != b.event_overflow_copy ||
        a.new_calls_copy != b.new_calls_copy ||
        a.delete_calls_copy != b.delete_calls_copy ||
        a.bad_alloc_calls_copy != b.bad_alloc_calls_copy ||
        a.length_error_calls_copy != b.length_error_calls_copy ||
        a.last_new_size_copy != b.last_new_size_copy ||
        a.last_delete_address_copy != b.last_delete_address_copy) {
        return false;
    }
    if (!bytes_equal(a.storage_copy, b.storage_copy, sizeof(storage)))
        return false;
    if (!bytes_equal(a.pool_copy, b.pool_copy, sizeof(allocator_pool)))
        return false;
    return bytes_equal(a.event_copy, b.event_copy, sizeof(events));
}

static int32_t signed_element_count(uint32_t byte_count) {
    return static_cast<int32_t>(byte_count) /
           static_cast<int32_t>(ELEMENT_BYTES);
}

// ---------------------------------------------------------------------------
// Independent expected-state model for the recovered reallocator.
// ---------------------------------------------------------------------------
struct Model {
    uint32_t begin;
    uint32_t end;
    uint32_t capacity_end;
    uint32_t new_begin;
    unsigned new_calls;
    unsigned delete_calls;
    unsigned bad_alloc_calls;
    unsigned event_count;
    ImportEvent events[EVENT_CAPACITY];
    unsigned char pool[sizeof(allocator_pool)];
};

static uint32_t model_allocate(uint32_t size, uint32_t& used,
                               uint32_t& offset, bool& success) {
    offset = (used + 15u) & ~15u;
    if (offset > static_cast<uint32_t>(sizeof(allocator_pool)) ||
        size > static_cast<uint32_t>(sizeof(allocator_pool)) - offset) {
        success = false;
        return 0;
    }
    success = true;
    used = offset + size;
    return address_of(allocator_pool) + offset;
}

static void model_event(Model& m, uint32_t kind, uint32_t a, uint32_t b) {
    if (m.event_count < EVENT_CAPACITY) {
        ImportEvent& e = m.events[m.event_count++];
        e.kind = kind;
        e.a = a;
        e.b = b;
    }
}

static void build_model(const Snapshot& before, uint32_t capacity, Model& m) {
    m.new_calls = 0;
    m.delete_calls = 0;
    m.bad_alloc_calls = 0;
    m.event_count = 0;
    copy_bytes(m.pool, before.pool_copy, sizeof(m.pool));
    fill_bytes(m.events, sizeof(m.events), 0);

    uint32_t used = 0;
    m.new_begin = 0;
    if (capacity != 0) {
        if (capacity > 0x06666666u) {
            m.bad_alloc_calls = 1;
        } else {
            uint32_t offset = 0;
            bool success = false;
            m.new_begin = model_allocate(capacity * ELEMENT_BYTES, used,
                                         offset, success);
            ++m.new_calls;
            model_event(m, 1, capacity * ELEMENT_BYTES, m.new_begin);
            if (success) {
                fill_bytes(m.pool + offset, capacity * ELEMENT_BYTES, 0xc3);
            } else {
                m.bad_alloc_calls = 1;
            }
        }
    }

    const uint32_t old_size = static_cast<uint32_t>(
        signed_element_count(before.vector_end - before.vector_begin));

    if (m.new_begin != 0) {
        const unsigned char* source = before.storage_copy +
            (before.vector_begin - address_of(storage));
        unsigned char* destination = m.pool +
            (m.new_begin - address_of(allocator_pool));
        copy_bytes(destination, source, old_size * ELEMENT_BYTES);
    }

    if (before.vector_begin != 0) {
        ++m.delete_calls;
        model_event(m, 2, before.vector_begin, 0);
    }

    m.begin = m.new_begin;
    m.capacity_end = m.new_begin + capacity * ELEMENT_BYTES;
    m.end = m.new_begin + old_size * ELEMENT_BYTES;
}

static int verify_against_model(const Snapshot& before, const Snapshot& after,
                                uint32_t capacity) {
    Model m;
    build_model(before, capacity, m);

    if (after.guard_before != before.guard_before) return 1;
    if (after.guard_after != before.guard_after) return 2;
    if (after.vector_begin != m.begin) return 3;
    if (after.vector_end != m.end) return 4;
    if (after.vector_capacity != m.capacity_end) return 5;
    if (after.new_calls_copy != m.new_calls) return 6;
    if (after.delete_calls_copy != m.delete_calls) return 7;
    if (after.bad_alloc_calls_copy != m.bad_alloc_calls) return 8;
    if (after.length_error_calls_copy != 0) return 9;
    if (after.event_count_copy != m.event_count) return 10;
    if (after.event_overflow_copy != 0) return 11;
    if (!bytes_equal(after.event_copy, m.events, sizeof(m.events))) return 12;
    if (!bytes_equal(after.pool_copy, m.pool, sizeof(m.pool))) return 13;
    if (!bytes_equal(after.storage_copy, before.storage_copy,
                     sizeof(storage))) return 14;
    if (m.new_begin != 0 &&
        !bytes_equal(after.storage_copy, before.storage_copy,
                     sizeof(storage))) return 15;
    return 0;
}

static uint32_t model_grown_capacity(const Snapshot& before) {
    const int32_t spare =
        static_cast<int32_t>(before.vector_capacity - before.vector_end) /
        static_cast<int32_t>(ELEMENT_BYTES);
    if (static_cast<uint32_t>(spare) >= 1u) return 0xffffffffu; // no growth

    const uint32_t size = static_cast<uint32_t>(
        signed_element_count(before.vector_end - before.vector_begin));
    const uint32_t required = size + 1u;
    const uint32_t capacity = static_cast<uint32_t>(
        signed_element_count(before.vector_capacity - before.vector_begin));
    const uint32_t half = capacity >> 1u;
    uint32_t grown;
    if (0x06666666u - half < capacity) {
        grown = 0;
        if (grown < required) grown = required;
    } else {
        grown = capacity + half;
        if (grown < required) grown = required;
    }
    return grown;
}

// ---------------------------------------------------------------------------
// Runners.
// ---------------------------------------------------------------------------
static bool full_original_available() {
    return address_of(oracle_iat) == 0x92d000u &&
           address_of(local_range_copy_marker) == 0x52c9b0u;
}

static int run_full_reallocate_case(const CaseSpec& c) {
    Snapshot before_original;
    Snapshot after_original;
    Snapshot before_recovered;
    Snapshot after_recovered;

    prepare(c);
    capture(before_original);
    original_request_resource_vector_reallocate(&header.vector, c.capacity);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after_original);

    prepare(c);
    capture(before_recovered);
    if (!snapshots_equal(before_original, before_recovered)) return 2;
    header.vector.reallocate(c.capacity);
    if (test_get_fs_head() != expected_fs_head) return 3;
    capture(after_recovered);

    if (!snapshots_equal(after_original, after_recovered)) return 4;
    return 0;
}

static int run_full_ensure_case(const CaseSpec& c) {
    Snapshot before_original;
    Snapshot after_original;
    Snapshot before_recovered;
    Snapshot after_recovered;

    prepare(c);
    capture(before_original);
    original_request_resource_ensure_spare(&header.vector, c.end);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after_original);

    prepare(c);
    capture(before_recovered);
    if (!snapshots_equal(before_original, before_recovered)) return 2;
    header.vector.ensure_spare(c.end);
    if (test_get_fs_head() != expected_fs_head) return 3;
    capture(after_recovered);

    if (!snapshots_equal(after_original, after_recovered)) return 4;
    return 0;
}

static int run_no_growth_case(const CaseSpec& c) {
    Snapshot before_original;
    Snapshot after_original;
    Snapshot before_recovered;
    Snapshot after_recovered;

    prepare(c);
    capture(before_original);
    original_request_resource_ensure_spare(&header.vector, c.end);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after_original);

    prepare(c);
    capture(before_recovered);
    if (!snapshots_equal(before_original, before_recovered)) return 2;
    header.vector.ensure_spare(c.end);
    if (test_get_fs_head() != expected_fs_head) return 3;
    capture(after_recovered);

    if (!snapshots_equal(after_original, after_recovered)) return 4;
    if (!snapshots_equal(before_original, after_original)) return 5;
    return 0;
}

static int run_model_reallocate_case(const CaseSpec& c) {
    Snapshot before;
    Snapshot after;
    prepare(c);
    capture(before);
    header.vector.reallocate(c.capacity);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after);
    if (helper_calls != 1) return 2;
    if (helper_first != before.vector_begin) return 3;
    if (helper_last != before.vector_end) return 4;
    if (helper_destination != after.vector_begin) return 5;
    return verify_against_model(before, after, c.capacity);
}

static int run_model_ensure_case(const CaseSpec& c) {
    Snapshot before;
    Snapshot after;
    prepare(c);
    capture(before);
    header.vector.ensure_spare(c.end);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after);

    const uint32_t grown = model_grown_capacity(before);
    if (grown == 0xffffffffu) {
        if (!snapshots_equal(before, after)) return 2;
        return 0;
    }
    if (helper_calls != 1) return 3;
    if (helper_first != before.vector_begin) return 4;
    if (helper_last != before.vector_end) return 5;
    if (helper_destination != after.vector_begin) return 6;
    return verify_against_model(before, after, grown);
}

extern "C" int test_main() {
    static_assert(sizeof(RequestResourceVector) == 12, "vector header layout");
    static_assert(offsetof(GuardedHeader, vector) == 4, "guard layout");

    uint32_t fs_storage[16];
    fs_storage[0] = 0x12345678u;
    if (test_install_fs(fs_storage) != 0) return 900001;
    expected_fs_head = test_get_fs_head();
    if (expected_fs_head != fs_storage[0]) return 900002;

    if (address_of(oracle_iat) == 0x92d000u) {
        bind_slot(0x4b0u, &test_operator_delete);
        bind_slot(0x4b4u, &test_operator_new);
        bind_slot(0x164u, &test_bad_alloc);
        bind_slot(0x168u, &test_length_error);
    }

    // Direct original/recovered no-growth comparisons.  These never reach the
    // range-copy helper, an import, or any memory dereference, so they run
    // even without the fixed fixtures.
    const CaseSpec no_growth[] = {
        raw_case(0x1000u, 0x2000u, 0x2028u, 1u),
        raw_case(0x1000u, 0x2000u, 0x2029u, 2u),
        raw_case(0x1000u, 0x2000u, 0x204fu, 3u),
        raw_case(0x1000u, 0x2000u, 0x2050u, 4u),
        raw_case(0x1000u, 0x2000u, 0x3000u, 5u),
        raw_case(0x1000u, 0x0010u, 0xffffffe0u, 6u),
        raw_case(0x1000u, 0x1000u, 0x0fd8u, 12u),
        raw_case(0x1000u, 0x1000u, 0x0fd7u, 13u),
        raw_case(0x1000u, 0x1000u, 0x0fb1u, 14u),
        raw_case(0x1000u, 0x1000u, 0x0fb0u, 15u),
        raw_case(0x1000u, 0x1000u, 0x0fcfu, 16u),
        raw_case(0x1234u, 0x0000u, 0x80000000u, 7u),
        raw_case(0x1234u, 0x0000u, 0x7fffffffu, 8u),
        raw_case(0xfffffff0u, 0x00000030u, 0x00000000u, 9u),
        raw_case(0x00000000u, 0xffffffffu, 0x7fffffffu, 10u),
        raw_case(0x00000000u, 0xffffff00u, 0xffffffe8u, 11u)
    };
    for (unsigned i = 0; i < sizeof(no_growth) / sizeof(no_growth[0]); ++i) {
        const int result = run_no_growth_case(no_growth[i]);
        if (result != 0) {
            write_hex(i);
            write_hex(static_cast<uint32_t>(result));
            return 910000 + static_cast<int>(i) * 100 + result;
        }
    }

    const bool full = full_original_available();

    if (full) {
        const CaseSpec reallocate_cases[] = {
            zero_case(0u), zero_case(1u), zero_case(2u), zero_case(5u),
            normal_case(0u, 1u, 0), normal_case(0u, 2u, 4),
            normal_case(1u, 2u, 0), normal_case(1u, 3u, 1),
            normal_case(2u, 3u, 0), normal_case(2u, 4u, 3),
            normal_case(3u, 4u, 0), normal_case(3u, 5u, 2),
            normal_case(4u, 5u, 0), normal_case(4u, 6u, 1),
            normal_case(4u, 1u, 0), normal_case(3u, 1u, 0),
            normal_case(2u, 1u, -1), normal_case(1u, 4u, 0x7ffffff),
            normal_case(2u, 5u, -0x40000000),
            normal_case(0u, 0u, 0), normal_case(1u, 0u, 0),
            normal_case(0u, 0u, 4), normal_case(1u, 0u, -1),
            normal_case(1u, 100u, 0), normal_case(2u, 200u, 1)
        };
        for (unsigned i = 0; i < sizeof(reallocate_cases) /
                                      sizeof(reallocate_cases[0]); ++i) {
            const int result = run_full_reallocate_case(reallocate_cases[i]);
            if (result != 0) {
                write_hex(i);
                write_hex(static_cast<uint32_t>(result));
                return 920000 + static_cast<int>(i) * 100 + result;
            }
        }

        // Over-capacity and allocation-failure fall-through are compared with
        // controlled nonreturning-double callbacks that return to observe the
        // original instruction continuation.  Old ranges are kept at 0/1
        // element so the null-destination helper hazard is not entered.
        const CaseSpec error_cases[] = {
            normal_case(0u, 0x06666667u, 0),
            normal_case(1u, 0x06666667u, 0),
            normal_case(0u, 0x06666666u, 0),
            normal_case(1u, 0x06666666u, 0)
        };
        for (unsigned i = 0; i < sizeof(error_cases) /
                                      sizeof(error_cases[0]); ++i) {
            const int result = run_full_reallocate_case(error_cases[i]);
            if (result != 0) {
                write_hex(i);
                write_hex(static_cast<uint32_t>(result));
                return 930000 + static_cast<int>(i) * 100 + result;
            }
        }

        const CaseSpec ensure_cases[] = {
            normal_case(0u, 0u, 0), normal_case(0u, 1u, 0),
            normal_case(1u, 1u, 0), normal_case(2u, 2u, 0),
            normal_case(2u, 3u, 0), normal_case(4u, 8u, 0),
            normal_case(3u, 4u, 1), normal_case(1u, 5u, 2),
            normal_case(0u, 0u, 5)
        };
        for (unsigned i = 0; i < sizeof(ensure_cases) /
                                      sizeof(ensure_cases[0]); ++i) {
            const int result = run_full_ensure_case(ensure_cases[i]);
            if (result != 0) {
                write_hex(i);
                write_hex(static_cast<uint32_t>(result));
                return 940000 + static_cast<int>(i) * 100 + result;
            }
        }
    }

    // Recovered-only independent model checks always run.  They cover the
    // growth policy and reallocation arithmetic even when the helper address
    // fixture is unavailable.
    const CaseSpec model_reallocate[] = {
        zero_case(0u), zero_case(1u), zero_case(3u),
        normal_case(0u, 1u, 0), normal_case(0u, 2u, 3),
        normal_case(1u, 2u, 0), normal_case(2u, 3u, 0),
        normal_case(3u, 4u, 1), normal_case(4u, 5u, 0),
        normal_case(4u, 1u, 0), normal_case(2u, 1u, -1),
        normal_case(1u, 0u, 0), normal_case(0u, 0u, 0),
        normal_case(1u, 0x06666667u, 0),
        normal_case(0u, 0x06666667u, 0),
        normal_case(1u, 0x06666666u, 0),
        normal_case(1u, 0x00100000u, 0)
    };
    for (unsigned i = 0; i < sizeof(model_reallocate) /
                                  sizeof(model_reallocate[0]); ++i) {
        const int result = run_model_reallocate_case(model_reallocate[i]);
        if (result != 0) {
            write_hex(i);
            write_hex(static_cast<uint32_t>(result));
            return 950000 + static_cast<int>(i) * 100 + result;
        }
    }

    const CaseSpec model_ensure[] = {
        normal_case(0u, 0u, 0), normal_case(0u, 1u, 0),
        normal_case(1u, 1u, 0), normal_case(2u, 2u, 0),
        normal_case(2u, 3u, 0), normal_case(4u, 8u, 0),
        normal_case(3u, 5u, 1), normal_case(1u, 7u, 3),
        normal_case(0u, 0u, 7)
    };
    for (unsigned i = 0; i < sizeof(model_ensure) /
                                  sizeof(model_ensure[0]); ++i) {
        const int result = run_model_ensure_case(model_ensure[i]);
        if (result != 0) {
            write_hex(i);
            write_hex(static_cast<uint32_t>(result));
            return 960000 + static_cast<int>(i) * 100 + result;
        }
    }

    if (test_get_fs_head() != expected_fs_head) return 970001;
    return 0;
}
