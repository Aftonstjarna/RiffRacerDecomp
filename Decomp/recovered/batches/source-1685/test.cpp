#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Freestanding support (no libc is linked).
// ---------------------------------------------------------------------------
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) {
        d[i] = s[i];
    }
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < count; ++i) {
        d[i] = static_cast<unsigned char>(value);
    }
    return destination;
}

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// ---------------------------------------------------------------------------
// Accepted original references, linked at their original virtual addresses:
//   original_fast_vector_length_guard  VA 0x561740 (101 bytes)
//   original_u32_vector_reallocate     VA 0x426800 (127 bytes)
// ---------------------------------------------------------------------------
extern "C" void RIFF_THISCALL original_fast_vector_length_guard(
    riff::FastU32Vector*, uint32_t);
extern "C" void RIFF_THISCALL original_u32_vector_reallocate(
    riff::FastU32Vector*, uint32_t);

// ---------------------------------------------------------------------------
// Fixed-address import fixture.  The original growth dependency 0x426800
// calls:
//   0x92d4b4 ??2@YAPAXI@Z  (cdecl operator new)
//   0x92d4a4 memmove
//   0x92d4b0 ??3@YAXPAX@Z  (cdecl operator delete)
//   0x92d164 ?_Xbad_alloc@std@@YAXXZ
// and the recovered/original guard calls:
//   0x92d168 ?_Xlength_error@std@@YAXPBD@Z
// Only those slots are bound.  The section is exactly 4096 bytes.
// ---------------------------------------------------------------------------
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

enum { EVENT_MAX = 64 };

struct Event {
    uint32_t kind; // 1 new, 2 memmove, 3 delete
    uint32_t a;
    uint32_t b;
    uint32_t c;
};

static Event events[EVENT_MAX];
static unsigned event_count;

static uint32_t address_of(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = s[i];
    }
}

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = value;
    }
}

static bool bytes_equal(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i) {
        if (x[i] != y[i]) {
            return false;
        }
    }
    return true;
}

static void record_event(uint32_t kind, uint32_t a, uint32_t b, uint32_t c) {
    if (event_count < EVENT_MAX) {
        Event& event = events[event_count++];
        event.kind = kind;
        event.a = a;
        event.b = b;
        event.c = c;
    }
}

// Test allocator: one deterministic arena, reset before every run so the
// original and recovered routines observe identical addresses.
static unsigned char alloc_pool[8192];
static uint32_t alloc_top;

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
        for (uint32_t i = 0; i < count; ++i) {
            d[i] = s[i];
        }
    } else if (di > si) {
        for (uint32_t i = count; i != 0; --i) {
            d[i - 1] = s[i - 1];
        }
    }
    return destination;
}

extern "C" void test_bad_alloc() { __builtin_trap(); }
extern "C" void test_length_error(const char*) { __builtin_trap(); }

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(function));
    unsigned char* p = oracle_iat + offset;
    for (unsigned i = 0; i < 4; ++i) {
        p[i] = static_cast<unsigned char>(raw >> (8 * i));
    }
}

// ---------------------------------------------------------------------------
// Recovered-method dependencies.
// ---------------------------------------------------------------------------
static unsigned reallocate_calls;
static uint32_t last_reallocate_capacity;
static unsigned hook_calls;

void RIFF_THISCALL riff::FastU32Vector::reallocate(uint32_t capacity) {
    ++reallocate_calls;
    last_reallocate_capacity = capacity;
    original_u32_vector_reallocate(this, capacity);
}

extern "C" void riff_fast_vector_length_error(const char*) {
    ++hook_calls;
    __builtin_trap();
}

// ---------------------------------------------------------------------------
// Test-owned vector state.
// ---------------------------------------------------------------------------
enum { STORAGE_BYTES = 1024 };
static uint32_t storage[STORAGE_BYTES / 4];

struct GuardedHeader {
    uint32_t before;
    riff::FastU32Vector vector;
    uint32_t after;
};

