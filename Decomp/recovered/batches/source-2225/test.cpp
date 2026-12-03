#include "impl.hpp"

using riff::ThreePointerRecord;
using riff::ArrayDeleteImport;
using riff::ScalarDeleteImport;

// ---------------------------------------------------------------------------
// Freestanding support: no 32-bit C/C++ runtime is available.
// ---------------------------------------------------------------------------
extern "C" void* memcpy(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return destination;
}

extern "C" void test_write(const char*, unsigned);

// Accepted original assembly oracle, linked at original VA 0x55ed40.
extern "C" ThreePointerRecord* RIFF_THISCALL
original_three_pointer_record_dispose_55ed40(ThreePointerRecord*, uint32_t);

// ---------------------------------------------------------------------------
// Fixed-address test-owned import fixture.  The original target reads:
//   0x92d4a0  MSVCR120 ??_V@YAXPAX@Z  (cdecl operator delete[])
//   0x92d4b0  MSVCR120 ??3@YAXPAX@Z  (cdecl operator delete)
// Only those two slots are bound.  The declared section is exactly 4096 bytes.
// ---------------------------------------------------------------------------
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4)));

static uint32_t address_of(const void* p) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static int same_bytes(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i)
        if (x[i] != y[i]) return 0;
    return 1;
}

template <typename T>
static void bind_slot(uint32_t offset, T function) {
    const uint32_t raw = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(function));
    unsigned char* p = shared_iat + offset;
    p[0] = static_cast<unsigned char>(raw);
    p[1] = static_cast<unsigned char>(raw >> 8);
    p[2] = static_cast<unsigned char>(raw >> 16);
    p[3] = static_cast<unsigned char>(raw >> 24);
}

// ---------------------------------------------------------------------------
// Fixture and event log.
// ---------------------------------------------------------------------------
static uint32_t pool[16];

struct Fixture {
    uint32_t guard_before[4];
    ThreePointerRecord record;
    uint32_t guard_after[4];
};

enum { EVENT_MAX = 16 };

struct Event {
    uint32_t kind;       // 1 array A, 2 array B, 3 scalar A, 4 scalar B
    uint32_t pointer;    // argument received by the delete callback
    uint32_t at_00;      // record fields observed before callback mutation
    uint32_t at_0c;
    uint32_t at_18;
};

struct Log {
    uint32_t count;
    Event events[EVENT_MAX];
};

static Fixture fixture;
static Log event_log;
static uint32_t mutation_mode;
static uint32_t mutation_applied;
static uint32_t alt_00, alt_0c, alt_18;

static void RIFF_CDECL array_delete_a(void* p);
static void RIFF_CDECL array_delete_b(void* p);
static void RIFF_CDECL scalar_delete_a(void* p);
static void RIFF_CDECL scalar_delete_b(void* p);

static void record_event(uint32_t kind, void* p) {
    Event* event = 0;
    if (event_log.count < EVENT_MAX)
        event = &event_log.events[event_log.count];
    ++event_log.count;
    if (!event) return;
    event->kind = kind;
    event->pointer = address_of(p);
    event->at_00 = address_of(fixture.record.owned_00);
    event->at_0c = address_of(fixture.record.owned_0c);
    event->at_18 = address_of(fixture.record.owned_18);
}

static void apply_array_mutation(uint32_t index) {
    if (mutation_mode == 1 && index == 0) {
        fixture.record.owned_18 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_18));
        fixture.record.owned_0c =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_0c));
        fixture.record.owned_00 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_00));
        ++mutation_applied;
    } else if (mutation_mode == 2 && index == 0) {
        // The original cached delete[] before its first call, so changing the
        // slot here must not redirect the remaining two block releases.
        riff::three_pointer_array_delete = &array_delete_b;
        bind_slot(0x4a0u, &array_delete_b);
        ++mutation_applied;
    } else if (mutation_mode == 3 && index == 0) {
        // The scalar delete slot is read only at the final call.
        riff::three_pointer_scalar_delete = &scalar_delete_b;
        bind_slot(0x4b0u, &scalar_delete_b);
        ++mutation_applied;
    } else if (mutation_mode == 5 && index == 1) {
        fixture.record.owned_18 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_18));
        fixture.record.owned_00 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_00));
        ++mutation_applied;
    } else if (mutation_mode == 6 && index == 0) {
        fixture.record.owned_0c =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_0c));
        riff::three_pointer_array_delete = &array_delete_b;
        bind_slot(0x4a0u, &array_delete_b);
        ++mutation_applied;
    }
}

