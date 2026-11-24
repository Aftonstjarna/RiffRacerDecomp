#include "impl.hpp"
#include <stddef.h>

// ---------------------------------------------------------------------------
// Freestanding test support (no libc).
// ---------------------------------------------------------------------------
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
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
        text[i] = static_cast<char>(digit < 10 ? '0' + digit : 'A' + digit - 10);
    }
    test_write(text, 9);
}

// Accepted original references, linked at their original virtual addresses.
extern "C" void RIFF_THISCALL original_wide_entry_vector_append(
    WideEntryVector*, WideEntry*);
extern "C" void RIFF_THISCALL original_wide_entry_vector_ensure_spare(
    WideEntryVector*, uint32_t);
extern "C" WideString* RIFF_THISCALL original_wide_move_construct(
    WideString*, WideString*);

// ---------------------------------------------------------------------------
// Fixed-address import fixture.  The original routines use these slots:
//   0x92d4a4 memmove, 0x92d4b0 operator delete, 0x92d4b4 operator new.
// Only those three slots are bound.  The fixture is exactly 4096 bytes.
// ---------------------------------------------------------------------------
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

enum { EVENT_CAPACITY = 512 };

struct ImportEvent {
    uint32_t kind;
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

static unsigned char allocator_pool[16384];
static uint32_t allocator_used;

extern "C" void* test_operator_new(uint32_t size) {
    uint32_t offset = (allocator_used + 15u) & ~15u;
    if (offset > static_cast<uint32_t>(sizeof(allocator_pool)) ||
        size > static_cast<uint32_t>(sizeof(allocator_pool)) - offset) {
        return 0;
    }
    allocator_used = offset + size;
    for (uint32_t i = 0; i < size; ++i) allocator_pool[offset + i] = 0xc3;
    record_event(1, size, address_of(allocator_pool + offset), 0);
    return allocator_pool + offset;
}

extern "C" void test_operator_delete(void* pointer) {
    record_event(2, address_of(pointer), 0, 0);
}

extern "C" void* test_memmove(void* destination, const void* source,
                              uint32_t count) {
    record_event(3, address_of(destination), address_of(source), count);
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

extern "C" void test_length_error(const char*) { __builtin_trap(); }
extern "C" void test_new_failure() { __builtin_trap(); }

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(function));
    unsigned char* p = oracle_iat + offset;
    for (unsigned i = 0; i < 4; ++i)
        p[i] = static_cast<unsigned char>(raw >> (8 * i));
}

// ---------------------------------------------------------------------------
// Helper spies.  The recovered member calls these accepted originals; the
// original append calls the same code directly.
// ---------------------------------------------------------------------------
static unsigned ensure_calls;
static unsigned move_calls;
static uint32_t last_ensure_argument;
static uint32_t last_move_source;

void RIFF_THISCALL WideEntryVector::ensure_spare(uint32_t end_value) {
    ++ensure_calls;
    last_ensure_argument = end_value;
    original_wide_entry_vector_ensure_spare(this, end_value);
}

void RIFF_THISCALL WideString::move_construct_from(WideString& source) {
    ++move_calls;
    last_move_source = address_of(&source);
    original_wide_move_construct(this, &source);
}

// ---------------------------------------------------------------------------
// Test-owned vector storage and element data.
// ---------------------------------------------------------------------------
static const unsigned MAX_ELEMENTS = 8;
static const unsigned ELEMENT_BYTES = 28;
static const unsigned GUARD_BYTES = 64;
static const unsigned STORAGE_BYTES =
    GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES + GUARD_BYTES;

alignas(4) static unsigned char storage[STORAGE_BYTES];
static uint16_t text_pool[12][16];
static WideEntry source_entry;
static WideEntryVector vector;
static WideEntry* source_pointer;

static uint32_t initial_begin;
static uint32_t initial_end;
static uint32_t initial_capacity_end;
static WideEntry initial_source_copy;
static unsigned expected_fs_head;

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

static WideEntry* element_at(unsigned index) {
    return reinterpret_cast<WideEntry*>(
        storage + GUARD_BYTES + index * ELEMENT_BYTES);
}