static GuardedHeader header;

static uint32_t expected_fs_head;

struct CaseSpec {
    int32_t kind; // 0 normal storage, 1 zero header, 2 null block cap 4, 3 raw
    int32_t begin_off;
    uint32_t size_bytes;
    int32_t spare_bytes;
    uint32_t arg;
    int32_t expected_cap; // -1 no growth, else expected new capacity
    uint32_t raw_begin;
    uint32_t raw_end;
    uint32_t raw_capacity;
};

static CaseSpec make_normal(int32_t begin_off, uint32_t size_bytes,
                            int32_t spare_bytes, uint32_t arg,
                            int32_t expected_cap) {
    CaseSpec c;
    c.kind = 0;
    c.begin_off = begin_off;
    c.size_bytes = size_bytes;
    c.spare_bytes = spare_bytes;
    c.arg = arg;
    c.expected_cap = expected_cap;
    c.raw_begin = 0;
    c.raw_end = 0;
    c.raw_capacity = 0;
    return c;
}

static CaseSpec make_special(int32_t kind, uint32_t arg, int32_t expected_cap) {
    CaseSpec c;
    c.kind = kind;
    c.begin_off = 0;
    c.size_bytes = 0;
    c.spare_bytes = 0;
    c.arg = arg;
    c.expected_cap = expected_cap;
    c.raw_begin = 0;
    c.raw_end = 0;
    c.raw_capacity = 0;
    return c;
}

static CaseSpec make_raw(uint32_t begin, uint32_t end, uint32_t capacity,
                         uint32_t arg) {
    CaseSpec c;
    c.kind = 3;
    c.begin_off = 0;
    c.size_bytes = 0;
    c.spare_bytes = 0;
    c.arg = arg;
    c.expected_cap = -1;
    c.raw_begin = begin;
    c.raw_end = end;
    c.raw_capacity = capacity;
    return c;
}

static void prepare(const CaseSpec& c) {
    header.before = 0xa5a5a5a5u;
    header.after = 0x5a5a5a5au;
    fill_bytes(storage, sizeof(storage), 0x5a);

    if (c.kind == 0) {
        const uint32_t begin = address_of(storage) +
                               static_cast<uint32_t>(c.begin_off);
        const uint32_t end = begin + c.size_bytes;
        const uint32_t capacity = end + static_cast<uint32_t>(c.spare_bytes);
        unsigned char* live = reinterpret_cast<unsigned char*>(storage) +
                              c.begin_off;
        for (uint32_t i = 0; i < c.size_bytes; ++i) {
            live[i] = static_cast<unsigned char>(0x90u + i * 7u + (i >> 3));
        }
        header.vector.begin = begin;
        header.vector.end = end;
        header.vector.capacity_end = capacity;
    } else if (c.kind == 1) {
        header.vector.begin = 0;
        header.vector.end = 0;
        header.vector.capacity_end = 0;
    } else if (c.kind == 2) {
        header.vector.begin = 0;
        header.vector.end = 0;
        header.vector.capacity_end = 4;
    } else {
        header.vector.begin = c.raw_begin;
        header.vector.end = c.raw_end;
        header.vector.capacity_end = c.raw_capacity;
    }

    alloc_top = 0;
    fill_bytes(alloc_pool, sizeof(alloc_pool), 0xc3);
    fill_bytes(events, sizeof(events), 0);
    event_count = 0;
    reallocate_calls = 0;
    last_reallocate_capacity = 0xffffffffu;
    hook_calls = 0;
}

struct Snapshot {
    uint32_t guard_before;
    uint32_t vbegin;
    uint32_t vend;
    uint32_t vcapacity;
    uint32_t guard_after;
    unsigned char storage_copy[sizeof(storage)];
    unsigned char pool_copy[sizeof(alloc_pool)];
    Event events_copy[EVENT_MAX];
    unsigned event_count;
};

