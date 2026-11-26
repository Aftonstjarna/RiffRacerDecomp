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
//   original_wide_entry_growth_policy        VA 0x49c050 (75 bytes)
//   original_wide_entry_vector_ensure_spare  VA 0x561b80 (106 bytes)
//   original_wide_entry_vector_reallocate    VA 0x561c80 (179 bytes)
//   original_wide_entry_destroy_elements     VA 0x5620e0 (373 bytes)
//   original_wide_entry_move_elements        VA 0x562260 (168 bytes)
// ---------------------------------------------------------------------------
extern "C" uint32_t RIFF_THISCALL original_wide_entry_growth_policy(
    WideEntryVector*, uint32_t);
extern "C" void RIFF_THISCALL original_wide_entry_vector_ensure_spare(
    WideEntryVector*, uint32_t);
extern "C" void RIFF_THISCALL original_wide_entry_vector_reallocate(
    WideEntryVector*, uint32_t);

// ---------------------------------------------------------------------------
// Fixed-address import fixture.  The reallocation reference uses:
//   0x92d4b4 cdecl operator new
//   0x92d4a4 memmove
//   0x92d4b0 cdecl operator delete
//   0x92d164 std::_Xbad_alloc
// and the ensure-spare length guard uses:
//   0x92d168 std::_Xlength_error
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
// Recovered-method dependencies.  The recovered body calls these members;
// the original ensure-spare calls the same accepted code at fixed VAs.
// ---------------------------------------------------------------------------
static unsigned policy_calls;
static uint32_t last_policy_argument;
static unsigned reallocate_calls;
static uint32_t last_reallocate_capacity;
static unsigned length_error_calls;

uint32_t RIFF_THISCALL WideEntryVector::growth_policy(uint32_t requested) {
    ++policy_calls;
    last_policy_argument = requested;
    return original_wide_entry_growth_policy(this, requested);
}

void RIFF_THISCALL WideEntryVector::reallocate(uint32_t capacity) {
    ++reallocate_calls;
    last_reallocate_capacity = capacity;
    original_wide_entry_vector_reallocate(this, capacity);
}

extern "C" void wide_entry_vector_length_error(const char*) {
    ++length_error_calls;
    __builtin_trap();
}

// ---------------------------------------------------------------------------
// Test-owned 28-byte record layout matching the accepted reallocation and
// element-move references: leading dword + 24-byte wide string (16-byte
// inline/heap union, length at +16, capacity at +20).
// ---------------------------------------------------------------------------
union WideStringStorage {
    uint16_t local[8];
    uint32_t heap;
};

struct WideString {
    WideStringStorage storage;
    uint32_t length;
    uint32_t capacity;
};

struct WideEntry {
    uint32_t leading;
    WideString name;
};

enum {
    MAX_ELEMENTS = 8,
    ELEMENT_BYTES = 28,
    GUARD_BYTES = 64,
    STORAGE_BYTES = GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES + GUARD_BYTES
};

static unsigned char storage[STORAGE_BYTES];
static uint16_t text_pool[MAX_ELEMENTS][16];

struct GuardedHeader {
    uint32_t before;
    WideEntryVector vector;
    uint32_t after;
};

static GuardedHeader header;
static uint32_t expected_fs_head;

static WideEntry* element_at(unsigned index) {
    return reinterpret_cast<WideEntry*>(
        storage + GUARD_BYTES + index * ELEMENT_BYTES);
}

static void init_entry(unsigned index) {
    WideEntry& entry = *element_at(index);
    entry.leading = 0x10000000u + index;
    const bool heap = (index & 1u) != 0;
    const uint32_t length = 3u + (index % 5u);
    if (heap) {
        for (uint32_t i = 0; i < length; ++i) {
            text_pool[index][i] =
                static_cast<uint16_t>(0x0400u + index * 29u + i * 7u);
        }
        text_pool[index][length] = 0;
        entry.name.storage.heap = address_of(text_pool[index]);
        entry.name.length = length;
        entry.name.capacity = 12;
    } else {
        for (uint32_t i = 0; i < length; ++i) {
            entry.name.storage.local[i] =
                static_cast<uint16_t>(0x0200u + index * 31u + i * 5u);
        }
        entry.name.storage.local[length] = 0;
        entry.name.length = length;
        entry.name.capacity = 7;
    }
}

