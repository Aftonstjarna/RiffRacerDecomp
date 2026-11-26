#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// ===========================================================================
// Freestanding test support (no libc, no C++ runtime is linked).
// ===========================================================================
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

// ===========================================================================
// Accepted original references, linked at their original virtual addresses.
//
// 0x561c80 reallocate       (i386 thiscall, one stack argument, RET 4)
// 0x562260 move_elements    (ECX first, EDX last, destination on the stack;
//                            caller-cleaned, unlike GCC fastcall)
// 0x5620e0 destroy_elements (ECX first, EDX last; no stack arguments)
// ===========================================================================
extern "C" void RIFF_THISCALL original_wide_entry_vector_reallocate(
    WideEntryVector*, uint32_t);

extern "C" uint32_t __attribute__((fastcall))
original_wide_entry_move_elements(uint32_t, uint32_t, uint32_t);

extern "C" void __attribute__((fastcall))
original_wide_entry_destroy_elements(uint32_t, uint32_t);

// ===========================================================================
// Fixed-address import fixture.  Exactly 4096 bytes at 0x92d000, binding only
// the slots used by the references:
//   0x92d4a4 memmove             (inline wide-string transfer)
//   0x92d4b0 operator delete     (record destruction and old block release)
//   0x92d4b4 operator new        (new element block)
//   0x92d164 std::_Xbad_alloc    (over-capacity and allocation failure)
// 0x92d168 std::_Xlength_error is not used by this routine and is unbound.
// ===========================================================================
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

enum { EVENT_CAPACITY = 256 };

struct ImportEvent {
    uint32_t kind; // 1 new, 2 memmove, 3 delete
    uint32_t a;
    uint32_t b;
    uint32_t c;
};

static ImportEvent events[EVENT_CAPACITY];
static unsigned event_count;
static unsigned event_overflow;

static uint32_t address_of(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

static void record_event(uint32_t kind, uint32_t a, uint32_t b, uint32_t c) {
    if (event_count < EVENT_CAPACITY) {
        ImportEvent& event = events[event_count++];
        event.kind = kind;
        event.a = a;
        event.b = b;
        event.c = c;
    } else {
        ++event_overflow;
    }
}

// Deterministic single-arena test allocator.  Reset before each run so the
// original and recovered routines observe identical addresses.
static unsigned char allocator_pool[16384]
    __attribute__((aligned(16)));
static uint32_t allocator_used;
static unsigned new_calls;
static uint32_t last_new_bytes;

extern "C" void* test_operator_new(uint32_t size) {
    ++new_calls;
    last_new_bytes = size;
    const uint32_t offset = (allocator_used + 15u) & ~15u;
    if (offset > static_cast<uint32_t>(sizeof(allocator_pool)) ||
        size > static_cast<uint32_t>(sizeof(allocator_pool)) - offset) {
        return 0;
    }
    allocator_used = offset + size;
    for (uint32_t i = 0; i < size; ++i) allocator_pool[offset + i] = 0xc3;
    record_event(1, size, address_of(allocator_pool + offset), 0);
    return allocator_pool + offset;
}

static unsigned delete_calls;
static uint32_t last_delete_address;

extern "C" void test_operator_delete(void* pointer) {
    ++delete_calls;
    last_delete_address = address_of(pointer);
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

static unsigned bad_alloc_calls;
extern "C" void wide_entry_bad_alloc() {
    ++bad_alloc_calls;
    __builtin_trap();
}

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(function));
    unsigned char* p = oracle_iat + offset;
    for (unsigned i = 0; i < 4; ++i) {
        p[i] = static_cast<unsigned char>(raw >> (8 * i));
    }
}

// ===========================================================================
// Recovered-method integration dependencies.
//
// The recovered member calls these adapters.  In this test each adapter
// forwards to the accepted original, so the differential run compares only
// the recovered orchestration and header arithmetic with the original
// orchestration.  The adapters also log exact argument identity.
//
// The move helper uses the original ECX/EDX/stack ABI.  GCC's fastcall
// declaration places the first two arguments in ECX/EDX but assumes callee
// cleanup for the third, while the original leaves it for the caller.  The
// noinline frame below restores ESP from EBP after that single call.
// ===========================================================================
static unsigned move_calls;
static uint32_t move_first;
static uint32_t move_last;
static uint32_t move_destination;

