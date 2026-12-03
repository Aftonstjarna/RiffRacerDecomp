#include "impl.hpp"

using riff_recovered::ResourcePointerRecord;
using riff_recovered::ResourcePointerVector;
using riff_recovered::ScalarDelete;

// ---------------------------------------------------------------------------
// Freestanding harness support.  The trusted runtime provides _start,
// test_write, test_get_mxcsr/test_set_mxcsr and the FS helpers.  No 32-bit C
// runtime is linked, so only memcpy/memset are supplied here.
// ---------------------------------------------------------------------------
extern "C" void test_write(const char*, unsigned);
extern "C" int test_main();

extern "C" void* memcpy(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i != count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char byte = static_cast<unsigned char>(value);
    for (unsigned i = 0; i != count; ++i) d[i] = byte;
    return destination;
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i != count; ++i) d[i] = s[i];
}

static bool same_bytes(const void* left, const void* right, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i != count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Accepted original oracles.  The target is the assigned thiscall routine;
// pool-slot-release is the direct dependency at 0x426be0.  Pool allocation is
// used only to build valid arena fixtures and is itself accepted evidence.
// ---------------------------------------------------------------------------
extern "C" void __attribute__((thiscall))
original_resource_pointer_vector_storage_dispose(ResourcePointerVector*);

extern "C" void __attribute__((thiscall))
original_pool_slot_release(ResourcePointerRecord*);

extern "C" void __attribute__((thiscall))
original_pool_string_allocate(uint32_t* destination_offset, const char* text);

// The original target reads the scalar operator-delete import at VA 0x92d4b0.
// Bind that slot inside the audited 4096-byte shared IAT fixture; only this one
// 4-byte slot is used.
extern "C" {
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4)));
unsigned char shared_globals[0x1f000]
    __attribute__((section(".shared_globals"), used, aligned(4)));
}

static uint32_t* shared_word(unsigned offset) {
    return reinterpret_cast<uint32_t*>(shared_globals + offset);
}

static ScalarDelete* delete_import_slot() {
    return reinterpret_cast<ScalarDelete*>(shared_iat + 0x4b0u);
}

static void set_pool_arena(unsigned char* arena) {
    *shared_word(0xcb38u) = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(arena));
}

// ---------------------------------------------------------------------------
// Dependency double: the recovered member calls pool-slot-release through this
// integration point.  The callback counts calls and then executes the same
// accepted original helper that the original target calls directly.
// ---------------------------------------------------------------------------
static unsigned recovered_release_calls;

extern "C" void
riff_recovered_pool_slot_release(ResourcePointerRecord* slot) {
    ++recovered_release_calls;
    original_pool_slot_release(slot);
}

// ---------------------------------------------------------------------------
// Audited scalar-delete callback.  The original and recovered routines both
// reach this exact callback through their respective delete bindings.  It
// records the argument and verifies that the vector's three words have not been
// cleared before the deallocator returns.
// ---------------------------------------------------------------------------
static unsigned delete_calls;
static unsigned callback_errors;
static void* expected_delete_argument;
static ResourcePointerVector* active_vector;
static ResourcePointerVector before_delete_vector;
static ResourcePointerRecord* active_elements;
static int active_count;

static void __attribute__((cdecl)) audited_delete(void* pointer) {
    ++delete_calls;
    if (pointer != expected_delete_argument) ++callback_errors;
    if (active_vector->begin != before_delete_vector.begin ||
        active_vector->end != before_delete_vector.end ||
        active_vector->capacity_end != before_delete_vector.capacity_end) {
        ++callback_errors;
    }
    // The deallocator is reached only after every in-range pool slot has been
    // released; reference counts and the surrounding guard words are untouched.
    for (int i = 0; i != active_count; ++i) {
        if (active_elements[i].pool_offset != 0) ++callback_errors;
        const uint32_t expected_reference_count =
            0x87650000u + static_cast<unsigned>(i) * 0x01010101u;
        if (active_elements[i].reference_count != expected_reference_count)
            ++callback_errors;
    }
}