static void RIFF_CDECL array_delete_a(void* p) {
    const uint32_t index = event_log.count;
    record_event(1, p);
    apply_array_mutation(index);
}

static void RIFF_CDECL array_delete_b(void* p) {
    const uint32_t index = event_log.count;
    record_event(2, p);
    apply_array_mutation(index);
}

static void apply_scalar_mutation() {
    if (mutation_mode == 4) {
        fixture.record.owned_00 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_00));
        fixture.record.owned_0c =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_0c));
        fixture.record.owned_18 =
            reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(alt_18));
        ++mutation_applied;
    }
}

static void RIFF_CDECL scalar_delete_a(void* p) {
    record_event(3, p);
    apply_scalar_mutation();
}

static void RIFF_CDECL scalar_delete_b(void* p) {
    record_event(4, p);
    apply_scalar_mutation();
}

// ---------------------------------------------------------------------------
// Scenarios.
// ---------------------------------------------------------------------------
struct Spec {
    uint32_t owned_18;
    uint32_t owned_0c;
    uint32_t owned_00;
    uint32_t argument;
    uint32_t mode;
    uint32_t initial_array_b;   // start with array-delete callback B
    uint32_t initial_scalar_b;  // start with scalar-delete callback B
    uint32_t alias_self_00;     // replace owned_00 by this record's address
};

static void fill_pattern(unsigned seed) {
    unsigned char* bytes = reinterpret_cast<unsigned char*>(&fixture);
    for (unsigned i = 0; i < sizeof(fixture); ++i)
        bytes[i] = static_cast<unsigned char>((i * 73u + seed * 29u) ^ (i >> 1));
}

static void initialize_fixture(const Spec& spec, unsigned seed) {
    fill_pattern(seed);

    fixture.guard_before[0] = 0xa1b2c3d4u;
    fixture.guard_before[1] = 0x55667788u;
    fixture.guard_before[2] = 0x99aabbccu;
    fixture.guard_before[3] = 0xddeeff00u;
    fixture.guard_after[0] = 0x0badf00du;
    fixture.guard_after[1] = 0x1234abcdu;
    fixture.guard_after[2] = 0x0fedcba9u;
    fixture.guard_after[3] = 0x87654321u;

    fixture.record.owned_18 =
        reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(spec.owned_18));
    fixture.record.owned_0c =
        reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(spec.owned_0c));
    fixture.record.owned_00 =
        spec.alias_self_00
            ? reinterpret_cast<uint8_t*>(&fixture.record)
            : reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(spec.owned_00));

    // The two gap regions and the trailing word intentionally keep the pattern
    // bytes; the original must never touch them.
    for (unsigned i = 0; i < sizeof(event_log); ++i)
        reinterpret_cast<unsigned char*>(&event_log)[i] = 0xE7u;
    event_log.count = 0;

    mutation_mode = spec.mode;
    mutation_applied = 0;
    alt_00 = address_of(&pool[6]);
    alt_0c = address_of(&pool[5]);
    alt_18 = address_of(&pool[4]);
}

static void configure_callbacks(const Spec& spec) {
    riff::three_pointer_array_delete =
        spec.initial_array_b ? &array_delete_b : &array_delete_a;
    riff::three_pointer_scalar_delete =
        spec.initial_scalar_b ? &scalar_delete_b : &scalar_delete_a;
    bind_slot(0x4a0u, riff::three_pointer_array_delete);
    bind_slot(0x4b0u, riff::three_pointer_scalar_delete);
}

static Fixture expected_fixture;
static Log expected_log;
static uint32_t expected_applied;
static uint32_t expected_return;
static unsigned char expected_iat[8];

static int compare_logs(const Log& a, const Log& b) {
    if (a.count != b.count) return 1;
    const uint32_t n = a.count < static_cast<uint32_t>(EVENT_MAX)
                            ? a.count : static_cast<uint32_t>(EVENT_MAX);
    for (uint32_t i = 0; i < n; ++i) {
        if (a.events[i].kind != b.events[i].kind) return 2;
        if (a.events[i].pointer != b.events[i].pointer) return 3;
        if (a.events[i].at_00 != b.events[i].at_00) return 4;
        if (a.events[i].at_0c != b.events[i].at_0c) return 5;
        if (a.events[i].at_18 != b.events[i].at_18) return 6;
    }
    return 0;
}