static Snapshot before_snapshot;
static Snapshot before_snapshot2;
static Snapshot cpp_snapshot;
static Snapshot original_snapshot;

static void capture(Snapshot& snapshot) {
    snapshot.guard_before = header.before;
    snapshot.vbegin = header.vector.begin;
    snapshot.vend = header.vector.end;
    snapshot.vcapacity = header.vector.capacity_end;
    snapshot.guard_after = header.after;
    copy_bytes(snapshot.storage_copy, storage, sizeof(storage));
    copy_bytes(snapshot.pool_copy, alloc_pool, sizeof(alloc_pool));
    copy_bytes(snapshot.events_copy, events, sizeof(events));
    snapshot.event_count = event_count;
}

static bool snapshots_equal(const Snapshot& a, const Snapshot& b) {
    if (a.guard_before != b.guard_before || a.vbegin != b.vbegin ||
        a.vend != b.vend || a.vcapacity != b.vcapacity ||
        a.guard_after != b.guard_after ||
        a.event_count != b.event_count) {
        return false;
    }
    if (!bytes_equal(a.storage_copy, b.storage_copy, sizeof(a.storage_copy))) {
        return false;
    }
    if (!bytes_equal(a.pool_copy, b.pool_copy, sizeof(a.pool_copy))) {
        return false;
    }
    return bytes_equal(a.events_copy, b.events_copy, sizeof(a.events_copy));
}

// ---------------------------------------------------------------------------
// Independent statement of the observed growth policy, used to check that the
// differential run is not merely self-consistent.
// ---------------------------------------------------------------------------
static int32_t asr2(int32_t value) {
    const uint32_t shifted = (static_cast<uint32_t>(value) >> 2) |
                             ((value < 0) ? 0xc0000000u : 0u);
    return static_cast<int32_t>(shifted);
}

static uint32_t model_capacity(uint32_t size_bytes, uint32_t cap_bytes) {
    const uint32_t size = static_cast<uint32_t>(
        asr2(static_cast<int32_t>(size_bytes)));
    const uint32_t capacity = static_cast<uint32_t>(
        asr2(static_cast<int32_t>(cap_bytes)));
    const uint32_t required = size + 1u;
    const uint32_t half = capacity >> 1u;
    uint32_t grown = (0x3fffffffu - half < capacity) ? 0u : capacity + half;
    if (grown < required) {
        grown = required;
    }
    return grown;
}

static int check_no_growth(const Snapshot& before, const Snapshot& after) {
    if (after.guard_before != before.guard_before ||
        after.guard_after != before.guard_after) {
        return 1;
    }
    if (after.vbegin != before.vbegin || after.vend != before.vend ||
        after.vcapacity != before.vcapacity) {
        return 2;
    }
    if (!bytes_equal(after.storage_copy, before.storage_copy,
                     sizeof(storage))) {
        return 3;
    }
    if (!bytes_equal(after.pool_copy, before.pool_copy,
                     sizeof(alloc_pool))) {
        return 4;
    }
    if (after.event_count != 0) {
        return 5;
    }
    return 0;
}

