#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using namespace riff;

extern "C" void test_write(const char* text, unsigned length);

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif
// Accepted reference helpers linked at their original virtual addresses.  The
// weak declarations let a local candidate-only build omit them; the trusted
// stage supplies strong definitions at 0x41F7E0 and 0x41F880.
extern "C" void __attribute__((thiscall, weak))
original_ui_sprite_set_handle_134(UiItem*, const MaterialHandle*);
extern "C" void __attribute__((thiscall, weak))
original_ui_sprite_set_handle_138(UiItem*, const MaterialHandle*);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// Audited fixture used by the accepted shader-sea-ctor reference.  It covers
// the original empty-string literal at 0x9998BC (offset 0x6C8BC from 0x92D000)
// which the empty-name setter path scans.  Exact declared size is 0xE0000.
unsigned char oracle_rdata[0xe0000]
    __attribute__((section(".oracle_rdata"), used, aligned(4)));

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

static void write_hex(uint32_t value) {
    char text[11];
    text[0] = '0';
    text[1] = 'x';
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned digit = (value >> (28 - i * 4)) & 0xfu;
        text[2 + i] = static_cast<char>(digit < 10 ? '0' + digit
                                                   : 'A' + digit - 10);
    }
    text[10] = '\n';
    test_write(text, 11);
}

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) d[i] = value;
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool equal_bytes(const void* left, const void* right, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Controlled resource-manager dependency.  These are test doubles for the
// out-of-scope token manager, not recovered game code.
// ---------------------------------------------------------------------------

enum { MAX_HANDLES = 8, MAX_EVENTS = 256 };

enum EventKind {
    EVENT_RETAIN = 1,
    EVENT_RELEASE = 2,
    EVENT_REMOVE = 3,
    EVENT_NAME = 4
};

struct Event {
    uint32_t kind;
    int32_t handle;
};

struct ResourceRecord {
    int32_t references;
    uint8_t name_empty;
    uint8_t alive;
    uint8_t padding[2];
};

static ResourceRecord g_resources[MAX_HANDLES];
static Event g_events[MAX_EVENTS];
static unsigned g_event_count;
static int g_dependency_error;

static MaterialOwner* g_mutation_target;
static int g_mutation_event;
static bool g_mutated_owner;

static void record_event(uint32_t kind, int32_t handle) {
    if (g_event_count < MAX_EVENTS) {
        g_events[g_event_count].kind = kind;
        g_events[g_event_count].handle = handle;
    }
    ++g_event_count;
    if (g_mutation_target != 0 &&
        g_event_count == static_cast<unsigned>(g_mutation_event)) {
        material_owner = g_mutation_target;
        g_mutated_owner = true;
    }
}

namespace riff {

bool resource_handle_name_is_empty(int32_t handle) {
    if (handle < 0 || handle >= MAX_HANDLES || !g_resources[handle].alive) {
        g_dependency_error = 1;
        return true;
    }
    record_event(EVENT_NAME, handle);
    return g_resources[handle].name_empty != 0;
}

void resource_handle_retain(int32_t handle) {
    if (handle < 0 || handle >= MAX_HANDLES || !g_resources[handle].alive) {
        g_dependency_error = 1;
        return;
    }
    ++g_resources[handle].references;
    record_event(EVENT_RETAIN, handle);
}

void resource_handle_release(int32_t handle) {
    if (handle < 0 || handle >= MAX_HANDLES || !g_resources[handle].alive ||
        g_resources[handle].references <= 0) {
        g_dependency_error = 1;
        return;
    }
    --g_resources[handle].references;
    record_event(EVENT_RELEASE, handle);
    if (g_resources[handle].references == 0) {
        g_resources[handle].alive = 0;
        record_event(EVENT_REMOVE, handle);
    }
}

} // namespace riff

static void reset_resources() {
    for (unsigned i = 0; i < MAX_HANDLES; ++i) {
        g_resources[i].references = 0;
        g_resources[i].name_empty = 1;
        g_resources[i].alive = 0;
        g_resources[i].padding[0] = 0;
        g_resources[i].padding[1] = 0;
    }
    g_event_count = 0;
    g_dependency_error = 0;
    g_mutation_target = 0;
    g_mutation_event = -1;
    g_mutated_owner = false;
}

static void configure_resources(unsigned seed) {
    reset_resources();
    for (int32_t i = 0; i < MAX_HANDLES; ++i) {
        g_resources[i].alive = 1;
        // Keep every token alive across a full three-slot call.  Removal is
        // exercised separately with tokens that are not reused as later
        // sources, avoiding undefined resource-manager lookups on stale ids.
        g_resources[i].references =
            static_cast<int32_t>(6u + ((seed + static_cast<unsigned>(i)) % 3u));
        g_resources[i].name_empty =
            static_cast<uint8_t>(((seed * 5u + static_cast<unsigned>(i) * 3u)
                                  & 1u) != 0u);
    }
}

// ---------------------------------------------------------------------------
// Independent model of the target's observable dependency traffic.
// ---------------------------------------------------------------------------

struct Model {
    ResourceRecord resources[MAX_HANDLES];
    Event events[MAX_EVENTS];
    unsigned event_count;

    void load() {
        for (unsigned i = 0; i < MAX_HANDLES; ++i) resources[i] = g_resources[i];
        event_count = 0;
    }

    void record(uint32_t kind, int32_t handle) {
        if (event_count < MAX_EVENTS) {
            events[event_count].kind = kind;
            events[event_count].handle = handle;
        }
        ++event_count;
    }

    void retain(int32_t handle) {
        ++resources[handle].references;
        record(EVENT_RETAIN, handle);
    }

    void release(int32_t handle) {
        --resources[handle].references;
        record(EVENT_RELEASE, handle);
        if (resources[handle].references == 0) {
            resources[handle].alive = 0;
            record(EVENT_REMOVE, handle);
        }
    }

    void set_slot(int32_t* destination, int32_t incoming) {
        bool empty;
        if (incoming < 0) {
            empty = true;
        } else {
            record(EVENT_NAME, incoming);
            empty = resources[incoming].name_empty != 0;
        }

        if (!empty) {
            if (*destination == incoming) return;
            if (*destination >= 0) release(*destination);
            *destination = incoming;
            retain(incoming);
        } else if (*destination >= 0) {
            release(*destination);
            *destination = -1;
        }
    }

    void set_material(int slot, UiItem& item, int32_t incoming) {
        switch (slot) {
        case 0: set_slot(&item.material_134, incoming); break;
        case 1: set_slot(&item.material_138, incoming); break;
        default: set_slot(&item.material_13c, incoming); break;
        }
    }
};

static int compare_model(const Model& model) {
    if (model.event_count != g_event_count) return 1;
    for (unsigned i = 0; i < g_event_count && i < MAX_EVENTS; ++i) {
        if (model.events[i].kind != g_events[i].kind ||
            model.events[i].handle != g_events[i].handle)
            return 2;
    }
    for (unsigned i = 0; i < MAX_HANDLES; ++i) {
        if (model.resources[i].references != g_resources[i].references ||
            model.resources[i].alive != g_resources[i].alive ||
            model.resources[i].name_empty != g_resources[i].name_empty)
            return 3;
    }
    return 0;
}

static uint8_t expected_flags(uint8_t old_flags, uint8_t enabled) {
    const uint8_t bit = static_cast<uint8_t>(enabled & 1u);
    return static_cast<uint8_t>((old_flags & 0xF9u) |
                                static_cast<uint8_t>(bit << 1) |
                                static_cast<uint8_t>(bit << 2));
}

// ---------------------------------------------------------------------------
// Per-slot candidate checks, including the negative-destination regression.
// ---------------------------------------------------------------------------

static void call_slot(UiItem& item, int slot, const MaterialHandle* source) {
    switch (slot) {
    case 0: item.set_material_134(source); break;
    case 1: item.set_material_138(source); break;
    default: item.set_material_13c(source); break;
    }
}

static int32_t slot_value(const UiItem& item, int slot) {
    if (slot == 0) return item.material_134;
    if (slot == 1) return item.material_138;
    return item.material_13c;
}

static int test_slot_negative_constants() {
    static const int32_t destinations[] = {
        -1, -2, -3, -4, -2147483647 - 1, -2147483647
    };
    static const int32_t sources[] = {
        -1, -2, -3, -2147483647 - 1
    };

    for (int slot = 0; slot < 3; ++slot) {
        for (unsigned d = 0; d < sizeof(destinations) / sizeof(destinations[0]); ++d) {
            for (unsigned s = 0; s < sizeof(sources) / sizeof(sources[0]); ++s) {
                configure_resources(static_cast<unsigned>(slot * 7 + d * 3 + s));
                UiItem before;
                UiItem after;
                fill_bytes(&before, sizeof(before), 0xA7);
                before.material_134 = static_cast<int32_t>(0x11111111u);
                before.material_138 = static_cast<int32_t>(0x22222222u);
                before.material_13c = static_cast<int32_t>(0x33333333u);
                before.flags_174 = 0x5A;
                if (slot == 0) before.material_134 = destinations[d];
                if (slot == 1) before.material_138 = destinations[d];
                if (slot == 2) before.material_13c = destinations[d];
                copy_bytes(&after, &before, sizeof(after));

                MaterialHandle source;
                source.id = sources[s];
                call_slot(after, slot, &source);

                // A negative destination must remain untouched.  In particular
                // -2 must not be rewritten to -1 on the empty-name path.
                if (!equal_bytes(&before, &after, sizeof(after))) return 101;
                if (slot_value(after, slot) != destinations[d]) return 102;
                if (g_dependency_error != 0) return 103;
                if (g_event_count != 0) return 104;
            }
        }
    }
    return 0;
}

static int test_slot_clear_and_assign() {
    static const int32_t incoming_values[] = {
        -2, -1, 0, 1, 2, 3
    };
    static const int32_t destination_values[] = {
        -2, -1, 0, 1, 2, 3
    };

    for (int slot = 0; slot < 3; ++slot) {
        for (unsigned si = 0; si < sizeof(incoming_values) / sizeof(incoming_values[0]); ++si) {
            for (unsigned di = 0; di < sizeof(destination_values) / sizeof(destination_values[0]); ++di) {
                const int32_t incoming = incoming_values[si];
                const int32_t destination = destination_values[di];

                configure_resources(static_cast<unsigned>(slot * 13 + si * 5 + di));
                UiItem before;
                fill_bytes(&before, sizeof(before), 0xC3);
                before.material_134 = 0x44444444;
                before.material_138 = 0x55555555;
                before.material_13c = 0x66666666;
                before.flags_174 = 0xA5;
                if (slot == 0) before.material_134 = destination;
                if (slot == 1) before.material_138 = destination;
                if (slot == 2) before.material_13c = destination;

                Model model;
                model.load();
                UiItem expected;
                copy_bytes(&expected, &before, sizeof(expected));
                model.set_material(slot, expected, incoming);

                UiItem actual;
                copy_bytes(&actual, &before, sizeof(actual));
                MaterialHandle source;
                source.id = incoming;
                call_slot(actual, slot, &source);

                if (!equal_bytes(&expected, &actual, sizeof(actual))) return 111;
                const int model_result = compare_model(model);
                if (model_result != 0) return 112 + model_result;
                if (g_dependency_error != 0) return 115;
            }
        }
    }
    return 0;
}

static int test_removal_paths() {
    // A single live destination whose last reference is dropped by the clear
    // path must be released and removed, then replaced by the canonical -1.
    for (int slot = 0; slot < 3; ++slot) {
        reset_resources();
        g_resources[6].alive = 1;
        g_resources[6].references = 1;
        g_resources[6].name_empty = 0;

        UiItem item;
        fill_bytes(&item, sizeof(item), 0x3C);
        item.material_134 = -1;
        item.material_138 = -1;
        item.material_13c = -1;
        item.flags_174 = 0x99;
        if (slot == 0) item.material_134 = 6;
        if (slot == 1) item.material_138 = 6;
        if (slot == 2) item.material_13c = 6;

        MaterialHandle empty;
        empty.id = -1;
        call_slot(item, slot, &empty);

        if (slot_value(item, slot) != -1) return 121;
        if (g_resources[6].references != 0 || g_resources[6].alive != 0)
            return 122;
        if (g_event_count != 2) return 123;
        if (g_events[0].kind != EVENT_RELEASE || g_events[0].handle != 6)
            return 124;
        if (g_events[1].kind != EVENT_REMOVE || g_events[1].handle != 6)
            return 125;
        if (g_dependency_error != 0) return 126;
    }

    // Whole disabled target: only the live destination is released/removed;
    // the canonical -1 and the non-canonical -2 stay as they are.
    {
        reset_resources();
        g_resources[6].alive = 1;
        g_resources[6].references = 1;
        g_resources[6].name_empty = 0;

        MaterialOwner owner;
        owner.material_0 = -1;
        owner.material_1 = -1;
        owner.material_2 = -1;
        material_owner = &owner;

        UiItem item;
        fill_bytes(&item, sizeof(item), 0x4D);
        item.material_134 = 6;
        item.material_138 = -1;
        item.material_13c = -2;
        item.flags_174 = 0x33;
        item.set_as_menu_item(0);

        if (item.material_134 != -1) return 131;
        if (item.material_138 != -1) return 132;
        if (item.material_13c != -2) return 133;
        if (item.flags_174 != 0x31) return 134;
        if (g_resources[6].references != 0 || g_resources[6].alive != 0)
            return 135;
        if (g_event_count != 2) return 136;
        if (g_events[0].kind != EVENT_RELEASE || g_events[0].handle != 6)
            return 137;
        if (g_events[1].kind != EVENT_REMOVE || g_events[1].handle != 6)
            return 138;
        if (g_dependency_error != 0) return 139;
    }

    material_owner = 0;
    return 0;
}

// ---------------------------------------------------------------------------
// Direct comparison with the accepted original setters.  Only negative source
// and destination values are used: they execute the original fast path without
// touching the resource-manager globals, which have no audited fixture here.
// ---------------------------------------------------------------------------

static int test_original_setters() {
    const uintptr_t address_134 =
        reinterpret_cast<uintptr_t>(&original_ui_sprite_set_handle_134);
    const uintptr_t address_138 =
        reinterpret_cast<uintptr_t>(&original_ui_sprite_set_handle_138);

    if (address_134 != 0x41F7E0u || address_138 != 0x41F880u ||
        reinterpret_cast<uintptr_t>(oracle_rdata) != 0x92D000u) {
        const char limit[] =
            "LIMIT: accepted setter comparison skipped (references/.oracle_rdata "
            "not mapped); per-slot and target model checks still ran\n";
        test_write(limit, sizeof(limit) - 1);
        return 0;
    }

    // The original empty-name path scans the original literal at 0x9998BC.
    oracle_rdata[0x6C8BC] = 0;

    static const int32_t sources[] = {
        -1, -2, -3, -2147483647 - 1
    };
    static const int32_t destinations[] = {
        -1, -2, -3, -4, -2147483647 - 1, -2147483647
    };

    for (int slot = 0; slot < 2; ++slot) {
        for (unsigned si = 0; si < sizeof(sources) / sizeof(sources[0]); ++si) {
            for (unsigned di = 0;
                 di < sizeof(destinations) / sizeof(destinations[0]); ++di) {
                configure_resources(static_cast<unsigned>(slot * 19 + si * 7 + di));
                UiItem original_item;
                UiItem candidate_item;
                fill_bytes(&original_item, sizeof(original_item), 0x6D);
                original_item.material_134 = 0x12345678;
                original_item.material_138 = 0x23456789;
                original_item.material_13c = 0x3456789A;
                original_item.flags_174 = 0xE7;
                if (slot == 0) original_item.material_134 = destinations[di];
                if (slot == 1) original_item.material_138 = destinations[di];
                copy_bytes(&candidate_item, &original_item,
                           sizeof(candidate_item));

                MaterialHandle source;
                source.id = sources[si];

                if (slot == 0)
                    original_ui_sprite_set_handle_134(&original_item, &source);
                else
                    original_ui_sprite_set_handle_138(&original_item, &source);

                call_slot(candidate_item, slot, &source);

                if (!equal_bytes(&original_item, &candidate_item,
                                 sizeof(original_item)))
                    return 201;
                if (slot_value(original_item, slot) != destinations[di]) return 202;
                if (g_dependency_error != 0) return 203;
                if (g_event_count != 0) return 204;
            }
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Whole-target differential against the independent model.
// ---------------------------------------------------------------------------

static void set_owner_handles(MaterialOwner& owner, int32_t a, int32_t b,
                              int32_t c) {
    owner.material_0 = a;
    owner.material_1 = b;
    owner.material_2 = c;
}

static int run_target_case(MaterialOwner& owner, int32_t a, int32_t b, int32_t c,
                           int32_t d0, int32_t d1, int32_t d2,
                           uint8_t enabled, uint8_t old_flags,
                           unsigned seed, bool mutate_owner) {
    configure_resources(seed);
    set_owner_handles(owner, a, b, c);

    UiItem before;
    fill_bytes(&before, sizeof(before), static_cast<unsigned char>(seed * 37u));
    before.material_134 = d0;
    before.material_138 = d1;
    before.material_13c = d2;
    before.flags_174 = old_flags;

    material_owner = &owner;
    g_mutated_owner = false;
    if (mutate_owner) {
        // A second, distinguishable owner becomes current after the first
        // dependency event.  The target must keep using its original snapshot.
        static MaterialOwner alternate;
        set_owner_handles(alternate, 4, 5, 6);
        g_mutation_target = &alternate;
        g_mutation_event = 1;
    } else {
        g_mutation_target = 0;
        g_mutation_event = -1;
    }

    Model model;
    model.load();
    UiItem expected;
    copy_bytes(&expected, &before, sizeof(expected));
    expected.flags_174 = expected_flags(old_flags, enabled);

    if (enabled != 0) {
        if (a >= 0) model.retain(a);
        model.set_material(0, expected, a);
        if (a >= 0) model.release(a);

        if (b >= 0) model.retain(b);
        model.set_material(1, expected, b);
        if (b >= 0) model.release(b);

        if (c >= 0) model.retain(c);
        model.set_material(2, expected, c);
        if (c >= 0) model.release(c);
    } else {
        model.set_material(0, expected, -1);
        model.set_material(1, expected, -1);
        model.set_material(2, expected, -1);
    }

    UiItem actual;
    copy_bytes(&actual, &before, sizeof(actual));
    actual.set_as_menu_item(enabled);

    if (!equal_bytes(&expected, &actual, sizeof(actual))) return 301;
    const int model_result = compare_model(model);
    if (model_result != 0) return 302 + model_result;
    if (g_dependency_error != 0) return 305;

    // The owner singleton itself is never written.
    if (owner.material_0 != a || owner.material_1 != b ||
        owner.material_2 != c)
        return 306;

    if (mutate_owner && !g_mutated_owner) return 307;

    return 0;
}

static int test_target_edges() {
    MaterialOwner owner;

    // Regression case from review: every destination is -2, all source tokens
    // are empty (-1) and the enabled argument is nonzero.  The accepted original
    // setters leave -2 unchanged; they do not write -1.
    for (int enabled = 0; enabled <= 0xFF; ++enabled) {
        const int result = run_target_case(owner, -1, -1, -1,
                                           -2, -2, -2,
                                           static_cast<uint8_t>(enabled),
                                           0x5A, 0x900u + static_cast<unsigned>(enabled),
                                           false);
        if (result != 0) return result + 1000;
    }

    // Negative non-canonical destinations, including INT_MIN, survive both the
    // enabled and disabled paths.
    static const int32_t negative_destinations[] = {
        -2, -3, -4, -2147483647 - 1, -2147483647
    };
    for (unsigned i = 0;
         i < sizeof(negative_destinations) / sizeof(negative_destinations[0]); ++i) {
        for (unsigned enabled = 0; enabled < 4; ++enabled) {
            const int result = run_target_case(
                owner, -2, -3, -2147483647 - 1,
                negative_destinations[i], negative_destinations[i],
                negative_destinations[i], static_cast<uint8_t>(enabled),
                static_cast<uint8_t>(0x11u * (i + 1u)),
                0x1000u + i * 7u + enabled, false);
            if (result != 0) return result + 2000;
        }
    }

    // Explicit clear/assign outcomes for each slot with a live destination.
    static const int32_t live_destinations[] = { 0, 1, 2, 3 };
    for (unsigned d = 0;
         d < sizeof(live_destinations) / sizeof(live_destinations[0]); ++d) {
        for (unsigned source = 0; source < 4; ++source) {
            const int result = run_target_case(
                owner, static_cast<int32_t>(source),
                static_cast<int32_t>((source + 1u) & 3u),
                static_cast<int32_t>((source + 2u) & 3u),
                live_destinations[d], live_destinations[(d + 1u) & 3u],
                live_destinations[(d + 2u) & 3u], 1,
                static_cast<uint8_t>(0xC0u + d), 0x2000u + d * 11u + source,
                false);
            if (result != 0) return result + 3000;
        }
    }

    // Nonzero arguments whose low bit is zero must select the material branch
    // but clear flag bits 1 and 2.
    static const uint8_t odd_values[] = { 2, 4, 0x80, 0xFE };
    for (unsigned i = 0; i < sizeof(odd_values) / sizeof(odd_values[0]); ++i) {
        const int result = run_target_case(owner, 0, 1, 2,
                                           3, 3, 3, odd_values[i], 0xFF,
                                           0x3000u + i, false);
        if (result != 0) return result + 4000;
    }

    // Owner-snapshot behavior.
    {
        const int result = run_target_case(owner, 0, 1, 2,
                                           3, 3, 3, 1, 0x00, 0x4000u, true);
        if (result != 0) return result + 5000;
    }

    material_owner = 0;
    return 0;
}

static int test_target_sweep() {
    MaterialOwner owner;
    static const int32_t handles[] = { -2, -1, 0, 1, 2, 3, 4, 5 };
    static const int32_t destinations[] = { -3, -2, -1, 0, 1, 2, 3, 4 };
    static const uint8_t enabled_values[] = { 0, 1, 2, 3, 0x7F, 0x80, 0xFF };
    static const uint8_t flag_values[] = { 0x00, 0x01, 0x5A, 0xA5, 0xFF };

    uint32_t state = 0x12345678u;
    for (unsigned i = 0; i < 4096; ++i) {
        state = state * 1664525u + 1013904223u;
        const unsigned h0 = state & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned h1 = (state >> 3) & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned h2 = (state >> 6) & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned d0 = (state >> 9) & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned d1 = (state >> 12) & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned d2 = (state >> 15) & 7u;
        state = state * 1664525u + 1013904223u;
        const unsigned e = (state >> 18) % (sizeof(enabled_values) /
                                            sizeof(enabled_values[0]));
        state = state * 1664525u + 1013904223u;
        const unsigned f = (state >> 21) % (sizeof(flag_values) /
                                            sizeof(flag_values[0]));

        const int result = run_target_case(
            owner, handles[h0], handles[h1], handles[h2],
            destinations[d0], destinations[d1], destinations[d2],
            enabled_values[e], flag_values[f], 0x5000u + i, false);
        if (result != 0) {
            write_hex(i);
            return result + 6000;
        }
    }
    material_owner = 0;
    return 0;
}

extern "C" int test_main() {
    int result = test_slot_negative_constants();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    result = test_slot_clear_and_assign();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    result = test_removal_paths();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    result = test_original_setters();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    result = test_target_edges();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    result = test_target_sweep();
    if (result != 0) { write_hex(static_cast<uint32_t>(result)); return result; }

    const char ok[] = "OK: material slots, negative destinations, flags, "
                      "reference accounting and target cases passed\n";
    test_write(ok, sizeof(ok) - 1);
    return 0;
}