static int run_case(const Spec& spec, unsigned number) {
    initialize_fixture(spec, number + 3);
    configure_callbacks(spec);
    expected_return = address_of(original_three_pointer_record_dispose_55ed40(
        &fixture.record, spec.argument));
    copy_bytes(&expected_fixture, &fixture, sizeof(fixture));
    expected_log = event_log;
    expected_applied = mutation_applied;
    copy_bytes(expected_iat, shared_iat + 0x4a0u, 8);

    initialize_fixture(spec, number + 3);
    configure_callbacks(spec);
    ThreePointerRecord* recovered_return = fixture.record.dispose(spec.argument);

    if (address_of(recovered_return) != expected_return) return 1;
    if (expected_return != address_of(&fixture.record)) return 2;
    if (!same_bytes(&expected_fixture, &fixture, sizeof(fixture))) return 3;
    if (compare_logs(expected_log, event_log) != 0) return 4;
    if (expected_applied != mutation_applied) return 5;
    if (!same_bytes(expected_iat, shared_iat + 0x4a0u, 8)) return 6;

    // Independent checks on the original's observable sequence and fields.
    if (expected_log.count != 4) return 7;
    if (expected_log.events[0].kind == 3 || expected_log.events[0].kind == 4)
        return 8;
    if (expected_log.events[3].kind != 3 && expected_log.events[3].kind != 4)
        return 9;
    if (expected_log.events[3].pointer != address_of(&fixture.record))
        return 10;

    // The three block releases occur +0x18, +0x0c, +0x00 in that order, using
    // the values present when each individual call is made.
    if (expected_log.events[0].at_18 != spec.owned_18) return 11;
    if (expected_log.events[1].at_0c != spec.owned_0c &&
        spec.mode != 1 && spec.mode != 6)
        return 12;
    if (expected_log.events[2].at_00 != spec.owned_00 &&
        spec.mode != 1 && spec.mode != 5 && !spec.alias_self_00)
        return 13;

    // Ownership pointers are cleared after their callbacks, and the scalar
    // callback always observes all three fields zero (unless an earlier array
    // callback writes a not-yet-cleared field, which is scenario-specific).
    if (spec.mode != 4 && spec.mode != 5 &&
        expected_fixture.record.owned_18 != 0) return 14;
    if (spec.mode != 4 && expected_fixture.record.owned_0c != 0) return 15;
    if (spec.mode != 4 && expected_fixture.record.owned_00 != 0) return 16;

    if (spec.mode == 1) {
        if (expected_log.events[1].pointer != alt_0c) return 17;
        if (expected_log.events[2].pointer != alt_00) return 18;
    }
    const uint32_t cached_array_kind = spec.initial_array_b ? 2u : 1u;
    if (spec.mode == 2) {
        if (expected_log.events[1].kind != cached_array_kind ||
            expected_log.events[2].kind != cached_array_kind)
            return 19;
        if (expected_log.events[0].kind != cached_array_kind) return 20;
    }
    if (spec.mode == 3) {
        if (expected_log.events[3].kind != 4) return 21;
    }
    if (spec.mode == 4) {
        if (expected_log.events[3].at_00 != 0 ||
            expected_log.events[3].at_0c != 0 ||
            expected_log.events[3].at_18 != 0) return 22;
        if (address_of(expected_fixture.record.owned_00) != alt_00 ||
            address_of(expected_fixture.record.owned_0c) != alt_0c ||
            address_of(expected_fixture.record.owned_18) != alt_18) return 23;
    }
    if (spec.mode == 5) {
        if (expected_log.events[2].pointer != alt_00) return 24;
        if (address_of(expected_fixture.record.owned_18) != alt_18) return 25;
    }
    if (spec.mode == 6) {
        if (expected_log.events[1].pointer != alt_0c) return 26;
        if (expected_log.events[1].kind != cached_array_kind) return 27;
        if (expected_log.events[2].kind != cached_array_kind) return 28;
    }
    if (spec.initial_array_b || spec.initial_scalar_b) {
        if (spec.initial_array_b && expected_log.events[0].kind != 2) return 29;
        if (spec.initial_scalar_b && expected_log.events[3].kind != 4) return 30;
    }

    return 0;
}