static void init_name(WideString& name, bool heap, uint32_t length,
                      unsigned seed, unsigned slot) {
    if (heap) {
        uint16_t* text = text_pool[slot];
        for (uint32_t i = 0; i < length; ++i)
            text[i] = static_cast<uint16_t>(0x0100u + seed * 31u + i * 7u);
        text[length] = 0;
        name.storage.heap = address_of(text);
        name.length = length;
        name.capacity = 12;
    } else {
        for (uint32_t i = 0; i < length && i < 8; ++i)
            name.storage.local[i] =
                static_cast<uint16_t>(0x0200u + seed * 29u + i * 5u);
        if (length < 8) name.storage.local[length] = 0;
        name.length = length;
        name.capacity = 7;
    }
}

static void init_entry(WideEntry& entry, uint32_t key, bool heap,
                       uint32_t length, unsigned seed, unsigned slot) {
    entry.leading = key;
    init_name(entry.name, heap, length, seed, slot);
}

static void fill_initial_memory() {
    fill_bytes(storage, sizeof(storage), 0xc7);
    fill_bytes(storage, GUARD_BYTES, 0xa5);
    fill_bytes(storage + GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES,
               GUARD_BYTES, 0x5a);
    fill_bytes(text_pool, sizeof(text_pool), 0xc9);
    fill_bytes(&source_entry, sizeof(source_entry), 0xdd);
}

struct CaseSpec {
    uint32_t capacity;
    uint32_t size;
    uint32_t mode;       // 0 external, 1 alias, 2 one-past-end, 3 before-begin
    uint32_t alias_index;
    bool element_heap;
    bool source_heap;
    uint32_t source_length;
    bool malformed_inline_length;
    bool zero_end_only;
    bool all_zero_header;
};

static void prepare(const CaseSpec& spec) {
    fill_initial_memory();

    if (spec.all_zero_header) {
        vector.begin = 0;
        vector.end = 0;
        vector.capacity_end = 0;
        init_entry(source_entry, 0x9000u, spec.source_heap,
                   spec.source_length, 11, 11);
        source_pointer = &source_entry;
    } else {
        for (uint32_t i = 0; i < spec.size; ++i) {
            init_entry(*element_at(i), 0x1000u + i, spec.element_heap,
                       static_cast<uint32_t>(i % 8u), i, i);
        }
        init_entry(source_entry, 0x9000u, spec.source_heap,
                   spec.malformed_inline_length ? 0xffffffffu
                                                : spec.source_length,
                   11, 11);
        if (spec.malformed_inline_length) {
            source_entry.name.length = 0xffffffffu;
            source_entry.name.capacity = 7;
            source_entry.name.storage.local[0] = 0x7777u;
        }

        const uint32_t begin = address_of(storage + GUARD_BYTES);
        vector.begin = begin;
        vector.end = spec.zero_end_only ? 0u : begin + spec.size * ELEMENT_BYTES;
        vector.capacity_end = begin + spec.capacity * ELEMENT_BYTES;

        if (spec.mode == 0) {
            source_pointer = &source_entry;
        } else if (spec.mode == 1) {
            source_pointer = element_at(spec.alias_index);
        } else if (spec.mode == 2) {
            init_entry(*element_at(spec.size), 0x9100u, spec.source_heap,
                       spec.source_length, 12, 10);
            source_pointer = element_at(spec.size);
        } else {
            WideEntry* before = reinterpret_cast<WideEntry*>(
                storage + GUARD_BYTES - ELEMENT_BYTES);
            init_entry(*before, 0x9200u, spec.source_heap,
                       spec.source_length, 13, 9);
            source_pointer = before;
        }
    }

    initial_begin = vector.begin;
    initial_end = vector.end;
    initial_capacity_end = vector.capacity_end;
    copy_bytes(&initial_source_copy, source_pointer, sizeof(WideEntry));

    allocator_used = 0;
    fill_bytes(allocator_pool, sizeof(allocator_pool), 0xc3);
    fill_bytes(events, sizeof(events), 0);
    event_count = 0;
    event_overflow = 0;
    ensure_calls = 0;
    move_calls = 0;
    last_ensure_argument = 0;
    last_move_source = 0;
}

struct Snapshot {
    uint32_t begin;
    uint32_t end;
    uint32_t capacity_end;
    unsigned char storage_copy[sizeof(storage)];
    unsigned char pool_copy[sizeof(allocator_pool)];
    unsigned char source_copy[sizeof(source_entry)];
    unsigned char texts_copy[sizeof(text_pool)];
    ImportEvent events[EVENT_CAPACITY];
    unsigned event_count;
    unsigned event_overflow;
};