// ---------------------------------------------------------------------------
// Fixture: guards surround the vector and its element storage, followed by a
// complete 128 KiB pool arena and a trailing guard.  Element 8 (if addressed)
// acts as a sentinel beyond normal one-past-end use.
// ---------------------------------------------------------------------------
struct Fixture {
    uint32_t pre_guard[4];
    ResourcePointerVector vector;
    ResourcePointerRecord elements[9];
    uint32_t middle_guard[4];
    unsigned char arena[0x20000];
    uint32_t post_guard[4];
};

static Fixture fixture_a;
static Fixture fixture_b;

struct CaseSpec {
    unsigned seed;
    int nonnull_begin;
    int count;                 // elements in [begin,end), 0..8
    int capacity_index;        // capacity pointer = elements + capacity_index
    unsigned allocated_mask;   // elements given a real pooled allocation
    unsigned zero_mask;        // allocated elements changed to offset zero
};

static const char* const allocation_names[8] = {
    "a", "bb", "ccc", "dddd", "eeeee", "ffffff", "ggggggg", "hhhhhhhh"
};

static unsigned fixture_errors;

static void build_fixture(Fixture& fixture, const CaseSpec& spec) {
    unsigned char* bytes = reinterpret_cast<unsigned char*>(&fixture);
    for (unsigned i = 0; i != sizeof(Fixture); ++i) {
        bytes[i] = static_cast<unsigned char>(
            (i * 73u + spec.seed * 29u) ^ (i >> 1));
    }

    fixture.pre_guard[0] = 0xa1b2c3d4u;
    fixture.pre_guard[1] = 0x55667788u;
    fixture.pre_guard[2] = 0x99aabbccu;
    fixture.pre_guard[3] = 0xddeeff00u;
    fixture.middle_guard[0] = 0x0badf00du;
    fixture.middle_guard[1] = 0x1234abcdu;
    fixture.middle_guard[2] = 0x0fedcba9u;
    fixture.middle_guard[3] = 0x87654321u;
    fixture.post_guard[0] = 0x31415926u;
    fixture.post_guard[1] = 0x27182818u;
    fixture.post_guard[2] = 0xdeadbeefu;
    fixture.post_guard[3] = 0xcafebabeu;

    // Initialize the arena exactly as the original lazy allocator does: one
    // reserved allocated block at offset zero and one terminal free block at
    // offset eight.  Runtime allocations split the free tail.
    for (unsigned i = 0; i != sizeof(fixture.arena); ++i)
        fixture.arena[i] = 0;
    *reinterpret_cast<uint32_t*>(fixture.arena) = 0x80000001u;
    *reinterpret_cast<uint32_t*>(fixture.arena + 8) = 0x4000bfffu;
    set_pool_arena(fixture.arena);

    for (int i = 0; i != 9; ++i) {
        fixture.elements[i].pool_offset =
            (i < spec.count)
                ? 0
                : static_cast<int32_t>(0x7bad0000u + static_cast<unsigned>(i));
        fixture.elements[i].reference_count =
            0x87650000u + static_cast<unsigned>(i) * 0x01010101u;
    }

    for (unsigned i = 0; i != 8; ++i) {
        if ((spec.allocated_mask & (1u << i)) == 0) continue;
        uint32_t offset = 0;
        original_pool_string_allocate(&offset, allocation_names[i]);
        if (offset == 0) ++fixture_errors;
        if ((spec.zero_mask & (1u << i)) != 0) offset = 0;
        if (static_cast<int>(i) < spec.count) {
            fixture.elements[i].pool_offset = static_cast<int32_t>(offset);
        }
    }

    if (spec.nonnull_begin) {
        fixture.vector.begin = &fixture.elements[0];
        fixture.vector.end = &fixture.elements[spec.count];
        fixture.vector.capacity_end = &fixture.elements[spec.capacity_index];
    } else {
        fixture.vector.begin = 0;
        fixture.vector.end = reinterpret_cast<ResourcePointerRecord*>(
            static_cast<uintptr_t>(0x0badf00du));
        fixture.vector.capacity_end = reinterpret_cast<ResourcePointerRecord*>(
            static_cast<uintptr_t>(0x12345678u));
    }
}