// ---------------------------------------------------------------------------
// Case description.  kind 0 uses the test-owned 28-byte record storage;
// kind 1 is the completely zero header; kind 2 uses raw 32-bit addresses.
// ---------------------------------------------------------------------------
struct CaseSpec {
    int32_t kind;
    uint32_t size_bytes; // multiple of 28 for kind 0
    int32_t spare_bytes;
    uint32_t argument;
    int32_t expected_capacity; // -1 means no growth
    uint32_t raw_begin;
    uint32_t raw_end;
    uint32_t raw_capacity;
};

static CaseSpec make_normal(uint32_t size_bytes, int32_t spare_bytes,
                            uint32_t argument, int32_t expected_capacity) {
    CaseSpec c;
    c.kind = 0;
    c.size_bytes = size_bytes;
    c.spare_bytes = spare_bytes;
    c.argument = argument;
    c.expected_capacity = expected_capacity;
    c.raw_begin = 0;
    c.raw_end = 0;
    c.raw_capacity = 0;
    return c;
}

static CaseSpec make_zero(uint32_t argument) {
    CaseSpec c;
    c.kind = 1;
    c.size_bytes = 0;
    c.spare_bytes = 0;
    c.argument = argument;
    c.expected_capacity = 1;
    c.raw_begin = 0;
    c.raw_end = 0;
    c.raw_capacity = 0;
    return c;
}

static CaseSpec make_raw(uint32_t begin, uint32_t end, uint32_t capacity,
                         uint32_t argument) {
    CaseSpec c;
    c.kind = 2;
    c.size_bytes = 0;
    c.spare_bytes = 0;
    c.argument = argument;
    c.expected_capacity = -1;
    c.raw_begin = begin;
    c.raw_end = end;
    c.raw_capacity = capacity;
    return c;
}

// Independent statement of the division and _Grow_to arithmetic.
static int32_t signed_divide_by_28(uint32_t byte_count) {
    return static_cast<int32_t>(byte_count) / 28;
}

static void prepare(const CaseSpec& c) {
    header.before = 0xa5a5a5a5u;
    header.after = 0x5a5a5a5au;
    fill_bytes(storage, sizeof(storage), 0x5a);
    fill_bytes(text_pool, sizeof(text_pool), 0xc9);

    if (c.kind == 0) {
        const uint32_t begin = address_of(storage) + GUARD_BYTES;
        const uint32_t end = begin + c.size_bytes;
        const uint32_t capacity =
            end + static_cast<uint32_t>(c.spare_bytes);
        const unsigned count = c.size_bytes / ELEMENT_BYTES;
        for (unsigned i = 0; i < count && i < MAX_ELEMENTS; ++i) {
            init_entry(i);
        }
        header.vector.begin = begin;
        header.vector.end = end;
        header.vector.capacity_end = capacity;
    } else if (c.kind == 1) {
        header.vector.begin = 0;
        header.vector.end = 0;
        header.vector.capacity_end = 0;
    } else {
        header.vector.begin = c.raw_begin;
        header.vector.end = c.raw_end;
        header.vector.capacity_end = c.raw_capacity;
    }

    alloc_top = 0;
    fill_bytes(alloc_pool, sizeof(alloc_pool), 0xc3);
    fill_bytes(events, sizeof(events), 0);
    event_count = 0;
    policy_calls = 0;
    last_policy_argument = 0xffffffffu;
    reallocate_calls = 0;
    last_reallocate_capacity = 0xffffffffu;
    length_error_calls = 0;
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
    if (!bytes_equal(a.storage_copy, b.storage_copy,
                     sizeof(a.storage_copy))) {
        return false;
    }
    if (!bytes_equal(a.pool_copy, b.pool_copy, sizeof(a.pool_copy))) {
        return false;
    }
    return bytes_equal(a.events_copy, b.events_copy, sizeof(a.events_copy));
}

static uint32_t model_required(const Snapshot& s) {
    const uint32_t size = static_cast<uint32_t>(
        signed_divide_by_28(s.vend - s.vbegin));
    return size + 1u;
}

static uint32_t model_capacity(const Snapshot& s) {
    const uint32_t required = model_required(s);
    const uint32_t capacity = static_cast<uint32_t>(
        signed_divide_by_28(s.vcapacity - s.vbegin));
    const uint32_t half = capacity >> 1u;
    uint32_t grown = (0x09249249u - half < capacity) ? 0u : capacity + half;
    if (grown < required) {
        grown = required;
    }
    return grown;
}