static void capture(Snapshot& snapshot) {
    snapshot.begin = vector.begin;
    snapshot.end = vector.end;
    snapshot.capacity_end = vector.capacity_end;
    copy_bytes(snapshot.storage_copy, storage, sizeof(storage));
    copy_bytes(snapshot.pool_copy, allocator_pool, sizeof(allocator_pool));
    copy_bytes(snapshot.source_copy, &source_entry, sizeof(source_entry));
    copy_bytes(snapshot.texts_copy, text_pool, sizeof(text_pool));
    copy_bytes(snapshot.events, events, sizeof(events));
    snapshot.event_count = event_count;
    snapshot.event_overflow = event_overflow;
}

static bool snapshots_equal(const Snapshot& a, const Snapshot& b) {
    if (a.begin != b.begin || a.end != b.end ||
        a.capacity_end != b.capacity_end ||
        a.event_count != b.event_count ||
        a.event_overflow != b.event_overflow)
        return false;
    if (!bytes_equal(a.storage_copy, b.storage_copy, sizeof(a.storage_copy))) return false;
    if (!bytes_equal(a.pool_copy, b.pool_copy, sizeof(a.pool_copy))) return false;
    if (!bytes_equal(a.source_copy, b.source_copy, sizeof(a.source_copy))) return false;
    if (!bytes_equal(a.texts_copy, b.texts_copy, sizeof(a.texts_copy))) return false;
    if (!bytes_equal(a.events, b.events, sizeof(a.events))) return false;
    return true;
}

static bool name_consumed(const WideString& name, bool heap) {
    if (name.length != 0 || name.capacity != 7) return false;
    return heap ? name.storage.heap == 0 : name.storage.local[0] == 0;
}

static bool storage_equal_except(const Snapshot& a, const Snapshot& b,
                                 unsigned start1, unsigned end1,
                                 unsigned start2, unsigned end2) {
    for (unsigned i = 0; i < sizeof(a.storage_copy); ++i) {
        if ((i >= start1 && i < end1) || (i >= start2 && i < end2))
            continue;
        if (a.storage_copy[i] != b.storage_copy[i]) return false;
    }
    return true;
}