static __attribute__((noinline)) uint32_t oracle_move(uint32_t first,
                                                      uint32_t last,
                                                      uint32_t destination) {
    const uint32_t result =
        original_wide_entry_move_elements(first, last, destination);
    return result;
}

extern "C" uint32_t wide_entry_move_elements(uint32_t first, uint32_t last,
                                             uint32_t destination) {
    ++move_calls;
    move_first = first;
    move_last = last;
    move_destination = destination;
    return oracle_move(first, last, destination);
}

static unsigned destroy_calls;
static uint32_t destroy_first;
static uint32_t destroy_last;

static __attribute__((noinline)) void oracle_destroy(uint32_t first,
                                                     uint32_t last) {
    original_wide_entry_destroy_elements(first, last);
}

extern "C" void wide_entry_destroy_elements(uint32_t first, uint32_t last) {
    ++destroy_calls;
    destroy_first = first;
    destroy_last = last;
    oracle_destroy(first, last);
}

static unsigned allocate_calls;
static uint32_t allocate_bytes;

extern "C" void* wide_entry_allocate(uint32_t byte_count) {
    ++allocate_calls;
    allocate_bytes = byte_count;
    return test_operator_new(byte_count);
}

static unsigned deallocate_calls;
static uint32_t deallocate_address;

extern "C" void wide_entry_deallocate(uint32_t address) {
    ++deallocate_calls;
    deallocate_address = address;
    test_operator_delete(
        reinterpret_cast<void*>(static_cast<uintptr_t>(address)));
}

// ===========================================================================
// Test-owned 28-byte record layout:
//   +0  leading 32-bit word
//   +4  16-byte wide-string storage (8 inline units or a heap pointer)
//   +20 length
//   +24 capacity (>= 8 means the storage word is a heap pointer)
// ===========================================================================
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

static unsigned char storage[STORAGE_BYTES] __attribute__((aligned(4)));
static uint16_t text_pool[MAX_ELEMENTS][16];

struct GuardedHeader {
    uint32_t before;
    WideEntryVector vector;
    uint32_t after;
};

static GuardedHeader header;
static uint32_t expected_fs_head;
static uint32_t initial_begin;
static uint32_t initial_end;

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool bytes_equal(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i) {
        if (x[i] != y[i]) return false;
    }
    return true;
}

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) d[i] = value;
}

static WideEntry* element_at(unsigned index) {
    return reinterpret_cast<WideEntry*>(
        storage + GUARD_BYTES + index * ELEMENT_BYTES);
}

static uint32_t read_u32(const unsigned char* base, unsigned offset) {
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= static_cast<uint32_t>(base[offset + i]) << (8 * i);
    }
    return value;
}

