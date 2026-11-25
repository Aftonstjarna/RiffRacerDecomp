#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using namespace riff;

// Accepted original at VA 0x00448830.  GCC i386 thiscall: ECX=this,
// one caller-cleaned stack argument, RET 4.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif
extern "C" void __attribute__((thiscall))
original_ui_sprite_set_definition(UiSprite* self, uint32_t index);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern "C" void test_write(const char* text, unsigned length);

// Test-owned data.  The trusted fixture registry maps this exact 0x200000-byte
// section to 0x9FE000 for the shader shadow-draw constructor.  That range also
// contains the original UI singleton slot at 0xBFBAA4, which is the only fixed
// data address this target reads.  If an external runner does not map the
// section, the original call is skipped and the limitation is reported.
unsigned char oracle_data[0x200000]
    __attribute__((section(".oracle_data"), aligned(4096)));

static const uint32_t singleton_va = 0xbfbaa4u;
static const uint32_t oracle_data_va = 0x9fe000u;

static void fill_bytes(void* destination, unsigned size, unsigned char seed) {
    unsigned char* bytes = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < size; ++i) bytes[i] = seed;
}

static void copy_bytes(void* destination, const void* source, unsigned size) {
    unsigned char* out = static_cast<unsigned char*>(destination);
    const unsigned char* in = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < size; ++i) out[i] = in[i];
}

static bool equal_bytes(const void* left, const void* right, unsigned size) {
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i < size; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Size-1 byte and byte-lane helpers keep the harness independent of libc.
extern "C" void* memcpy(void* destination, const void* source, size_t size) {
    copy_bytes(destination, source, static_cast<unsigned>(size));
    return destination;
}
extern "C" void* memset(void* destination, int value, size_t size) {
    fill_bytes(destination, static_cast<unsigned>(size),
               static_cast<unsigned char>(value));
    return destination;
}

// ---------------------------------------------------------------------------
// Null-visual differential cases.  The target then only selects a definition
// address and stores it in record+4; it performs no helper calls.
// ---------------------------------------------------------------------------

struct SpriteBuffer {
    uint32_t before[4];
    UiSprite sprite;
    uint32_t after[4];
};

struct RecordBuffer {
    uint32_t before[4];
    SpriteRecord record;
    uint32_t after[4];
};

struct TableBuffer {
    uint32_t before[4];
    DefinitionTable table;
    uint32_t after[4];
};

static uint32_t selected_address(uint32_t base, uint32_t count, uint32_t index) {
    // 32-bit wrap is intentional and matches the original IMUL/ADD sequence.
    if (index < count) return base + index * 0x64u;
    return base;
}

static int null_case(uint32_t count, uint32_t index, uint32_t base_address,
                     unsigned char seed, bool mapped) {
    SpriteBuffer sprite;
    RecordBuffer record;
    TableBuffer table;

    fill_bytes(&sprite, sizeof(sprite), seed);
    fill_bytes(&record, sizeof(record), static_cast<unsigned char>(seed ^ 0x5a));
    fill_bytes(&table, sizeof(table), static_cast<unsigned char>(seed ^ 0xa5));

    // Only +0x184 and +0x174 are read on this path; the rest is poisoned.
    sprite.sprite.first_record = &record.record;
    sprite.sprite.flags_174 = static_cast<uint8_t>(seed * 37u + 11u);

    record.record.visual = 0; // null path: no apply/flag calls
    record.record.definition = reinterpret_cast<Definition*>(0x11111111u);

    table.table.definitions = reinterpret_cast<Definition*>(base_address);
    table.table.count = count;

    SpriteBuffer initial_sprite;
    RecordBuffer initial_record;
    TableBuffer initial_table;
    copy_bytes(&initial_sprite, &sprite, sizeof(sprite));
    copy_bytes(&initial_record, &record, sizeof(record));
    copy_bytes(&initial_table, &table, sizeof(table));

    SpriteBuffer oracle_sprite;
    RecordBuffer oracle_record;
    bool have_oracle = false;

    if (mapped) {
        volatile uint32_t* slot = reinterpret_cast<volatile uint32_t*>(
            static_cast<uintptr_t>(singleton_va));
        *slot = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&table.table));
        if (*slot != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&table.table)))
            return 1;

        original_ui_sprite_set_definition(&sprite.sprite, index);

        if (*slot != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&table.table)))
            return 2;
        copy_bytes(&oracle_sprite, &sprite, sizeof(sprite));
        copy_bytes(&oracle_record, &record, sizeof(record));
        have_oracle = true;
    }

    // Restore the exact initial state for the recovered member.
    copy_bytes(&sprite, &initial_sprite, sizeof(sprite));
    copy_bytes(&record, &initial_record, sizeof(record));
    copy_bytes(&table, &initial_table, sizeof(table));

    definition_table = &table.table;
    sprite.sprite.set_definition(index);

    // The only permitted mutation is record.definition at +4.
    RecordBuffer expected_record;
    copy_bytes(&expected_record, &initial_record, sizeof(expected_record));
    expected_record.record.definition = reinterpret_cast<Definition*>(
        static_cast<uintptr_t>(selected_address(
            static_cast<uint32_t>(reinterpret_cast<uintptr_t>(
                table.table.definitions)),
            count, index)));

    if (!equal_bytes(&sprite, &initial_sprite, sizeof(sprite))) return 3;
    if (!equal_bytes(&record, &expected_record, sizeof(record))) return 4;
    if (!equal_bytes(&table, &initial_table, sizeof(table))) return 5;

    if (have_oracle) {
        if (!equal_bytes(&oracle_sprite, &sprite, sizeof(sprite))) return 7;
        if (!equal_bytes(&oracle_record, &record, sizeof(record))) return 8;
        if (!equal_bytes(&oracle_sprite, &initial_sprite, sizeof(sprite))) return 9;
        if (oracle_record.record.definition != expected_record.record.definition) return 10;
    }

    return 0;
}