static int check_case(const CaseSpec& spec, const Snapshot& before,
                      const Snapshot& after) {
    const bool grows = (initial_end == initial_capacity_end);
    const bool skips_write = (initial_end == 0 && !grows);
    const unsigned alias_offset =
        GUARD_BYTES + spec.alias_index * ELEMENT_BYTES;

    // Helper dispatch and argument identity.
    if (ensure_calls != (grows ? 1u : 0u)) return 1;
    if (grows && last_ensure_argument != initial_end) return 2;
    if (move_calls != (skips_write ? 0u : 1u)) return 3;
    if (!skips_write) {
        const uint32_t expected_source =
            (spec.mode == 1
                 ? after.begin + spec.alias_index * ELEMENT_BYTES
                 : address_of(source_pointer)) +
            offsetof(WideEntry, name);
        if (last_move_source != expected_source) return 4;
    }

    // End advances by exactly one record, or to 28 when the old end was zero.
    if (skips_write) {
        if (after.end != 28u || after.begin != initial_begin ||
            after.capacity_end != initial_capacity_end)
            return 5;
    } else {
        const uint32_t written_end = after.end - ELEMENT_BYTES;
        if (after.end != written_end + ELEMENT_BYTES) return 6;
        if (grows) {
            if (after.begin == initial_begin) return 7;
            if (after.capacity_end < after.end) return 8;
            if (after.end != after.begin + (spec.size + 1u) * ELEMENT_BYTES)
                return 9;
        } else {
            if (after.begin != initial_begin) return 10;
            if (after.capacity_end != initial_capacity_end) return 11;
            if (after.end != initial_end + ELEMENT_BYTES) return 12;
        }
    }

    // Guard bytes outside a possible before-begin source must never change.
    const unsigned guard2_start = GUARD_BYTES + MAX_ELEMENTS * ELEMENT_BYTES;
    if (spec.mode == 3) {
        if (!bytes_equal(before.storage_copy, after.storage_copy, GUARD_BYTES - ELEMENT_BYTES))
            return 13;
    } else {
        if (!bytes_equal(before.storage_copy, after.storage_copy, GUARD_BYTES)) return 14;
    }
    if (!bytes_equal(before.storage_copy + guard2_start,
                     after.storage_copy + guard2_start, GUARD_BYTES))
        return 15;

    if (spec.all_zero_header) {
        if (!bytes_equal(before.storage_copy, after.storage_copy, sizeof(before.storage_copy)))
            return 16;
        return 0;
    }

    if (skips_write) {
        if (!bytes_equal(before.storage_copy, after.storage_copy, sizeof(before.storage_copy)))
            return 17;
        if (!bytes_equal(before.source_copy, after.source_copy, sizeof(before.source_copy)))
            return 18;
        if (!bytes_equal(before.texts_copy, after.texts_copy, sizeof(before.texts_copy)))
            return 19;
        if (after.event_count != 0) return 20;
        return 0;
    }

    const uint32_t destination_address = after.end - ELEMENT_BYTES;
    unsigned destination_offset = 0;
    const WideEntry* destination = 0;
    if (grows) {
        const uint32_t pool_address = address_of(allocator_pool);
        if (destination_address < pool_address ||
            destination_address - pool_address + ELEMENT_BYTES >
                sizeof(allocator_pool))
            return 21;
        destination_offset = destination_address - pool_address;
        destination = reinterpret_cast<const WideEntry*>(
            after.pool_copy + destination_offset);
    } else {
        destination_offset =
            destination_address - address_of(storage + GUARD_BYTES) + GUARD_BYTES;
        if (destination_offset + ELEMENT_BYTES > sizeof(storage)) return 21;
        destination = reinterpret_cast<const WideEntry*>(
            after.storage_copy + destination_offset);
    }
    if (destination->leading != initial_source_copy.leading) return 22;

    if (grows) {
        // Every old element must have been move-constructed at the same index
        // in the new allocation before append consumed the selected source.
        for (uint32_t i = 0; i < spec.size; ++i) {
            const unsigned old_offset = GUARD_BYTES + i * ELEMENT_BYTES;
            const unsigned new_offset = i * ELEMENT_BYTES;
            const WideEntry* old_before =
                reinterpret_cast<const WideEntry*>(before.storage_copy + old_offset);
            const WideEntry* moved =
                reinterpret_cast<const WideEntry*>(after.pool_copy + new_offset);
            const WideEntry* old_after =
                reinterpret_cast<const WideEntry*>(after.storage_copy + old_offset);
            if (moved->leading != old_before->leading) return 23;
            if (!name_consumed(old_after->name, old_before->name.capacity >= 8))
                return 24;
            const bool moved_again =
                spec.mode == 1 && i == spec.alias_index;
            if (moved_again) {
                if (!name_consumed(moved->name,
                                   old_before->name.capacity >= 8))
                    return 25;
            } else if (moved->name.length != old_before->name.length ||
                       moved->name.capacity != old_before->name.capacity) {
                return 26;
            } else if (old_before->name.capacity >= 8) {
                if (moved->name.storage.heap !=
                    old_before->name.storage.heap)
                    return 27;
            } else {
                const uint32_t words = old_before->name.length + 1u;
                if (words <= 8 &&
                    !bytes_equal(moved->name.storage.local,
                                 old_before->name.storage.local,
                                 words * 2u))
                    return 28;
            }
        }
        // Old storage outside the moved elements is untouched.
        for (unsigned i = 0; i < sizeof(storage); ++i) {
            bool in_element = false;
            for (uint32_t e = 0; e < spec.size; ++e) {
                const unsigned start = GUARD_BYTES + e * ELEMENT_BYTES;
                if (i >= start && i < start + ELEMENT_BYTES) {
                    in_element = true;
                    break;
                }
            }
            if (!in_element && before.storage_copy[i] != after.storage_copy[i])
                return 28;
        }
    } else {
        unsigned source_start = 0;
        unsigned source_end = 0;
        if (spec.mode == 1) {
            source_start = alias_offset;
            source_end = alias_offset + ELEMENT_BYTES;
        } else if (spec.mode == 3) {
            source_start = GUARD_BYTES - ELEMENT_BYTES;
            source_end = GUARD_BYTES;
        }
        if (!storage_equal_except(before, after,
                                  destination_offset,
                                  destination_offset + ELEMENT_BYTES,
                                  source_start, source_end))
            return 30;
    }

    // External source ownership is consumed; an aliased source lies in the
    // vector and its move-from side effect is covered by the snapshot.
    if (spec.mode == 0) {
        if (!name_consumed(source_entry.name, spec.source_heap)) return 31;
        if (spec.source_heap) {
            if (destination->name.storage.heap !=
                initial_source_copy.name.storage.heap)
                return 31;
            if (destination->name.length != initial_source_copy.name.length ||
                destination->name.capacity != initial_source_copy.name.capacity)
                return 32;
        } else if (!spec.malformed_inline_length) {
            const unsigned words = initial_source_copy.name.length + 1u;
            if (words <= 8 &&
                !bytes_equal(destination->name.storage.local,
                             initial_source_copy.name.storage.local,
                             words * 2u))
                return 33;
            if (destination->name.length != initial_source_copy.name.length ||
                destination->name.capacity != initial_source_copy.name.capacity)
                return 34;
        } else {
            if (destination->name.length != 0xffffffffu ||
                destination->name.capacity != 7)
                return 35;
        }
    }

    if (grows && !bytes_equal(before.texts_copy, after.texts_copy, sizeof(before.texts_copy)))
        return 36;
    return 0;
}