static int check_growth(const CaseSpec& c, const Snapshot& before,
                        const Snapshot& after) {
    const uint32_t live_bytes = c.size_bytes & ~3u;
    const uint32_t expected_bytes =
        static_cast<uint32_t>(c.expected_cap) * 4u;

    if (after.guard_before != before.guard_before ||
        after.guard_after != before.guard_after) {
        return 1;
    }

    const unsigned expected_events = (before.vbegin != 0) ? 3u : 2u;
    if (after.event_count != expected_events) {
        return 2;
    }

    const Event& alloc = after.events_copy[0];
    if (alloc.kind != 1) {
        return 3;
    }
    if (alloc.a != expected_bytes) {
        return 4;
    }
    if (alloc.b != address_of(alloc_pool)) {
        return 5;
    }

    const Event& move = after.events_copy[1];
    if (move.kind != 2) {
        return 6;
    }
    if (move.a != alloc.b) {
        return 7;
    }
    if (move.b != before.vbegin) {
        return 8;
    }
    if (move.c != live_bytes) {
        return 9;
    }

    if (expected_events == 3) {
        const Event& del = after.events_copy[2];
        if (del.kind != 3 || del.a != before.vbegin) {
            return 10;
        }
    }

    const uint32_t new_begin = alloc.b;
    if (after.vbegin != new_begin) {
        return 11;
    }
    if (after.vend != new_begin + live_bytes) {
        return 12;
    }
    if (after.vcapacity != new_begin + expected_bytes) {
        return 13;
    }

    for (uint32_t i = 0; i < live_bytes; ++i) {
        if (after.pool_copy[i] !=
            after.storage_copy[static_cast<uint32_t>(before.vbegin) -
                               address_of(storage) + i]) {
            return 14;
        }
    }
    for (uint32_t i = live_bytes; i < sizeof(alloc_pool); ++i) {
        if (after.pool_copy[i] != 0xc3) {
            return 15;
        }
    }

    if (!bytes_equal(after.storage_copy, before.storage_copy,
                     sizeof(storage))) {
        return 16;
    }
    return 0;
}

static int run_case(const CaseSpec& c, unsigned index) {
    prepare(c);
    capture(before_snapshot);
    header.vector.ensure_one_spare(c.arg);
    if (test_get_fs_head() != expected_fs_head) {
        return 2000 + static_cast<int>(index);
    }
    capture(cpp_snapshot);

    int code = (c.expected_cap >= 0)
                   ? check_growth(c, before_snapshot, cpp_snapshot)
                   : check_no_growth(before_snapshot, cpp_snapshot);
    if (code != 0) {
        return 1000 + static_cast<int>(index) * 16 + code;
    }
    if (c.expected_cap >= 0) {
        if (reallocate_calls != 1 ||
            last_reallocate_capacity !=
                static_cast<uint32_t>(c.expected_cap)) {
            return 3000 + static_cast<int>(index);
        }
    } else if (reallocate_calls != 0) {
        return 3100 + static_cast<int>(index);
    }
    if (hook_calls != 0) {
        return 3200 + static_cast<int>(index);
    }

    prepare(c);
    capture(before_snapshot2);
    original_fast_vector_length_guard(&header.vector, c.arg);
    if (test_get_fs_head() != expected_fs_head) {
        return 4000 + static_cast<int>(index);
    }
    capture(original_snapshot);

    if (!snapshots_equal(before_snapshot, before_snapshot2)) {
        return 5000 + static_cast<int>(index);
    }
    if (!snapshots_equal(cpp_snapshot, original_snapshot)) {
        return 6000 + static_cast<int>(index);
    }

    code = (c.expected_cap >= 0)
               ? check_growth(c, before_snapshot2, original_snapshot)
               : check_no_growth(before_snapshot2, original_snapshot);
    if (code != 0) {
        return 7000 + static_cast<int>(index) * 16 + code;
    }
    return 0;
}

// The guard's stack slot is dead: changing it must not change any byte.
static int check_argument_independence(const CaseSpec& base) {
    static Snapshot a;
    static Snapshot b;

    CaseSpec first = base;
    CaseSpec second = base;
    first.arg = 0;
    second.arg = 0xdeadbeefu;

    prepare(first);
    header.vector.ensure_one_spare(first.arg);
    if (test_get_fs_head() != expected_fs_head) return 4;
    capture(a);
    prepare(second);
    header.vector.ensure_one_spare(second.arg);
    if (test_get_fs_head() != expected_fs_head) return 5;
    capture(b);
    if (!snapshots_equal(a, b)) {
        return 1;
    }

    prepare(first);
    original_fast_vector_length_guard(&header.vector, first.arg);
    if (test_get_fs_head() != expected_fs_head) return 6;
    capture(a);
    prepare(second);
    original_fast_vector_length_guard(&header.vector, second.arg);
    if (test_get_fs_head() != expected_fs_head) return 7;
    capture(b);
    if (!snapshots_equal(a, b)) {
        return 2;
    }

    prepare(first);
    header.vector.ensure_one_spare(first.arg);
    if (test_get_fs_head() != expected_fs_head) return 8;
    capture(a);
    prepare(first);
    original_fast_vector_length_guard(&header.vector, first.arg);
    if (test_get_fs_head() != expected_fs_head) return 9;
    capture(b);
    if (!snapshots_equal(a, b)) {
        return 3;
    }
    return 0;
}