static uint32_t model_old_count(const Snapshot& s) {
    return static_cast<uint32_t>(
        signed_divide_by_28(s.vend - s.vbegin));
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

static int check_growth(const Snapshot& before, const Snapshot& after,
                        uint32_t expected_capacity) {
    const uint32_t old_count = model_old_count(before);
    const uint32_t old_bytes = old_count * ELEMENT_BYTES;
    const uint32_t expected_bytes = expected_capacity * ELEMENT_BYTES;
    const uint32_t old_begin = before.vbegin;
    const uint32_t old_offset = old_begin - address_of(storage);

    if (after.guard_before != before.guard_before ||
        after.guard_after != before.guard_after) {
        return 1;
    }

    // move_elements transfers each record in order.  Heap-backed strings
    // transfer the pointer without memmove; inline strings invoke memmove on
    // their 16-byte local storage with count (length + 1) * 2.
    unsigned inline_moves = 0;
    for (uint32_t i = 0; i < old_count; ++i) {
        const unsigned char* old_record = before.storage_copy + old_offset +
                                          i * ELEMENT_BYTES;
        const uint32_t old_length =
            *reinterpret_cast<const uint32_t*>(old_record + 20);
        const uint32_t old_capacity =
            *reinterpret_cast<const uint32_t*>(old_record + 24);
        if (old_capacity < 8 && old_length != 0xffffffffu) {
            ++inline_moves;
        }
    }

    unsigned expected_events = 1; // operator new
    expected_events += inline_moves;
    if (old_begin != 0) {
        ++expected_events; // operator delete of the old block
    }
    if (after.event_count != expected_events) {
        return 2;
    }

    unsigned event_index = 0;
    const Event& alloc = after.events_copy[event_index++];
    if (alloc.kind != 1) {
        return 3;
    }
    if (alloc.a != expected_bytes) {
        return 4;
    }
    if (alloc.b != address_of(alloc_pool)) {
        return 5;
    }

    for (uint32_t i = 0; i < old_count; ++i) {
        const unsigned char* old_record = before.storage_copy + old_offset +
                                          i * ELEMENT_BYTES;
        const uint32_t old_length =
            *reinterpret_cast<const uint32_t*>(old_record + 20);
        const uint32_t old_capacity =
            *reinterpret_cast<const uint32_t*>(old_record + 24);
        if (old_capacity >= 8 || old_length == 0xffffffffu) {
            continue;
        }
        const Event& move = after.events_copy[event_index++];
        if (move.kind != 2) {
            return 6;
        }
        if (move.a != alloc.b + i * ELEMENT_BYTES + 4u) {
            return 7;
        }
        if (move.b != old_begin + i * ELEMENT_BYTES + 4u) {
            return 8;
        }
        if (move.c != (old_length + 1u) * 2u) {
            return 9;
        }
    }

    if (old_begin != 0) {
        const Event& del = after.events_copy[event_index++];
        if (del.kind != 3 || del.a != old_begin) {
            return 10;
        }
    }

    const uint32_t new_begin = alloc.b;
    if (after.vbegin != new_begin) {
        return 11;
    }
    if (after.vend != new_begin + old_bytes) {
        return 12;
    }
    if (after.vcapacity != new_begin + expected_bytes) {
        return 13;
    }

    // Moved records keep their leading word, string length/capacity and
    // inline characters or heap pointer; the source records become empty
    // inline strings with capacity 7.
    if (old_begin != 0 && old_begin < address_of(storage)) {
        return 14;
    }
    if (old_count != 0 &&
        (old_offset > sizeof(storage) ||
         old_bytes > sizeof(storage) - old_offset)) {
        return 14;
    }

    for (uint32_t i = 0; i < old_count; ++i) {
        const unsigned char* old_record =
            before.storage_copy + old_offset + i * ELEMENT_BYTES;
        const unsigned char* new_record =
            after.pool_copy + i * ELEMENT_BYTES;
        const uint32_t old_leading =
            *reinterpret_cast<const uint32_t*>(old_record + 0);
        const uint32_t new_leading =
            *reinterpret_cast<const uint32_t*>(new_record + 0);
        const uint32_t old_length =
            *reinterpret_cast<const uint32_t*>(old_record + 20);
        const uint32_t new_length =
            *reinterpret_cast<const uint32_t*>(new_record + 20);
        const uint32_t old_capacity =
            *reinterpret_cast<const uint32_t*>(old_record + 24);
        const uint32_t new_capacity =
            *reinterpret_cast<const uint32_t*>(new_record + 24);
        if (old_leading != new_leading) {
            return 15;
        }
        if (old_length != new_length || old_capacity != new_capacity) {
            return 16;
        }
        if (old_capacity >= 8) {
            const uint32_t old_heap =
                *reinterpret_cast<const uint32_t*>(old_record + 4);
            const uint32_t new_heap =
                *reinterpret_cast<const uint32_t*>(new_record + 4);
            if (old_heap != new_heap) {
                return 17;
            }
        } else {
            const unsigned words = static_cast<unsigned>(old_length + 1u);
            if (words <= 8 &&
                !bytes_equal(old_record + 4, new_record + 4, words * 2u)) {
                return 18;
            }
        }

        const unsigned char* moved_from =
            after.storage_copy + old_offset + i * ELEMENT_BYTES;
        if (*reinterpret_cast<const uint32_t*>(moved_from + 0) !=
            old_leading) {
            return 19;
        }
        if (*reinterpret_cast<const uint32_t*>(moved_from + 20) != 0 ||
            *reinterpret_cast<const uint32_t*>(moved_from + 24) != 7) {
            return 20;
        }
        if (*reinterpret_cast<const uint16_t*>(moved_from + 4) != 0) {
            return 21;
        }
    }

    // Bytes outside the moved live records in the old storage stay untouched.
    for (unsigned i = 0; i < sizeof(storage); ++i) {
        if (i >= old_offset && i < old_offset + old_bytes) {
            continue;
        }
        if (before.storage_copy[i] != after.storage_copy[i]) {
            return 22;
        }
    }

    // The allocator poisons the whole new block first; only the moved live
    // records are written.  Everything past old_bytes remains 0xc3, and the
    // arena past the allocation is untouched as well.
    for (uint32_t i = old_bytes; i < expected_bytes; ++i) {
        if (after.pool_copy[i] != 0xc3) {
            return 23;
        }
    }
    for (uint32_t i = expected_bytes; i < sizeof(alloc_pool); ++i) {
        if (after.pool_copy[i] != 0xc3) {
            return 24;
        }
    }
    return 0;
}

static int run_case(const CaseSpec& c, unsigned index) {
    prepare(c);
    capture(before_snapshot);

    header.vector.ensure_spare(c.argument);
    if (test_get_fs_head() != expected_fs_head) {
        return 2000 + static_cast<int>(index);
    }
    capture(cpp_snapshot);

    int code = 0;
    if (c.expected_capacity < 0) {
        code = check_no_growth(before_snapshot, cpp_snapshot);
        if (policy_calls != 0 || reallocate_calls != 0 ||
            length_error_calls != 0) {
            code = code ? code : 30;
        }
    } else {
        const uint32_t modeled = model_capacity(before_snapshot);
        if (modeled != static_cast<uint32_t>(c.expected_capacity)) {
            code = 31;
        }
        if (!code) {
            code = check_growth(before_snapshot, cpp_snapshot,
                                static_cast<uint32_t>(c.expected_capacity));
        }
        if (policy_calls != 1 || reallocate_calls != 1) {
            code = code ? code : 32;
        }
        if (last_policy_argument != model_required(before_snapshot)) {
            code = code ? code : 33;
        }
        if (last_reallocate_capacity !=
            static_cast<uint32_t>(c.expected_capacity)) {
            code = code ? code : 34;
        }
        if (length_error_calls != 0) {
            code = code ? code : 35;
        }
    }
    if (code != 0) {
        return 1000 + static_cast<int>(index) * 64 + code;
    }

    prepare(c);
    capture(before_snapshot2);
    original_wide_entry_vector_ensure_spare(&header.vector, c.argument);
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

    if (c.expected_capacity < 0) {
        code = check_no_growth(before_snapshot2, original_snapshot);
    } else {
        code = check_growth(before_snapshot2, original_snapshot,
                            static_cast<uint32_t>(c.expected_capacity));
    }
    if (code != 0) {
        return 7000 + static_cast<int>(index) * 64 + code;
    }
    return 0;
}

// The stack argument is dead: changing it must not change any byte.
static int check_argument_independence(const CaseSpec& base) {
    static Snapshot a;
    static Snapshot b;

    CaseSpec first = base;
    CaseSpec second = base;
    first.argument = 0;
    second.argument = 0xdeadbeefu;

    prepare(first);
    header.vector.ensure_spare(first.argument);
    if (test_get_fs_head() != expected_fs_head) return 4;
    capture(a);
    prepare(second);
    header.vector.ensure_spare(second.argument);
    if (test_get_fs_head() != expected_fs_head) return 5;
    capture(b);
    if (!snapshots_equal(a, b)) {
        return 1;
    }

    prepare(first);
    original_wide_entry_vector_ensure_spare(&header.vector, first.argument);
    if (test_get_fs_head() != expected_fs_head) return 6;
    capture(a);
    prepare(second);
    original_wide_entry_vector_ensure_spare(&header.vector, second.argument);
    if (test_get_fs_head() != expected_fs_head) return 7;
    capture(b);
    if (!snapshots_equal(a, b)) {
        return 2;
    }

    prepare(first);
    header.vector.ensure_spare(first.argument);
    if (test_get_fs_head() != expected_fs_head) return 8;
    capture(a);
    prepare(first);
    original_wide_entry_vector_ensure_spare(&header.vector, first.argument);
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

extern "C" int test_main() {
    static_assert(sizeof(WideString) == 24, "wide string layout");
    static_assert(sizeof(WideEntry) == 28, "wide entry layout");
    static_assert(sizeof(WideEntryVector) == 12, "vector header layout");
    static_assert(offsetof(WideEntry, name) == 4, "entry name offset");
    static_assert(offsetof(WideString, length) == 16, "length offset");
    static_assert(offsetof(WideString, capacity) == 20, "capacity offset");

    // Growth-policy spot checks, independent of the differential run.
    {
        Snapshot s;
        s.vbegin = 0x1000u;
        s.vend = 0x1000u;
        s.vcapacity = 0x1000u;
        if (model_capacity(s) != 1u) return 1;
        s.vend = 0x101cu;
        s.vcapacity = 0x101cu;
        if (model_capacity(s) != 2u) return 2;
        s.vend = 0x1038u;
        s.vcapacity = 0x1038u;
        if (model_capacity(s) != 3u) return 3;
        s.vend = 0x1054u;
        s.vcapacity = 0x1054u;
        if (model_capacity(s) != 4u) return 4;
        s.vend = 0x1070u;
        s.vcapacity = 0x1070u;
        if (model_capacity(s) != 6u) return 5;
        s.vend = 0x10e0u;
        s.vcapacity = 0x10e0u;
        if (model_capacity(s) != 12u) return 6;
    }
    if (!text_equal(wide_entry_vector_length_message,
                    "vector<T> too long")) {
        return 7;
    }
    // The max_size guard is unreachable: signed /28 lies far below
    // 0x09249249 for every 32-bit byte difference.
    if (signed_divide_by_28(0x80000000u) >
        static_cast<int32_t>(0x09249249u)) {
        return 8;
    }
    if (signed_divide_by_28(0x7fffffffu) >
        static_cast<int32_t>(0x09249249u)) {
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

    // ---- No-growth cases: spare is at least one whole 28-byte slot. ----
    const int32_t positive_spares[] = {28, 29, 56, 100};
    for (unsigned s = 0;
         s < sizeof(positive_spares) / sizeof(positive_spares[0]) &&
         result == 0;
         ++s) {
        for (unsigned elements = 0; elements <= MAX_ELEMENTS &&
                                     result == 0;
             ++elements) {
            const uint32_t argument = 0xabc00000u + index;
            result = run_case(
                make_normal(elements * ELEMENT_BYTES, positive_spares[s],
                            argument, -1),
                index++);
        }
    }

    // A capacity_end below end by 28 bytes or more is also a large unsigned
    // spare count and returns immediately.
    const int32_t negative_spares[] = {-28, -29, -56, -100};
    for (unsigned s = 0;
         s < sizeof(negative_spares) / sizeof(negative_spares[0]) &&
         result == 0;
         ++s) {
        for (unsigned elements = 1; elements <= MAX_ELEMENTS &&
                                     result == 0;
             ++elements) {
            const uint32_t argument = 0x12340000u + index;
            result = run_case(
                make_normal(elements * ELEMENT_BYTES, negative_spares[s],
                            argument, -1),
                index++);
        }
    }

    // Raw pairs keep the immediate return path free of dereferences.
    if (result == 0) {
        const CaseSpec raw_no_growth[] = {
            make_raw(0x00001000u, 0x00002000u, 0x00003000u, 1),
            make_raw(0xfffffff0u, 0x0000000cu, 0x00000028u, 2),
            make_raw(0xfffffff0u, 0xfffffff8u, 0x00000014u, 3),
            make_raw(0x7ffffff0u, 0x7ffffff8u, 0x80000014u, 4),
            make_raw(0x00001000u, 0x00002000u, 0x00001fe0u, 5),
            make_raw(0x80000000u, 0x8000001cu, 0x80000038u, 6)
        };
        for (unsigned i = 0;
             i < sizeof(raw_no_growth) / sizeof(raw_no_growth[0]) &&
             result == 0;
             ++i) {
            result = run_case(raw_no_growth[i], index++);
        }
    }

    if (result == 0) {
        result = check_argument_independence(
            make_normal(2 * ELEMENT_BYTES, 28, 0, -1));
        if (result != 0) result = 8000 + result;
    }

    // ---- Growth cases: need the fixed import fixture. ----
    if (mapped && result == 0) {
        // Exact full vectors, one spare slot short.
        for (unsigned elements = 0; elements <= MAX_ELEMENTS &&
                                     result == 0;
             ++elements) {
            const uint32_t bytes = elements * ELEMENT_BYTES;
            Snapshot s;
            s.vbegin = 0x1000u;
            s.vend = 0x1000u + bytes;
            s.vcapacity = s.vend;
            const uint32_t expected = model_capacity(s);
            const uint32_t argument = 0x50000000u + index;
            result = run_case(
                make_normal(bytes, 0, argument,
                            static_cast<int32_t>(expected)),
                index++);
        }
    }

    if (mapped && result == 0) {
        // Spare byte differences 1..27 still report zero spare slots because
        // the original divides the byte difference by 28 before comparing.
        const int32_t partial_spares[] = {1, 2, 13, 27};
        for (unsigned s = 0;
             s < sizeof(partial_spares) / sizeof(partial_spares[0]) &&
             result == 0;
             ++s) {
            for (unsigned elements = 0; elements <= MAX_ELEMENTS &&
                                         result == 0;
                 ++elements) {
                const uint32_t bytes = elements * ELEMENT_BYTES;
                Snapshot s2;
                s2.vbegin = 0x1000u;
                s2.vend = 0x1000u + bytes;
                s2.vcapacity =
                    s2.vend + static_cast<uint32_t>(partial_spares[s]);
                const uint32_t expected = model_capacity(s2);
                const uint32_t argument = 0x60000000u + index;
                result = run_case(
                    make_normal(bytes, partial_spares[s], argument,
                                static_cast<int32_t>(expected)),
                    index++);
            }
        }
    }

    if (mapped && result == 0) {
        // Negative differences -1..-27 truncate to zero spare slots too.
        const int32_t tiny_negative[] = {-1, -2, -13, -27};
        for (unsigned s = 0;
             s < sizeof(tiny_negative) / sizeof(tiny_negative[0]) &&
             result == 0;
             ++s) {
            for (unsigned elements = 0; elements <= MAX_ELEMENTS &&
                                         result == 0;
                 ++elements) {
                const uint32_t bytes = elements * ELEMENT_BYTES;
                Snapshot s2;
                s2.vbegin = 0x1000u;
                s2.vend = 0x1000u + bytes;
                s2.vcapacity =
                    s2.vend + static_cast<uint32_t>(tiny_negative[s]);
                const uint32_t expected = model_capacity(s2);
                const uint32_t argument = 0x70000000u + index;
                result = run_case(
                    make_normal(bytes, tiny_negative[s], argument,
                                static_cast<int32_t>(expected)),
                    index++);
            }
        }
    }

    if (mapped && result == 0) {
        // Completely empty header grows to one element without touching any
        // allocator input other than operator new.
        result = run_case(make_zero(0xfeedfaceu), index++);
    }

    if (mapped && result == 0) {
        result = check_argument_independence(
            make_normal(2 * ELEMENT_BYTES, 0, 0, 0));
        if (result != 0) result = 9000 + result;
    }

    if (length_error_calls != 0) {
        return 12;
    }
    if (test_get_fs_head() != expected_fs_head) {
        return 13;
    }
    if (result != 0) {
        write_hex(static_cast<uint32_t>(result));
    }
    return result;
}