// ---------------------------------------------------------------------------
// Case execution.
// ---------------------------------------------------------------------------
static int run_case(const CaseSpec& spec, unsigned case_number) {
    prepare(spec);
    Snapshot before;
    capture(before);

    vector.append(*source_pointer);
    if (test_get_fs_head() != expected_fs_head) return 5000 + static_cast<int>(case_number);
    Snapshot cpp_result;
    capture(cpp_result);

    const int cpp_check = check_case(spec, before, cpp_result);
    if (cpp_check != 0) return 1000 + static_cast<int>(case_number) * 64 +
                                       cpp_check;

    prepare(spec);
    original_wide_entry_vector_append(&vector, source_pointer);
    if (test_get_fs_head() != expected_fs_head) return 6000 + static_cast<int>(case_number);
    Snapshot original_result;
    capture(original_result);

    if (!snapshots_equal(cpp_result, original_result))
        return 1000 + static_cast<int>(case_number) * 64 + 63;
    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(WideString) == 24, "wide string layout");
    static_assert(sizeof(WideEntry) == 28, "wide entry layout");
    static_assert(sizeof(WideEntryVector) == 12, "vector header layout");
    static_assert(offsetof(WideString, length) == 16, "string length offset");
    static_assert(offsetof(WideString, capacity) == 20, "string capacity offset");
    static_assert(offsetof(WideEntry, name) == 4, "entry name offset");

    uint32_t fs_storage[16];
    fs_storage[0] = 0xffffffffu;
    if (test_install_fs(fs_storage) != 0) return 1;
    expected_fs_head = test_get_fs_head();
    if (expected_fs_head != fs_storage[0]) return 4;
    const unsigned fs_head = expected_fs_head;

    const bool mapped =
        address_of(oracle_iat) == 0x92d000u;
    if (mapped) {
        bind_slot(0x4a4u, &test_memmove);
        bind_slot(0x4b0u, &test_operator_delete);
        bind_slot(0x4b4u, &test_operator_new);
        bind_slot(0x164u, &test_new_failure);
        bind_slot(0x168u, &test_length_error);
    }

    unsigned cases = 0;
    int result = 0;

    // No-growth heap-source append: no import callbacks are needed.
    for (uint32_t capacity = 1; capacity <= 7 && result == 0; ++capacity) {
        for (uint32_t size = 0; size < capacity && result == 0; ++size) {
            for (uint32_t length = 0; length <= 7 && result == 0; ++length) {
                CaseSpec spec = {capacity, size, 0, 0, true, true, length,
                                 false, false, false};
                result = run_case(spec, cases++);
            }
        }
    }

    // No-growth heap aliasing: source is an existing element.
    for (uint32_t capacity = 2; capacity <= 7 && result == 0; ++capacity) {
        for (uint32_t size = 1; size < capacity && result == 0; ++size) {
            for (uint32_t index = 0; index < size && result == 0; ++index) {
                for (uint32_t length = 0; length <= 7 && result == 0; ++length) {
                    CaseSpec spec = {capacity, size, 1, index, true, true,
                                     length, false, false, false};
                    result = run_case(spec, cases++);
                }
            }
        }
    }

    // Malformed zero end with nonzero capacity: no write, only end becomes 28.
    for (uint32_t length = 0; length <= 7 && result == 0; ++length) {
        CaseSpec spec = {2, 0, 0, 0, true, true, length,
                         false, true, false};
        result = run_case(spec, cases++);
        if (result == 0 && test_get_fs_head() != fs_head) return 2;
    }

    // The inline/memmove, self-move and growth paths need the fixed IAT.
    if (mapped && result == 0) {
        // No-growth inline sources.
        for (uint32_t capacity = 1; capacity <= 7 && result == 0; ++capacity) {
            for (uint32_t size = 0; size < capacity && result == 0; ++size) {
                for (uint32_t length = 0; length <= 7 && result == 0; ++length) {
                    CaseSpec spec = {capacity, size, 0, 0, false, false,
                                     length, false, false, false};
                    result = run_case(spec, cases++);
                }
            }
        }

        // No-growth inline aliases.
        for (uint32_t capacity = 2; capacity <= 7 && result == 0; ++capacity) {
            for (uint32_t size = 1; size < capacity && result == 0; ++size) {
                for (uint32_t index = 0; index < size && result == 0; ++index) {
                    for (uint32_t length = 0; length <= 7 && result == 0;
                         ++length) {
                        CaseSpec spec = {capacity, size, 1, index, false,
                                         false, length, false, false, false};
                        result = run_case(spec, cases++);
                    }
                }
            }
        }

        // Argument exactly at end (one past the last element), no growth.
        for (uint32_t capacity = 1; capacity <= 6 && result == 0; ++capacity) {
            for (uint32_t size = 0; size < capacity && result == 0; ++size) {
                CaseSpec spec = {capacity, size, 2, 0, false, false, 3,
                                 false, false, false};
                result = run_case(spec, cases++);
            }
        }

        // Argument immediately below begin (external, not aliased).
        for (uint32_t length = 0; length <= 7 && result == 0; ++length) {
            CaseSpec spec = {3, 1, 3, 0, false, false, length,
                             false, false, false};
            result = run_case(spec, cases++);
        }

        // Malformed inline length 0xffffffff wraps length+1 to zero and skips
        // the original memmove.
        {
            CaseSpec spec = {2, 0, 0, 0, false, false, 0,
                             true, false, false};
            result = run_case(spec, cases++);
        }

        // Growth from a completely zero header.
        if (result == 0) {
            CaseSpec spec = {0, 0, 0, 0, false, true, 4, false, false, true};
            result = run_case(spec, cases++);
        }

        // Growth with all heap-backed element names.
        for (uint32_t capacity = 1; capacity <= 5 && result == 0; ++capacity) {
            for (uint32_t mode = 0; mode < 2 && result == 0; ++mode) {
                CaseSpec spec = {capacity, capacity, mode,
                                 mode == 1 ? 0u : 0u, true, true, 5,
                                 false, false, false};
                result = run_case(spec, cases++);
            }
        }

        // Growth with all inline element names.
        for (uint32_t capacity = 1; capacity <= 5 && result == 0; ++capacity) {
            for (uint32_t mode = 0; mode < 2 && result == 0; ++mode) {
                CaseSpec spec = {capacity, capacity, mode, 0, false, false, 6,
                                 false, false, false};
                result = run_case(spec, cases++);
            }
        }

        // Growth where the aliased source is the last existing element.
        for (uint32_t capacity = 1; capacity <= 5 && result == 0; ++capacity) {
            CaseSpec spec = {capacity, capacity, 1, capacity - 1, true, true,
                             4, false, false, false};
            result = run_case(spec, cases++);
        }
    }

    if (result != 0) {
        test_write("FAIL ", 5);
        write_hex(static_cast<uint32_t>(result));
        return result;
    }
    if (test_get_fs_head() != fs_head) return 3;

    test_write("wide-entry-vector-append checks passed\n",
               sizeof("wide-entry-vector-append checks passed\n") - 1);
    return 0;
}