static ResourcePointerRecord* rebase_pointer(
    ResourcePointerRecord* source_pointer,
    const ResourcePointerRecord* source_base,
    ResourcePointerRecord* destination_base) {
    const uintptr_t pointer_value =
        reinterpret_cast<uintptr_t>(source_pointer);
    const uintptr_t base_value =
        reinterpret_cast<uintptr_t>(source_base);
    const uintptr_t end_value = base_value +
        sizeof(ResourcePointerRecord) * 9u;
    if (pointer_value >= base_value && pointer_value <= end_value) {
        return reinterpret_cast<ResourcePointerRecord*>(
            reinterpret_cast<uintptr_t>(destination_base) +
            (pointer_value - base_value));
    }
    return source_pointer;
}

static void copy_fixture(Fixture& destination, const Fixture& source) {
    copy_bytes(&destination, &source, sizeof(Fixture));
    destination.vector.begin = rebase_pointer(
        source.vector.begin, source.elements, destination.elements);
    destination.vector.end = rebase_pointer(
        source.vector.end, source.elements, destination.elements);
    destination.vector.capacity_end = rebase_pointer(
        source.vector.capacity_end, source.elements, destination.elements);
}

static int run_case(const CaseSpec& spec) {
    fixture_errors = 0;
    build_fixture(fixture_a, spec);
    if (fixture_errors != 0) return 100;
    copy_fixture(fixture_b, fixture_a);

    ResourcePointerRecord elements_before[9];
    copy_bytes(elements_before, fixture_a.elements, sizeof(elements_before));
    const ResourcePointerVector vector_before = fixture_a.vector;

    // The target calls the pool-slot-release dependency once for every element
    // in the range, including elements whose stored offset is already zero.
    const unsigned expected_releases =
        spec.nonnull_begin ? static_cast<unsigned>(spec.count) : 0u;

    // Recovered member on fixture A.
    set_pool_arena(fixture_a.arena);
    *delete_import_slot() = &audited_delete;
    riff_recovered::scalar_delete = &audited_delete;
    recovered_release_calls = 0;
    delete_calls = 0;
    callback_errors = 0;
    active_vector = &fixture_a.vector;
    expected_delete_argument = fixture_a.vector.begin;
    before_delete_vector = fixture_a.vector;
    active_elements = fixture_a.elements;
    active_count = spec.count;
    const ScalarDelete iat_before = *delete_import_slot();
    const uint32_t arena_global_before = *shared_word(0xcb38u);
    fixture_a.vector.dispose();

    const unsigned recovered_delete_calls = delete_calls;
    const unsigned recovered_errors = callback_errors;
    const unsigned recovered_releases = recovered_release_calls;
    if (*delete_import_slot() != iat_before ||
        *shared_word(0xcb38u) != arena_global_before) return 17;

    // Original oracle on fixture B.
    set_pool_arena(fixture_b.arena);
    *delete_import_slot() = &audited_delete;
    riff_recovered::scalar_delete = &audited_delete;
    delete_calls = 0;
    callback_errors = 0;
    active_vector = &fixture_b.vector;
    expected_delete_argument = fixture_b.vector.begin;
    before_delete_vector = fixture_b.vector;
    active_elements = fixture_b.elements;
    active_count = spec.count;
    const ScalarDelete original_iat_before = *delete_import_slot();
    const uint32_t original_arena_global_before = *shared_word(0xcb38u);
    original_resource_pointer_vector_storage_dispose(&fixture_b.vector);

    const unsigned original_delete_calls = delete_calls;
    const unsigned original_errors = callback_errors;
    if (*delete_import_slot() != original_iat_before ||
        *shared_word(0xcb38u) != original_arena_global_before) return 18;

    const unsigned expected_delete_calls = spec.nonnull_begin ? 1u : 0u;
    if (recovered_delete_calls != expected_delete_calls) return 1;
    if (original_delete_calls != expected_delete_calls) return 2;
    if (recovered_errors != 0 || original_errors != 0) return 3;
    if (recovered_releases != expected_releases) return 4;

    // The two complete images must agree after the independent calls.  Because
    // only internal element pointers differ before a nonnull call and those are
    // cleared, pointer identity does not make this comparison vacuous for the
    // null-begin case: there the fixed non-pointer sentinels remain in place.
    if (!same_bytes(&fixture_a, &fixture_b, sizeof(Fixture))) return 5;

    if (spec.nonnull_begin) {
        if (fixture_a.vector.begin != 0 ||
            fixture_a.vector.end != 0 ||
            fixture_a.vector.capacity_end != 0) return 6;
    } else {
        if (fixture_a.vector.begin != vector_before.begin ||
            fixture_a.vector.end != vector_before.end ||
            fixture_a.vector.capacity_end != vector_before.capacity_end) {
            return 7;
        }
    }

    for (int i = 0; i != 9; ++i) {
        const uint32_t expected_reference_count =
            0x87650000u + static_cast<unsigned>(i) * 0x01010101u;
        if (fixture_a.elements[i].reference_count != expected_reference_count)
            return 8;

        const bool in_range = spec.nonnull_begin && i < spec.count;
        if (in_range) {
            if (fixture_a.elements[i].pool_offset != 0) return 9;
        } else {
            if (fixture_a.elements[i].pool_offset !=
                elements_before[i].pool_offset) return 10;
            if (fixture_b.elements[i].pool_offset !=
                elements_before[i].pool_offset) return 11;
        }
    }

    // Every released pooled block has its arena allocation bit cleared.  The
    // helper may merge adjacent free spans, so only that invariant is asserted.
    for (int i = 0; i != spec.count; ++i) {
        const int32_t offset = elements_before[i].pool_offset;
        if (offset == 0) continue;
        const uint32_t header =
            *reinterpret_cast<const uint32_t*>(fixture_a.arena + offset);
        if ((header & 0x80000000u) != 0) return 12;
        const uint32_t oracle_header =
            *reinterpret_cast<const uint32_t*>(fixture_b.arena + offset);
        if ((oracle_header & 0x80000000u) != 0) return 13;
    }

    // Second call is idempotent: a cleared begin cannot reach either release or
    // delete.  A null-begin fixture remains null and also stays untouched.
    set_pool_arena(fixture_a.arena);
    recovered_release_calls = 0;
    delete_calls = 0;
    callback_errors = 0;
    active_vector = &fixture_a.vector;
    expected_delete_argument = fixture_a.vector.begin;
    before_delete_vector = fixture_a.vector;
    active_elements = fixture_a.elements;
    active_count = spec.count;
    fixture_a.vector.dispose();
    if (delete_calls != 0 || recovered_release_calls != 0 ||
        callback_errors != 0) return 14;

    set_pool_arena(fixture_b.arena);
    delete_calls = 0;
    callback_errors = 0;
    active_vector = &fixture_b.vector;
    expected_delete_argument = fixture_b.vector.begin;
    before_delete_vector = fixture_b.vector;
    active_elements = fixture_b.elements;
    active_count = spec.count;
    original_resource_pointer_vector_storage_dispose(&fixture_b.vector);
    if (delete_calls != 0 || callback_errors != 0) return 15;

    if (!same_bytes(&fixture_a, &fixture_b, sizeof(Fixture))) return 16;
    return 0;
}