// ---------------------------------------------------------------------------
// Candidate non-null checks.  Full differential execution of the apply chain
// needs other fixed globals (0xC007B4 and friends) that this assignment has no
// audited fixture for, so these use controlled dependency members instead.
// ---------------------------------------------------------------------------

struct VisualFixture {
    ReferenceView view;          // +0x00
    uint32_t padding[2];         // +0x04..+0x0B
    ReferenceBase base;          // +0x0C: count owner reached by displacement
    uint32_t tail[4];            // +0x14
    AdjustmentTable adjustment;  // +0x24
};

static int g_apply_calls;
static int g_flag_calls;
static int g_sequence;
static Definition* g_apply_this;
static ReferenceView* g_apply_visual;
static uint32_t g_count_at_apply;
static Definition* g_definition_at_apply;
static ReferenceView* g_flag_visual;
static unsigned g_flag_argument;
static UiSprite* g_active_sprite;
static SpriteRecord* g_active_record;
static ReferenceView* g_mutate_visual;
static int g_mutate_flags; // -1 means no mutation

namespace riff {

void RIFF_THISCALL Definition::apply_to(ReferenceView* visual) {
    ++g_apply_calls;
    g_sequence = 1;
    g_apply_this = this;
    g_apply_visual = visual;
    g_count_at_apply = visual->base()->references;
    g_definition_at_apply = g_active_record ? g_active_record->definition : 0;
    if (g_mutate_flags >= 0 && g_active_sprite)
        g_active_sprite->flags_174 = static_cast<uint8_t>(g_mutate_flags);
    if (g_mutate_visual && g_active_record)
        g_active_record->visual = g_mutate_visual;
    // The original helper receives the reference by value and releases it at
    // return.  Model that consumption without exercising destruction.
    --visual->base()->references;
}

void RIFF_THISCALL ReferenceView::set_resource_flag(unsigned flag) {
    ++g_flag_calls;
    if (g_sequence == 1) g_sequence = 2;
    else g_sequence = 3;
    g_flag_visual = this;
    g_flag_argument = flag;
}

} // namespace riff

static void reset_spies(UiSprite* sprite, SpriteRecord* record) {
    g_apply_calls = 0;
    g_flag_calls = 0;
    g_sequence = 0;
    g_apply_this = 0;
    g_apply_visual = 0;
    g_count_at_apply = 0xdeadbeefu;
    g_definition_at_apply = 0;
    g_flag_visual = 0;
    g_flag_argument = 0xdeadbeefu;
    g_active_sprite = sprite;
    g_active_record = record;
    g_mutate_visual = 0;
    g_mutate_flags = -1;
}

static void init_visual(VisualFixture& fixture, unsigned char seed,
                        uint32_t references) {
    fill_bytes(&fixture, sizeof(fixture), seed);
    fixture.view.adjustments = &fixture.adjustment;
    fixture.adjustment.unknown = 0xa5a5a5a5u;
    fixture.adjustment.base_displacement = static_cast<int32_t>(
        reinterpret_cast<char*>(&fixture.base) -
        reinterpret_cast<char*>(&fixture.view));
    fixture.base.methods = 0; // opaque; only the count at +4 is used here
    fixture.base.references = references;
}