extern "C" int test_main() {
    // The original reads absolute PE IAT addresses; refuse to run without the
    // exact fixed section rather than silently testing a different path.
    if (address_of(shared_iat) != 0x92d000u) {
        test_write("three-pointer-record-dispose: fixed .shared_iat missing\n", 56);
        return 1000;
    }

    for (unsigned i = 0; i < 16; ++i)
        pool[i] = 0x1000u + i * 0x20u;

    const uint32_t p0 = address_of(&pool[0]);
    const uint32_t p1 = address_of(&pool[1]);
    const uint32_t p2 = address_of(&pool[2]);
    const uint32_t p3 = address_of(&pool[3]);

    Spec specs[] = {
        // ordinary distinct blocks, ignored argument zero
        {p0, p1, p2, 0u, 0u, 0u, 0u, 0u},
        // all null: imports are still called three times
        {0u, 0u, 0u, 0xffffffffu, 0u, 0u, 0u, 0u},
        // mixed null, arbitrary ignored argument
        {p1, 0u, p3, 0x12345678u, 0u, 0u, 0u, 0u},
        // duplicate block pointer: three calls, no deduplication
        {p2, p2, p2, 0u, 0u, 0u, 0u, 0u},
        // owned_00 aliases the record itself; callbacks do not dereference
        {p0, p1, 0u, 0u, 0u, 0u, 0u, 1u},
        // arbitrary non-mapped pointer values must pass through untouched
        {1u, 0xffffffffu, 0xdeadbeefu, 0x80000000u, 0u, 0u, 0u, 0u},
        // first callback rewrites all three fields; only its own is cleared
        {p0, p1, p2, 0u, 1u, 0u, 0u, 0u},
        // array-delete slot changes during first call; cached pointer persists
        {p0, p1, p2, 0u, 2u, 0u, 0u, 0u},
        // scalar-delete slot changes during first call; final call sees it
        {p0, p1, p2, 0u, 3u, 0u, 0u, 0u},
        // scalar callback mutates already-cleared fields; target returns them
        {p0, p1, p2, 0u, 4u, 0u, 0u, 0u},
        // second callback changes +0x00 and +0x18; third call sees +0x00
        {p0, p1, p2, 0u, 5u, 0u, 0u, 0u},
        // first callback changes +0x0c and the array slot; other calls use A
        {p0, p1, p2, 0u, 6u, 0u, 0u, 0u},
        // start with the B callbacks; identity must be preserved
        {p0, p1, p2, 0u, 0u, 1u, 1u, 0u},
    };

    const unsigned count = sizeof(specs) / sizeof(specs[0]);
    for (unsigned i = 0; i < count; ++i) {
        const int result = run_case(specs[i], i);
        if (result) return static_cast<int>(i) * 64 + result;
    }

    // Randomized combinations of owned values, nulls, aliases, ignored
    // arguments, callback identities and mutation timings.
    const uint32_t values[] = {0u, p0, p1, p2, p3, 1u, 0xffffffffu,
                               0xdeadbeefu};
    const unsigned value_count = sizeof(values) / sizeof(values[0]);
    uint32_t state = 0x13579bdfu;
    for (unsigned i = 0; i < 400; ++i) {
        state = state * 1664525u + 1013904223u;
        Spec spec;
        spec.owned_18 = values[state % value_count];
        state = state * 1664525u + 1013904223u;
        spec.owned_0c = values[state % value_count];
        state = state * 1664525u + 1013904223u;
        spec.owned_00 = values[state % value_count];
        state = state * 1664525u + 1013904223u;
        spec.argument = state;
        spec.mode = i % 7u;
        spec.initial_array_b = (state >> 12) & 1u;
        spec.initial_scalar_b = (state >> 13) & 1u;
        spec.alias_self_00 = (spec.mode == 0 || spec.mode == 2 ||
                              spec.mode == 3 || spec.mode == 4)
                                 ? ((state >> 14) & 1u) : 0u;
        const int result = run_case(spec, 100u + i);
        if (result) return 800 + static_cast<int>(i) * 64 + result;
    }

    const char message[] =
        "three-pointer-record-dispose: 13 fixed and 400 random differential cases passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