extern "C" int test_main() {
    const CaseSpec cases[] = {
        // null begin: must not read end/capacity, call delete, or zero fields
        { 0x11u, 0, 0, 0, 0x00u, 0x00u },
        { 0x12u, 0, 0, 0, 0xffu, 0x00u },
        // nonnull empty range: delete is still called with begin
        { 0x21u, 1, 0, 0, 0x00u, 0x00u },
        { 0x22u, 1, 0, 8, 0x00u, 0x00u },
        // one and several released elements
        { 0x31u, 1, 1, 1, 0x01u, 0x00u },
        { 0x32u, 1, 3, 8, 0x07u, 0x00u },
        { 0x33u, 1, 5, 5, 0x1fu, 0x00u },
        { 0x34u, 1, 8, 8, 0xffu, 0x00u },
        // capacity is ignored, including a capacity before end
        { 0x41u, 1, 3, 0, 0x07u, 0x00u },
        // zero-offset elements still traverse, but do not touch the arena
        { 0x42u, 1, 5, 8, 0x1fu, 0x1fu },
        { 0x43u, 1, 4, 8, 0x0fu, 0x0au },
        { 0x44u, 1, 2, 2, 0x03u, 0x01u }
    };

    for (unsigned i = 0; i != sizeof(cases) / sizeof(cases[0]); ++i) {
        const int result = run_case(cases[i]);
        if (result != 0) return result;
    }

    const char message[] =
        "resource pointer vector storage dispose differential cases passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