static int non_null_case(uint32_t index, uint32_t count, uint8_t flags,
                         uint32_t initial_references, int mutate_flags,
                         bool replace_visual, unsigned char seed) {
    SpriteBuffer sprite;
    RecordBuffer record;
    TableBuffer table;
    Definition definitions[4];
    VisualFixture first_visual;
    VisualFixture second_visual;

    fill_bytes(&sprite, sizeof(sprite), seed);
    fill_bytes(&record, sizeof(record), static_cast<unsigned char>(seed ^ 0x6b));
    fill_bytes(&table, sizeof(table), static_cast<unsigned char>(seed ^ 0xc7));
    fill_bytes(definitions, sizeof(definitions), static_cast<unsigned char>(seed ^ 0x19));
    init_visual(first_visual, static_cast<unsigned char>(seed ^ 0x41), initial_references);
    init_visual(second_visual, static_cast<unsigned char>(seed ^ 0x82), 7);

    table.table.definitions = &definitions[0];
    table.table.count = count;

    sprite.sprite.first_record = &record.record;
    sprite.sprite.flags_174 = flags;
    record.record.visual = &first_visual.view;
    record.record.definition = reinterpret_cast<Definition*>(0x22222222u);

    VisualFixture initial_first_visual;
    VisualFixture initial_second_visual;
    copy_bytes(&initial_first_visual, &first_visual, sizeof(first_visual));
    copy_bytes(&initial_second_visual, &second_visual, sizeof(second_visual));

    SpriteBuffer initial_sprite;
    RecordBuffer initial_record;
    TableBuffer initial_table;
    Definition initial_definitions[4];
    copy_bytes(&initial_sprite, &sprite, sizeof(sprite));
    copy_bytes(&initial_record, &record, sizeof(record));
    copy_bytes(&initial_table, &table, sizeof(table));
    copy_bytes(initial_definitions, definitions, sizeof(definitions));

    Definition* expected_definition = reinterpret_cast<Definition*>(
        static_cast<uintptr_t>(selected_address(
            static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&definitions[0])),
            count, index)));

    definition_table = &table.table;
    reset_spies(&sprite.sprite, &record.record);
    g_mutate_flags = mutate_flags;
    g_mutate_visual = replace_visual ? &second_visual.view : 0;

    sprite.sprite.set_definition(index);

    ReferenceView* expected_flag_visual =
        replace_visual ? &second_visual.view : &first_visual.view;
    uint8_t expected_flags = mutate_flags >= 0
        ? static_cast<uint8_t>(mutate_flags) : flags;

    if (g_apply_calls != 1 || g_flag_calls != 1 || g_sequence != 2) return 1;
    if (g_apply_this != expected_definition) return 2;
    if (g_apply_visual != &first_visual.view) return 3;
    if (g_count_at_apply != initial_references + 1u) return 4;
    if (first_visual.base.references != initial_references) return 5;
    if (g_definition_at_apply != expected_definition) return 6;
    if (g_flag_visual != expected_flag_visual) return 7;
    if (g_flag_argument != static_cast<unsigned>(expected_flags & 1u)) return 8;
    if (sprite.sprite.flags_174 != expected_flags) return 9;
    if (record.record.visual != expected_flag_visual) return 10;
    if (record.record.definition != expected_definition) return 11;
    if (second_visual.base.references != 7) return 12;

    // The only permitted writes are sprite.flags_174 (only when mutated),
    // record.visual (only when replaced) and record.definition.
    SpriteBuffer expected_sprite;
    RecordBuffer expected_record;
    copy_bytes(&expected_sprite, &initial_sprite, sizeof(expected_sprite));
    copy_bytes(&expected_record, &initial_record, sizeof(expected_record));
    expected_sprite.sprite.flags_174 = expected_flags;
    expected_record.record.visual = expected_flag_visual;
    expected_record.record.definition = expected_definition;

    if (!equal_bytes(&sprite, &expected_sprite, sizeof(sprite))) return 13;
    if (!equal_bytes(&record, &expected_record, sizeof(record))) return 14;
    if (!equal_bytes(&table, &initial_table, sizeof(table))) return 15;
    if (!equal_bytes(definitions, initial_definitions, sizeof(definitions))) return 16;

    VisualFixture expected_first_visual;
    VisualFixture expected_second_visual;
    copy_bytes(&expected_first_visual, &initial_first_visual,
               sizeof(expected_first_visual));
    copy_bytes(&expected_second_visual, &initial_second_visual,
               sizeof(expected_second_visual));
    expected_first_visual.base.references = initial_references;
    if (!equal_bytes(&first_visual, &expected_first_visual, sizeof(first_visual)))
        return 17;
    if (!equal_bytes(&second_visual, &expected_second_visual,
                     sizeof(second_visual))) return 18;

    return 0;
}