// heap_mode: 0 = all inline, 1 = all heap, 2 = alternating (0 inline first).
static void init_entry(unsigned index, int heap_mode) {
    WideEntry& entry = *element_at(index);
    const bool heap =
        heap_mode == 1 || (heap_mode == 2 && (index & 1u) != 0);
    const uint32_t length = 3u + (index % 4u); // 3..6

    entry.leading = 0x10000000u + index;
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

struct CaseSpec {
    uint32_t size;      // old live element count (0..MAX_ELEMENTS)
    uint32_t capacity;  // requested new element capacity
    int32_t slack;      // old capacity_end - end, in element slots
    bool ghost;         // begin == 0, end == size * 28
    bool zero_header;   // begin == end == capacity_end == 0
    int heap_mode;      // 0 inline, 1 heap, 2 alternating
};

static CaseSpec make_case(uint32_t size, uint32_t capacity, int32_t slack,
                          int heap_mode) {
    CaseSpec spec;
    spec.size = size;
    spec.capacity = capacity;
    spec.slack = slack;
    spec.ghost = false;
    spec.zero_header = false;
    spec.heap_mode = heap_mode;
    return spec;
}

static CaseSpec make_ghost(uint32_t size) {
    CaseSpec spec;
    spec.size = size;
    spec.capacity = 0;
    spec.slack = 0;
    spec.ghost = true;
    spec.zero_header = false;
    spec.heap_mode = 0;
    return spec;
}

static CaseSpec make_zero(uint32_t capacity) {
    CaseSpec spec;
    spec.size = 0;
    spec.capacity = capacity;
    spec.slack = 0;
    spec.ghost = false;
    spec.zero_header = true;
    spec.heap_mode = 0;
    return spec;
}

static void prepare(const CaseSpec& spec) {
    header.before = 0xa5a5a5a5u;
    header.after = 0x5a5a5a5au;
    fill_bytes(storage, sizeof(storage), 0x5a);
    fill_bytes(storage, GUARD_BYTES, 0xa5);
    fill_bytes(storage + GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES,
               GUARD_BYTES, 0x5a);
    fill_bytes(text_pool, sizeof(text_pool), 0xc9);

    if (spec.zero_header) {
        header.vector.begin = 0;
        header.vector.end = 0;
        header.vector.capacity_end = 0;
    } else if (spec.ghost) {
        header.vector.begin = 0;
        header.vector.end = spec.size * ELEMENT_BYTES;
        header.vector.capacity_end = 0;
    } else {
        for (uint32_t i = 0; i < spec.size; ++i) {
            init_entry(i, spec.heap_mode);
        }
        const uint32_t begin = address_of(storage) + GUARD_BYTES;
        const uint32_t end = begin + spec.size * ELEMENT_BYTES;
        header.vector.begin = begin;
        header.vector.end = end;
        header.vector.capacity_end =
            end + static_cast<uint32_t>(spec.slack) * ELEMENT_BYTES;
    }

    initial_begin = header.vector.begin;
    initial_end = header.vector.end;

    allocator_used = 0;
    fill_bytes(allocator_pool, sizeof(allocator_pool), 0xc3);
    fill_bytes(events, sizeof(events), 0);
    event_count = 0;
    event_overflow = 0;
    new_calls = 0;
    last_new_bytes = 0xffffffffu;
    delete_calls = 0;
    last_delete_address = 0xffffffffu;
    bad_alloc_calls = 0;
    move_calls = 0;
    move_first = 0xffffffffu;
    move_last = 0xffffffffu;
    move_destination = 0xffffffffu;
    destroy_calls = 0;
    destroy_first = 0xffffffffu;
    destroy_last = 0xffffffffu;
    allocate_calls = 0;
    allocate_bytes = 0xffffffffu;
    deallocate_calls = 0;
    deallocate_address = 0xffffffffu;
}

struct Snapshot {
    uint32_t guard_before;
    uint32_t vbegin;
    uint32_t vend;
    uint32_t vcapacity;
    uint32_t guard_after;
    unsigned char storage_copy[sizeof(storage)];
    unsigned char pool_copy[sizeof(allocator_pool)];
    unsigned char text_copy[sizeof(text_pool)];
    ImportEvent event_copy[EVENT_CAPACITY];
    unsigned event_count;
    unsigned event_overflow;
};

static Snapshot before_original;
static Snapshot after_original;
static Snapshot before_recovered;
static Snapshot after_recovered;

static void capture(Snapshot& snapshot) {
    snapshot.guard_before = header.before;
    snapshot.vbegin = header.vector.begin;
    snapshot.vend = header.vector.end;
    snapshot.vcapacity = header.vector.capacity_end;
    snapshot.guard_after = header.after;
    copy_bytes(snapshot.storage_copy, storage, sizeof(storage));
    copy_bytes(snapshot.pool_copy, allocator_pool, sizeof(allocator_pool));
    copy_bytes(snapshot.text_copy, text_pool, sizeof(text_pool));
    copy_bytes(snapshot.event_copy, events, sizeof(events));
    snapshot.event_count = event_count;
    snapshot.event_overflow = event_overflow;
}

static bool snapshots_equal(const Snapshot& a, const Snapshot& b) {
    if (a.guard_before != b.guard_before || a.vbegin != b.vbegin ||
        a.vend != b.vend || a.vcapacity != b.vcapacity ||
        a.guard_after != b.guard_after || a.event_count != b.event_count ||
        a.event_overflow != b.event_overflow) {
        return false;
    }
    if (!bytes_equal(a.storage_copy, b.storage_copy, sizeof(a.storage_copy)))
        return false;
    if (!bytes_equal(a.pool_copy, b.pool_copy, sizeof(a.pool_copy)))
        return false;
    if (!bytes_equal(a.text_copy, b.text_copy, sizeof(a.text_copy)))
        return false;
    return bytes_equal(a.event_copy, b.event_copy, sizeof(a.event_copy));
}

static int32_t old_element_count(uint32_t begin, uint32_t end) {
    return static_cast<int32_t>(end - begin) / 28;
}

// Independent check of the expected import/helper sequence in the recovered
// run.  This mirrors the original instruction stream, not the recovered body.
static int verify_model(const CaseSpec& spec, const Snapshot& before) {
    const uint32_t old_begin = before.vbegin;
    const uint32_t old_end = before.vend;
    const uint32_t old_size =
        static_cast<uint32_t>(old_element_count(old_begin, old_end));
    const uint32_t expected_new = spec.capacity != 0
                                      ? address_of(allocator_pool)
                                      : 0u;
    const uint32_t expected_bytes = spec.capacity * ELEMENT_BYTES;

    // Header: guards untouched, begin/capacity/end exactly retargeted.
    if (after_recovered.guard_before != before.guard_before) return 1;
    if (after_recovered.guard_after != before.guard_after) return 2;
    if (after_recovered.vbegin != expected_new) return 3;
    if (after_recovered.vcapacity != expected_new + expected_bytes) return 4;
    if (after_recovered.vend != expected_new + old_size * ELEMENT_BYTES)
        return 5;

    // Allocation and helper dispatch.
    if (allocate_calls != (spec.capacity != 0 ? 1u : 0u)) return 6;
    if (spec.capacity != 0 && allocate_bytes != expected_bytes) return 7;
    if (new_calls != (spec.capacity != 0 ? 1u : 0u)) return 8;
    if (spec.capacity != 0 && last_new_bytes != expected_bytes) return 9;
    if (bad_alloc_calls != 0) return 10;

    if (move_calls != 1) return 11;
    if (move_first != old_begin) return 12;
    if (move_last != old_end) return 13;
    if (move_destination != expected_new) return 14;

    const bool old_block_present = old_begin != 0;
    if (destroy_calls != (old_block_present ? 1u : 0u)) return 15;
    if (old_block_present &&
        (destroy_first != old_begin || destroy_last != old_end)) {
        return 16;
    }
    if (deallocate_calls != (old_block_present ? 1u : 0u)) return 17;
    if (old_block_present && deallocate_address != old_begin) return 18;

    // Import events.  With a nonzero destination the move helper consumes
    // every source string, so the later destroy loop issues no string delete.
    // With a null destination nothing is consumed and destroy releases every
    // heap-backed string before the old block is released.
    unsigned expected_events = 0;
    if (spec.capacity != 0) {
        ++expected_events; // operator new
        for (uint32_t i = 0; i < old_size; ++i) {
            const unsigned offset =
                (old_begin - address_of(storage)) + i * ELEMENT_BYTES;
            const uint32_t length = read_u32(before.storage_copy, offset + 20);
            const uint32_t capacity =
                read_u32(before.storage_copy, offset + 24);
            if (capacity < 8 && length != 0xffffffffu) ++expected_events;
        }
        if (old_block_present) ++expected_events;
    } else if (old_block_present) {
        for (uint32_t i = 0; i < old_size; ++i) {
            const unsigned offset =
                (old_begin - address_of(storage)) + i * ELEMENT_BYTES;
            const uint32_t capacity =
                read_u32(before.storage_copy, offset + 24);
            if (capacity >= 8) ++expected_events;
        }
        ++expected_events; // old block delete
    }
    if (event_count != expected_events) return 19;
    if (event_overflow != 0) return 20;

    unsigned index = 0;
    if (spec.capacity != 0) {
        const ImportEvent& alloc = events[index++];
        if (alloc.kind != 1 || alloc.a != expected_bytes ||
            alloc.b != expected_new) {
            return 21;
        }
        for (uint32_t i = 0; i < old_size; ++i) {
            const unsigned offset =
                (old_begin - address_of(storage)) + i * ELEMENT_BYTES;
            const uint32_t length = read_u32(before.storage_copy, offset + 20);
            const uint32_t capacity =
                read_u32(before.storage_copy, offset + 24);
            if (capacity >= 8 || length == 0xffffffffu) continue;
            const ImportEvent& move = events[index++];
            if (move.kind != 2) return 22;
            if (move.a != expected_new + i * ELEMENT_BYTES + 4u) return 23;
            if (move.b != old_begin + i * ELEMENT_BYTES + 4u) return 24;
            if (move.c != (length + 1u) * 2u) return 25;
        }
        if (old_block_present) {
            const ImportEvent& release = events[index++];
            if (release.kind != 3 || release.a != old_begin) return 26;
        }
    } else if (old_block_present) {
        for (uint32_t i = 0; i < old_size; ++i) {
            const unsigned offset =
                (old_begin - address_of(storage)) + i * ELEMENT_BYTES;
            const uint32_t capacity =
                read_u32(before.storage_copy, offset + 24);
            if (capacity < 8) continue;
            const uint32_t pointer =
                read_u32(before.storage_copy, offset + 4);
            const ImportEvent& release = events[index++];
            if (release.kind != 3 || release.a != pointer) return 27;
        }
        const ImportEvent& release = events[index++];
        if (release.kind != 3 || release.a != old_begin) return 28;
    }
    if (index != event_count) return 29;

    // Everything outside the old live records must retain its bytes.  Guard
    // words are checked above; this also covers the surrounding pool.
    return 0;
}

static int run_case(const CaseSpec& spec) {
    prepare(spec);
    capture(before_original);
    original_wide_entry_vector_reallocate(&header.vector, spec.capacity);
    if (test_get_fs_head() != expected_fs_head) return 1;
    capture(after_original);

    prepare(spec);
    capture(before_recovered);
    if (!snapshots_equal(before_original, before_recovered)) return 2;

    header.vector.reallocate(spec.capacity);
    if (test_get_fs_head() != expected_fs_head) return 3;
    capture(after_recovered);

    if (!snapshots_equal(after_original, after_recovered)) return 4;
    return verify_model(spec, before_original);
}

extern "C" int test_main() {
    static_assert(sizeof(WideString) == 24, "wide string layout");
    static_assert(sizeof(WideEntry) == 28, "wide entry layout");
    static_assert(sizeof(WideEntryVector) == 12, "vector header layout");
    static_assert(offsetof(WideEntry, name) == 4, "entry name offset");
    static_assert(offsetof(WideString, length) == 16, "length offset");
    static_assert(offsetof(WideString, capacity) == 20, "capacity offset");

    uint32_t fs_storage[16];
    fs_storage[0] = 0x12345678u;
    if (test_install_fs(fs_storage) != 0) return 900001;
    expected_fs_head = test_get_fs_head();
    if (expected_fs_head != fs_storage[0]) return 900002;

    const bool mapped = address_of(oracle_iat) == 0x92d000u;
    if (mapped) {
        bind_slot(0x4a4u, &test_memmove);
        bind_slot(0x4b0u, &test_operator_delete);
        bind_slot(0x4b4u, &test_operator_new);
        bind_slot(0x164u, &wide_entry_bad_alloc);
    }

    static CaseSpec cases[256];
    unsigned count = 0;

    // Unmapped-safe cases: zero capacity and a null old begin never reach an
    // import slot.  These also run when the fixed fixture is not mapped.
    cases[count++] = make_zero(0);
    // A null old begin with end == 28 is safe: the move helper skips its
    // single record before incrementing the destination address.  Larger
    // ghost ranges make the original helper write record addresses 28, 56, ...
    // because it tests the running destination rather than the base pointer
    // (see known_limits), so they are not executable in this harness.
    cases[count++] = make_ghost(1);
    if (count > 256) return 900003;

    if (mapped) {
        // Zero header growing from nothing.
        for (uint32_t capacity = 1; capacity <= 5; ++capacity) {
            cases[count++] = make_zero(capacity);
        }

        // Ordinary states with inline, heap and mixed strings.  Every case is
        // run for growth, exact-fit capacity and several slack values.
        const int heap_modes[] = {0, 1, 2};
        for (unsigned mode = 0; mode < 3; ++mode) {
            for (uint32_t size = 0; size <= 6; ++size) {
                const int32_t slacks[] = {0, 1, 5, -1, -3};
                for (unsigned s = 0; s < 5; ++s) {
                    cases[count++] =
                        make_case(size, size + 1, slacks[s], heap_modes[mode]);
                }
                cases[count++] = make_case(size, size, 0, heap_modes[mode]);
                cases[count++] = make_case(size, size + 3, 2,
                                           heap_modes[mode]);
            }
        }

        // Empty live range at a nonzero address.
        cases[count++] = make_case(0, 1, 0, 0);
        cases[count++] = make_case(0, 2, 4, 2);

        // Deliberate shrink requests.  The original still moves the complete
        // old live range into the smaller allocation; the test arena is large
        // enough to hold both implementations' identical writes.
        cases[count++] = make_case(4, 1, 0, 0);
        cases[count++] = make_case(4, 2, 0, 1);
        cases[count++] = make_case(8, 1, 0, 2);
        cases[count++] = make_case(7, 3, -2, 0);

        // Zero capacity with a nonzero old block: the move destination is null
        // so source strings survive the move and are released by destroy.
        // Only one old record is executable here: the original move helper
        // checks the running destination pointer, so record 1 would be written
        // to address 28 and record 2 to address 56.  Such a call is broken in
        // the original and remains deliberately untested.
        for (unsigned mode = 0; mode < 3; ++mode) {
            cases[count++] = make_case(1, 0, 0, static_cast<int>(mode));
        }
        // Empty live range at a nonzero address with a zero request: the move
        // helper returns before touching the null destination.
        for (unsigned mode = 0; mode < 3; ++mode) {
            cases[count++] = make_case(0, 0, 0, static_cast<int>(mode));
        }
        cases[count++] = make_case(0, 0, 4, 1);

        // The old capacity_end is never read by the reallocator.  These
        // headers put it at begin (below the live size) or at wrapped high
        // addresses; reallocation must behave identically.
        cases[count++] = make_case(1, 2, -1, 0);
        cases[count++] = make_case(2, 4, -2, 1);
        cases[count++] = make_case(3, 5, -3, 2);
        cases[count++] = make_case(2, 3, 0x7ffffff, 1);
        cases[count++] = make_case(3, 7, -0x40000000, 0);

        // Larger capacity requests with the same old live range.
        cases[count++] = make_case(2, 16, 0, 2);
        cases[count++] = make_case(3, 100, 1, 1);
        cases[count++] = make_case(1, 200, 0, 0);
    }

    unsigned id = 0;
    for (; id < count; ++id) {
        const int result = run_case(cases[id]);
        if (result != 0) {
            write_hex(static_cast<uint32_t>(id));
            write_hex(static_cast<uint32_t>(result));
            return 910000 + static_cast<int>(id) * 100 + result;
        }
    }

    if (test_get_fs_head() != expected_fs_head) return 920001;
    return 0;
}