static bool text_equal(const char* a, const char* b) {
    unsigned i = 0;
    while (a[i] != '\0' || b[i] != '\0') {
        if (a[i] != b[i]) {
            return false;
        }
        ++i;
    }
    return true;
}

extern "C" int test_main() {
    static_assert(sizeof(riff::FastU32Vector) == 12, "vector header layout");
    static_assert(offsetof(riff::FastU32Vector, end) == 4, "end offset");
    static_assert(offsetof(riff::FastU32Vector, capacity_end) == 8,
                  "capacity offset");

    // Growth-policy spot checks, independent of the differential run.
    if (model_capacity(0, 0) != 1) return 1;
    if (model_capacity(4, 4) != 2) return 2;
    if (model_capacity(8, 8) != 3) return 3;
    if (model_capacity(12, 12) != 4) return 4;
    if (model_capacity(16, 16) != 6) return 5;
    if (model_capacity(40, 40) != 15) return 6;
    if (model_capacity(100, 100) != 37) return 7;
    if (model_capacity(400, 400) != 150) return 8;
    if (!text_equal(riff_fast_vector_length_message,
                    "vectorfast<T> too long")) {
        return 9;
    }

    uint32_t fs_storage[16];
    fs_storage[0] = 0xffffffffu;
    if (test_install_fs(fs_storage) != 0) {
        return 10;
    }
    expected_fs_head = test_get_fs_head();
    if (expected_fs_head != fs_storage[0]) {
        return 11;
    }

    const bool mapped = address_of(oracle_iat) == 0x92d000u;
    if (mapped) {
        bind_slot(0x4a4u, &test_memmove);
        bind_slot(0x4b0u, &test_operator_delete);
        bind_slot(0x4b4u, &test_operator_new);
        bind_slot(0x164u, &test_bad_alloc);
        bind_slot(0x168u, &test_length_error);
    }

    unsigned index = 0;
    int result = 0;

    // ---- No-growth cases: the guard returns without touching anything. ----
    const CaseSpec no_growth[] = {
        make_normal(64, 0, 4, 0x12345678u, -1),
        make_normal(64, 4, 4, 1, -1),
        make_normal(64, 8, 5, 2, -1),
        make_normal(64, 8, 7, 3, -1),
        make_normal(64, 12, 12, 4, -1),
        make_normal(64, 16, 100, 5, -1),
        make_normal(64, 4, -1, 6, -1),
        make_normal(64, 4, -4, 7, -1),
        make_normal(64, 8, -100, 8, -1),
        make_normal(64, 3, -1, 9, -1),
        make_normal(64, 3, 0x7fffffff, 10, -1),
        make_normal(64, 3, -2147483647 - 1, 11, -1),
        make_special(2, 12, -1),
        make_raw(0xfffffff0u, 0xfffffff4u, 0xfffffff8u, 13),
        make_raw(0x1000u, 0x2000u, 0x1500u, 14),
        make_raw(0x1000u, 0x1000u, 0x1007u, 15),
        make_raw(0x1000u, 0x1000u, 0x1008u, 16),
        make_raw(0x7ffffff8u, 0x7ffffffcu, 0x80000000u, 17),
    };
    const unsigned no_growth_count =
        static_cast<unsigned>(sizeof(no_growth) / sizeof(no_growth[0]));
    for (unsigned i = 0; i < no_growth_count && result == 0; ++i) {
        result = run_case(no_growth[i], index++);
    }

    if (result == 0) {
        // Argument independence also holds on the no-growth path.
        result = check_argument_independence(
            make_normal(64, 8, 8, 0, -1));
        if (result != 0) result = 8000 + result;
    }

    // ---- Growth cases: need the fixed import fixture. ----
    if (mapped && result == 0) {
        const int32_t size_bytes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11,
                                      12, 16, 20, 24, 28, 32, 40, 64, 100,
                                      400};
        for (unsigned i = 0;
             i < sizeof(size_bytes) / sizeof(size_bytes[0]) && result == 0;
             ++i) {
            const uint32_t bytes = static_cast<uint32_t>(size_bytes[i]);
            const int32_t expected = static_cast<int32_t>(
                model_capacity(bytes, bytes)); // spare == 0
            CaseSpec c = make_normal(64, bytes, 0, 0xabc00000u + i, expected);
            result = run_case(c, index++);
        }
    }

    if (mapped && result == 0) {
        // Unaligned/odd spare bytes: (capacity_end - end) in 0..3 still grows,
        // and the capacity is computed from capacity_end, not from end.
        const CaseSpec odd[] = {
            make_normal(64, 6, 2, 101, 3),
            make_normal(64, 7, 1, 102, 3),
            make_normal(64, 2, 2, 103, 1),
            make_normal(64, 10, 2, 104, 4),
            make_normal(64, 11, 1, 105, 4),
            make_normal(64, 0, 1, 106, 1),
            make_normal(64, 0, 2, 107, 1),
            make_normal(64, 0, 3, 108, 1),
            make_normal(64, 8, 1, 109, 3),
            make_normal(64, 8, 2, 110, 3),
            make_normal(64, 8, 3, 111, 3),
            make_normal(64, 4, 1, 112, 2),
            make_normal(64, 4, 2, 113, 2),
            make_normal(64, 4, 3, 114, 2),
        };
        const unsigned odd_count =
            static_cast<unsigned>(sizeof(odd) / sizeof(odd[0]));
        for (unsigned i = 0; i < odd_count && result == 0; ++i) {
            result = run_case(odd[i], index++);
        }
    }

    if (mapped && result == 0) {
        // Deterministic sweep over safe header states.  A byte spare of 0..3
        // grows; negative or >= 4 spare bytes returns immediately.
        uint32_t state = 0x12345678u;
        for (unsigned i = 0; i < 400 && result == 0; ++i) {
            state = state * 1664525u + 1013904223u;
            const uint32_t size_bytes = state % 512u;
            state = state * 1664525u + 1013904223u;
            const int32_t spare = static_cast<int32_t>(state % 16u) - 8;
            const int32_t expected =
                (spare >= 0 && spare < 4)
                    ? static_cast<int32_t>(model_capacity(
                          size_bytes,
                          size_bytes + static_cast<uint32_t>(spare)))
                    : -1;
            state = state * 1664525u + 1013904223u;
            result = run_case(
                make_normal(64, size_bytes, spare, state, expected), index++);
        }
    }

    if (mapped && result == 0) {
        // Very large spare-byte differences stay on the immediate return path.
        for (unsigned i = 0; i < 8 && result == 0; ++i) {
            const uint32_t spare = 0x7ffffff0u + i;
            result = run_case(make_normal(64, i * 4u,
                                          static_cast<int32_t>(spare),
                                          0x55aa0000u + i, -1),
                              index++);
        }
    }

    if (mapped && result == 0) {
        // Completely empty header: only end/capacity become non-null.
        result = run_case(make_special(1, 0xfeedfaceu, 1), index++);
    }

    if (mapped && result == 0) {
        // The dead argument slot: vary it on a growth state.
        result = check_argument_independence(make_normal(64, 16, 0, 0, 6));
        if (result != 0) result = 9000 + result;
    }

    if (test_get_fs_head() != expected_fs_head) {
        return 12;
    }
    return result;
}