extern "C" int test_main() {
    bool mapped =
        reinterpret_cast<uintptr_t>(oracle_data) ==
            static_cast<uintptr_t>(oracle_data_va) &&
        singleton_va >= oracle_data_va &&
        singleton_va < oracle_data_va + 0x200000u;

    // Null-visual differential sweep.
    const uint32_t counts[] = {0u, 1u, 2u, 3u, 4u, 5u, 0xffffffffu};
    const uint32_t indices[] = {0u, 1u, 2u, 3u, 4u, 5u,
                                0x7fffffffu, 0x80000000u,
                                0xfffffffeu, 0xffffffffu};
    Definition definitions[8];
    Definition initial_definitions[8];
    fill_bytes(definitions, sizeof(definitions), 0x77);
    copy_bytes(initial_definitions, definitions, sizeof(definitions));
    uint32_t base = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(&definitions[0]));

    unsigned char seed = 1;
    for (unsigned c = 0; c < sizeof(counts) / sizeof(counts[0]); ++c) {
        for (unsigned i = 0; i < sizeof(indices) / sizeof(indices[0]); ++i) {
            int result = null_case(counts[c], indices[i], base, seed++, mapped);
            if (result != 0) return 100 + result;
            if (!equal_bytes(definitions, initial_definitions, sizeof(definitions)))
                return 160;
        }
    }

    // Explicit wrapped-address selection, still without dereferencing it.
    if (mapped) {
        int result = null_case(0xffffffffu, 0xfffffffeu, 0xfffff000u,
                               0x44, true);
        if (result != 0) return 200 + result;
    }

    // Candidate non-null dependency order, refcount retention, reload and
    // option-bit forwarding.
    const uint32_t non_null_counts[] = {1u, 4u, 0xffffffffu};
    const uint32_t non_null_indices[] = {0u, 1u, 3u, 4u, 0xffffffffu};
    const uint8_t flag_values[] = {0u, 1u, 2u, 3u, 0x80u, 0xffu};
    const uint32_t reference_values[] = {1u, 5u, 0xffffffffu};

    seed = 0x31;
    for (unsigned c = 0; c < sizeof(non_null_counts) / sizeof(non_null_counts[0]); ++c) {
        for (unsigned i = 0; i < sizeof(non_null_indices) / sizeof(non_null_indices[0]); ++i) {
            for (unsigned f = 0; f < sizeof(flag_values) / sizeof(flag_values[0]); ++f) {
                for (unsigned r = 0; r < sizeof(reference_values) / sizeof(reference_values[0]); ++r) {
                    int result = non_null_case(non_null_indices[i], non_null_counts[c],
                                               flag_values[f], reference_values[r],
                                               -1, false, seed++);
                    if (result != 0) return 300 + result;
                }
            }
        }
    }

    // Helper-side mutations demonstrate the post-call reload and option-byte
    // read ordering that the original instructions establish.
    const int mutations[] = {-1, 0x00, 0x01, 0xff};
    for (unsigned m = 0; m < sizeof(mutations) / sizeof(mutations[0]); ++m) {
        for (unsigned replace = 0; replace < 2; ++replace) {
            int result = non_null_case(1u, 4u, 0x5a, 3u, mutations[m],
                                       replace != 0, seed++);
            if (result != 0) return 400 + result;
        }
    }

    if (mapped) {
        const char message[] =
            "PASS: null-visual differential sweep plus candidate dependency checks\n";
        test_write(message, sizeof(message) - 1);
    } else {
        const char message[] =
            "LIMIT: candidate checks passed; original null-path comparison needs "
            ".oracle_data at 0x9FE000 (0x200000 bytes) for singleton 0xBFBAA4; "
            "non-null original apply chain also needs unmapped globals 0xC007B4 "
            "and 0xBFCC0C\n";
        test_write(message, sizeof(message) - 1);
    }
    return 0;
}
