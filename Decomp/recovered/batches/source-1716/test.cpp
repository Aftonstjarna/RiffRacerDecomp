#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

using riff_recovered::ScaleItem;
using riff_recovered::ScaleItemVtable;
using riff_recovered::ScaleItemNotify;
using riff_recovered::ScaleAttachment;
using riff_recovered::ScaleRecord;

// ---------------------------------------------------------------------------
// Freestanding test support.  No 32-bit C/C++ runtime is linked.
// ---------------------------------------------------------------------------
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i != count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i != count; ++i) d[i] = static_cast<unsigned char>(value);
    return destination;
}

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);

extern "C" void RIFF_ITEM_THISCALL original_item_set_scale(
    ScaleItem*, const float*);

// ---------------------------------------------------------------------------
// Small helpers.  All byte copies are explicit to avoid library dependencies.
// ---------------------------------------------------------------------------
static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i != count; ++i) d[i] = s[i];
}

static bool bytes_equal(const void* left, const void* right, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i != count; ++i) if (a[i] != b[i]) return false;
    return true;
}

static void put_bits(float& value, uint32_t bits) {
    copy_bytes(&value, &bits, 4);
}

static uint32_t get_bits(const float& value) {
    uint32_t bits;
    copy_bytes(&bits, &value, 4);
    return bits;
}

static uint32_t random_word(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void fill_random(unsigned char* bytes, unsigned count, uint32_t& state) {
    for (unsigned i = 0; i != count; ++i) {
        if ((i & 3u) == 0) state = random_word(state);
        bytes[i] = static_cast<unsigned char>(state >> (8 * (i & 3u)));
    }
}

static void print(const char* text) {
    unsigned n = 0;
    while (text[n]) ++n;
    test_write(text, n);
}

static void print_hex(uint32_t value) {
    char digits[9];
    for (unsigned i = 0; i != 8; ++i)
        digits[i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15u];
    digits[8] = '\n';
    test_write(digits, 9);
}

// ---------------------------------------------------------------------------
// Test fixture.  Every object has its own vtable pointer so the original's
// raw [eax+0x74] calls reach the recorded callback.
// ---------------------------------------------------------------------------
enum {
    ATTACHMENT_MAX = 8,
    CHILD_MAX = 8,
    RECORD_MAX = 8,
    EVENT_MAX = 64
};

static ScaleItemNotify record_callback;

static void RIFF_ITEM_THISCALL on_slot_74(ScaleItem* object);

struct Fixture {
    ScaleItem item;
    ScaleAttachment attachments[ATTACHMENT_MAX];
    ScaleItem children[CHILD_MAX];
    ScaleRecord records[RECORD_MAX];
    ScaleItem* child_pointers[CHILD_MAX];
    ScaleItemVtable vtable;
};

static Fixture fixture;
static Fixture pristine;
static Fixture expected_fixture;
static uint32_t events[EVENT_MAX];
static uint32_t expected_events[EVENT_MAX];
static unsigned event_count;
static unsigned expected_event_count;
static Fixture* active_fixture;
static unsigned callback_mode;
static bool callback_used;

static void RIFF_ITEM_THISCALL on_slot_74(ScaleItem* object) {
    if (event_count != EVENT_MAX) events[event_count++] =
        static_cast<uint32_t>(reinterpret_cast<uintptr_t>(object));
    Fixture& f = *active_fixture;
    switch (callback_mode) {
        case 1: // self callback shortens the child range to one element
            if (object == &f.item && !callback_used && f.item.child_begin != 0) {
                callback_used = true;
                f.item.child_end = f.item.child_begin + 1;
            }
            break;
        case 2: // first child callback shrinks the remaining range to one more
            if (object != &f.item && !callback_used && f.item.child_begin != 0) {
                callback_used = true;
                f.item.child_end = f.item.child_begin + 2;
            }
            break;
        case 3: // self callback advances begin; original does not re-read begin
            if (object == &f.item && !callback_used &&
                f.item.child_begin != 0 && f.item.child_end != 0 &&
                f.item.child_end != f.item.child_begin) {
                callback_used = true;
                f.item.child_begin = f.item.child_begin + 1;
            }
            break;
        case 4: // self callback empties the range
            if (object == &f.item && !callback_used && f.item.child_begin != 0) {
                callback_used = true;
                f.item.child_end = f.item.child_begin;
            }
            break;
        case 5: // visited objects are mutated to exercise side-effect capture
            object->dirty_flags ^= 0x80000000u;
            break;
        default:
            break;
    }
}

struct CaseSpec {
    unsigned record_count;
    unsigned child_count;
    unsigned null_record_mask;
    bool null_empty_records;
    bool null_empty_children;
    bool duplicate_records;
    unsigned alias;
    unsigned mode;
    uint32_t control;
    uint32_t seed;
    uint32_t values[2];
    uint32_t scale[2];
    uint32_t base[2];
    uint32_t factor[2];
    uint32_t stored[ATTACHMENT_MAX][2];
    uint32_t attachment_flags[ATTACHMENT_MAX];
};

static void build_fixture(const CaseSpec& spec) {
    uint32_t state = spec.seed | 1u;
    fill_random(reinterpret_cast<unsigned char*>(&fixture), sizeof(fixture), state);

    record_callback = &on_slot_74;
    fixture.vtable.slot_74 = record_callback;
    fixture.item.vtable = &fixture.vtable;
    for (unsigned i = 0; i != ATTACHMENT_MAX; ++i)
        fixture.attachments[i].vtable = &fixture.vtable;
    for (unsigned i = 0; i != CHILD_MAX; ++i)
        fixture.children[i].vtable = &fixture.vtable;

    fixture.item.scale_x = 0.0f;
    fixture.item.scale_y = 0.0f;
    put_bits(fixture.item.scale_x, spec.scale[0]);
    put_bits(fixture.item.scale_y, spec.scale[1]);
    put_bits(fixture.item.base_x, spec.base[0]);
    put_bits(fixture.item.base_y, spec.base[1]);
    put_bits(fixture.item.factor_x, spec.factor[0]);
    put_bits(fixture.item.factor_y, spec.factor[1]);

    for (unsigned i = 0; i != ATTACHMENT_MAX; ++i) {
        put_bits(fixture.attachments[i].scale_x, spec.stored[i][0]);
        put_bits(fixture.attachments[i].scale_y, spec.stored[i][1]);
        fixture.attachments[i].dirty_flags = spec.attachment_flags[i];
    }

    for (unsigned i = 0; i != RECORD_MAX; ++i) fixture.records[i].attachment = 0;
    for (unsigned i = 0; i != spec.record_count; ++i) {
        if ((spec.null_record_mask & (1u << i)) == 0) {
            const unsigned target = spec.duplicate_records ? (i % 3u) : i;
            fixture.records[i].attachment = &fixture.attachments[target];
        }
    }
    if (spec.record_count == 0 && spec.null_empty_records) {
        fixture.item.record_begin = 0;
        fixture.item.record_end = 0;
    } else {
        fixture.item.record_begin = &fixture.records[0];
        fixture.item.record_end = &fixture.records[spec.record_count];
    }

    for (unsigned i = 0; i != CHILD_MAX; ++i)
        fixture.child_pointers[i] = &fixture.children[i];
    if (spec.child_count == 0 && spec.null_empty_children) {
        fixture.item.child_begin = 0;
        fixture.item.child_end = 0;
    } else {
        fixture.item.child_begin = &fixture.child_pointers[0];
        fixture.item.child_end = &fixture.child_pointers[spec.child_count];
    }
}

static uint32_t installed_fs_head;
static unsigned comparisons;
static unsigned dirty_changed_cases;
static unsigned dirty_unchanged_cases;
static unsigned failure_code;

static bool record_events_match() {
    if (event_count != expected_event_count) return false;
    for (unsigned i = 0; i != event_count; ++i)
        if (events[i] != expected_events[i]) return false;
    return true;
}

// Runs the original and recovered methods on byte-identical fixtures and
// compares the complete fixture image (including all untouched bytes), the
// ordered callback sequence, and the cumulative MXCSR exception flags.
static bool run_case(const CaseSpec& spec, uint32_t code) {
    if (test_get_fs_head() != installed_fs_head) {
        failure_code = code * 100u + 1u;
        return false;
    }

    build_fixture(spec);
    copy_bytes(&pristine, &fixture, sizeof(fixture));

    float values[2];
    put_bits(values[0], spec.values[0]);
    put_bits(values[1], spec.values[1]);
    const float* argument = &values[0];
    if (spec.alias == 1) argument = &fixture.item.scale_x;
    else if (spec.alias == 2) argument = &fixture.item.scale_y;
    else if (spec.alias == 3) argument = &fixture.item.base_x;
    else if (spec.alias == 4)
        argument = reinterpret_cast<const float*>(&fixture.item.record_begin);

    active_fixture = &fixture;
    callback_mode = spec.mode;
    callback_used = false;
    event_count = 0;

    test_set_mxcsr(spec.control);
    original_item_set_scale(&fixture.item, argument);
    const uint32_t original_flags = test_get_mxcsr();
    if (test_get_fs_head() != installed_fs_head) {
        failure_code = code * 100u + 2u;
        return false;
    }

    // Determine whether this case exercised each dirty-flag branch.
    if (spec.record_count != 0) {
        bool changed = false;
        for (unsigned i = 0; i != spec.record_count; ++i) {
            if ((spec.null_record_mask & (1u << i)) != 0) continue;
            if ((fixture.attachments[i].dirty_flags & 8u) !=
                (spec.attachment_flags[i] & 8u))
                changed = true;
        }
        if (changed) ++dirty_changed_cases; else ++dirty_unchanged_cases;
    }

    copy_bytes(&expected_fixture, &fixture, sizeof(fixture));
    expected_event_count = event_count;
    for (unsigned i = 0; i != event_count; ++i) expected_events[i] = events[i];

    copy_bytes(&fixture, &pristine, sizeof(fixture));
    callback_used = false;
    event_count = 0;

    test_set_mxcsr(spec.control);
    fixture.item.set_scale(argument);
    const uint32_t recovered_flags = test_get_mxcsr();

    ++comparisons;
    if (test_get_fs_head() != installed_fs_head) {
        failure_code = code * 100u + 3u;
        return false;
    }
    if (!record_events_match()) {
        failure_code = code * 100u + 4u;
        return false;
    }
    if (original_flags != recovered_flags) {
        failure_code = code * 100u + 5u;
        return false;
    }
    if (spec.alias == 0 &&
        (get_bits(fixture.item.scale_x) != spec.values[0] ||
         get_bits(fixture.item.scale_y) != spec.values[1])) {
        print("FAIL: recovered item did not store the incoming scale pair\n");
        failure_code = code * 100u + 8u;
        return false;
    }
    if (!bytes_equal(&fixture, &expected_fixture, sizeof(fixture))) {
        const unsigned char* a = reinterpret_cast<const unsigned char*>(&expected_fixture);
        const unsigned char* b = reinterpret_cast<const unsigned char*>(&fixture);
        for (unsigned i = 0; i != sizeof(fixture); ++i) {
            if (a[i] != b[i]) {
                print("fixture mismatch case=");
                print_hex(code);
                print("offset=");
                print_hex(i);
                print("original bytes=");
                print_hex((static_cast<uint32_t>(a[i]) << 24) |
                          (static_cast<uint32_t>(a[(i + 1) % sizeof(fixture)]) << 16) |
                          (static_cast<uint32_t>(a[(i + 2) % sizeof(fixture)]) << 8) |
                          static_cast<uint32_t>(a[(i + 3) % sizeof(fixture)]));
                print("recovered bytes=");
                print_hex((static_cast<uint32_t>(b[i]) << 24) |
                          (static_cast<uint32_t>(b[(i + 1) % sizeof(fixture)]) << 16) |
                          (static_cast<uint32_t>(b[(i + 2) % sizeof(fixture)]) << 8) |
                          static_cast<uint32_t>(b[(i + 3) % sizeof(fixture)]));
                break;
            }
        }
        failure_code = code * 100u + 6u;
        return false;
    }
    return true;
}

static CaseSpec default_spec() {
    CaseSpec s;
    s.record_count = 0;
    s.child_count = 0;
    s.null_record_mask = 0;
    s.null_empty_records = false;
    s.null_empty_children = false;
    s.duplicate_records = false;
    s.alias = 0;
    s.mode = 0;
    s.control = 0x1f80u;
    s.seed = 0x1234567u;
    s.values[0] = 0x3f800000u;
    s.values[1] = 0x3f800000u;
    s.scale[0] = 0x3f800000u;
    s.scale[1] = 0x3f800000u;
    s.base[0] = 0x3f800000u;
    s.base[1] = 0x3f800000u;
    s.factor[0] = 0x3f800000u;
    s.factor[1] = 0x3f800000u;
    for (unsigned i = 0; i != ATTACHMENT_MAX; ++i) {
        s.stored[i][0] = 0x3f800000u;
        s.stored[i][1] = 0x3f800000u;
        s.attachment_flags[i] = 0x10u + i;
    }
    return s;
}

// Values chosen so that the attachment result equals the stored pair exactly
// for the normal path; used to exercise the "no dirty bit" branch.
static uint32_t exact_result(uint32_t value, uint32_t base, uint32_t factor) {
    float v, b, f, first, result;
    put_bits(v, value);
    put_bits(b, base);
    put_bits(f, factor);
    first = b * v;
    result = f * first;
    return get_bits(result);
}

extern "C" int test_main() {
    uint32_t fs_storage[8];
    for (unsigned i = 0; i != 8; ++i) fs_storage[i] = 0x11111111u * (i + 1u);
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0) {
        print("FAIL: test_install_fs\n");
        return 1;
    }
    installed_fs_head = test_get_fs_head();
    if (installed_fs_head != fs_storage[0]) {
        print("FAIL: FS backing not installed as expected\n");
        return 2;
    }

    const uint32_t saved_mxcsr = test_get_mxcsr();
    test_set_mxcsr(0x1f80u);

    CaseSpec s;

    // Basic empty-list paths, including both null and non-null equal ranges.
    s = default_spec(); s.seed = 0x00000001u;
    if (!run_case(s, 1)) { print("FAIL: empty ranges\n"); return 10; }
    if (event_count != 1 ||
        events[0] != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&fixture.item))) {
        print("FAIL: empty ranges did not notify self\n"); return 10;
    }
    s.null_empty_records = true; s.null_empty_children = true; s.seed = 0x00000002u;
    if (!run_case(s, 2)) { print("FAIL: null empty ranges\n"); return 11; }
    if (event_count != 1 ||
        events[0] != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&fixture.item))) {
        print("FAIL: null empty ranges did not notify self\n"); return 11;
    }

    // One attachment, unchanged and changed.
    s = default_spec(); s.record_count = 1; s.seed = 0x00000003u;
    s.values[0] = 0x40000000u; s.values[1] = 0x40400000u;
    s.scale[0] = 0x40000000u; s.scale[1] = 0x40400000u;
    s.base[0] = 0x3f800000u; s.base[1] = 0x3f800000u;
    s.factor[0] = 0x3f800000u; s.factor[1] = 0x3f800000u;
    s.stored[0][0] = exact_result(s.values[0], s.base[0], s.factor[0]);
    s.stored[0][1] = exact_result(s.values[1], s.base[1], s.factor[1]);
    if (!run_case(s, 3)) { print("FAIL: unchanged attachment\n"); return 12; }
    if (get_bits(fixture.attachments[0].scale_x) != 0x40000000u ||
        get_bits(fixture.attachments[0].scale_y) != 0x40400000u ||
        fixture.attachments[0].dirty_flags != 0x10u) {
        print("FAIL: unchanged attachment result/flag\n"); return 12;
    }

    s.seed = 0x00000004u;
    s.stored[0][0] = 0x3f800000u; s.stored[0][1] = 0x3f800000u;
    s.attachment_flags[0] = 0x000000f7u;
    if (!run_case(s, 4)) { print("FAIL: changed attachment\n"); return 13; }
    if (get_bits(fixture.attachments[0].scale_x) != 0x40000000u ||
        get_bits(fixture.attachments[0].scale_y) != 0x40400000u ||
        fixture.attachments[0].dirty_flags != 0x000000ffu) {
        print("FAIL: changed attachment result/flag\n"); return 13;
    }

    // Records with null holes and mixed initial values.
    s = default_spec(); s.record_count = 5; s.null_record_mask = 0x0au;
    s.seed = 0x00000005u;
    for (unsigned i = 0; i != ATTACHMENT_MAX; ++i) {
        s.stored[i][0] = (i & 1u) ? 0x3f800000u : 0xbf800000u;
        s.stored[i][1] = (i & 2u) ? 0x00000000u : 0x80000000u;
        s.attachment_flags[i] = 0u;
    }
    if (!run_case(s, 5)) { print("FAIL: null records/mixed flags\n"); return 14; }

    // Plain callback sequence with children, then range-mutation modes.
    s = default_spec(); s.record_count = 2; s.child_count = 4;
    s.mode = 0; s.seed = 0x000000f0u;
    if (!run_case(s, 60)) { print("FAIL: child callback sequence\n"); return 20; }
    if (event_count != 5) { print("FAIL: child callback count\n"); return 20; }
    if (events[0] != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&fixture.item))) {
        print("FAIL: self callback received wrong this\n"); return 20;
    }
    for (unsigned i = 0; i != 4; ++i) {
        if (events[i + 1] != static_cast<uint32_t>(
                reinterpret_cast<uintptr_t>(&fixture.children[i]))) {
            print("FAIL: child callback order/this\n"); return 20;
        }
    }

    // Callback sequence and range mutation modes.
    for (unsigned mode = 1; mode <= 5; ++mode) {
        s = default_spec(); s.record_count = 2; s.child_count = 4;
        s.mode = mode; s.seed = 0x00000100u + mode;
        s.values[0] = 0x3f000000u; s.values[1] = 0x3f000000u;
        s.scale[0] = 0x3f000000u; s.scale[1] = 0x3f000000u;
        s.base[0] = 0x3f800000u; s.base[1] = 0x3f800000u;
        s.factor[0] = 0x3f800000u; s.factor[1] = 0x3f800000u;
        if (!run_case(s, 6 + mode)) { print("FAIL: callback mutation mode\n"); return 20; }
        static const unsigned expected_events_by_mode[6] = {0, 2, 3, 4, 1, 5};
        if (event_count != expected_events_by_mode[mode]) {
            print("FAIL: callback mutation event count\n"); return 20;
        }
    }

    // Duplicate record pointers: the same attachment is visited more than once.
    s = default_spec(); s.record_count = 7; s.duplicate_records = true;
    s.null_record_mask = 0x20u; s.seed = 0x00000020u;
    if (!run_case(s, 61)) { print("FAIL: duplicate record pointers\n"); return 21; }

    // The argument may alias the item's own fields.  This checks the original
    // read-first/store/second ordering and the record_begin load point.
    for (unsigned alias = 1; alias <= 4; ++alias) {
        s = default_spec(); s.record_count = 2; s.child_count = 1;
        s.alias = alias; s.seed = 0x00000030u + alias;
        s.values[0] = 0x40000000u; s.values[1] = 0x40400000u;
        if (!run_case(s, 62 + alias)) { print("FAIL: aliased argument\n"); return 22; }
    }

    // Signed zero is equal under ucomiss, while NaN is always unequal.
    s = default_spec(); s.record_count = 1; s.seed = 0x00000010u;
    s.values[0] = 0x00000000u; s.values[1] = 0x80000000u;
    s.scale[0] = 0x00000000u; s.scale[1] = 0x80000000u;
    s.base[0] = 0x3f800000u; s.base[1] = 0xbf800000u;
    s.factor[0] = 0x3f800000u; s.factor[1] = 0xbf800000u;
    s.stored[0][0] = 0x80000000u; s.stored[0][1] = 0x00000000u;
    s.attachment_flags[0] = 0xfffffff7u;
    if (!run_case(s, 30)) { print("FAIL: signed zero compare\n"); return 31; }

    s.seed = 0x00000011u;
    s.stored[0][0] = 0x7fc00000u; s.stored[0][1] = 0xffc00000u;
    if (!run_case(s, 31)) { print("FAIL: NaN compare\n"); return 32; }

    // MXCSR rounding, flush-to-zero and denormals-are-zero control variants.
    for (unsigned rounding = 0; rounding != 4; ++rounding) {
        for (unsigned flush = 0; flush != 4; ++flush) {
            s = default_spec(); s.record_count = 3; s.child_count = 2;
            s.seed = 0x2000u + rounding * 16u + flush;
            s.control = 0x1f80u | (rounding << 13) | ((flush & 1u) << 15) |
                        ((flush >> 1) << 6);
            s.base[0] = 0x00800000u; s.base[1] = 0x00000001u;
            s.factor[0] = 0x007fffffu; s.factor[1] = 0x80000001u;
            s.scale[0] = 0x00800001u; s.scale[1] = 0x7f7fffffu;
            s.stored[0][0] = 0x00000001u; s.stored[0][1] = 0x80000001u;
            s.stored[1][0] = 0x7f800000u; s.stored[1][1] = 0xff800000u;
            s.stored[2][0] = 0x3f800000u; s.stored[2][1] = 0xbf800000u;
            if (!run_case(s, 40 + rounding * 4u + flush)) {
                print("FAIL: MXCSR control variant\n"); return 33;
            }
        }
    }

    // Exhaustive small pattern matrix over one coordinate.
    static const uint32_t patterns[] = {
        0x00000000u, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x00000001u, 0x80000001u, 0x007fffffu, 0x00800000u,
        0x7f7fffffu, 0xff7fffffu, 0x7f800000u, 0xff800000u,
        0x7fc00000u, 0xffc00000u, 0x7f800001u, 0xff800001u,
        0x3f000000u, 0xbf000000u, 0x40000000u, 0xc0000000u
    };
    const unsigned pattern_count = sizeof(patterns) / sizeof(patterns[0]);
    unsigned case_number = 1000;
    for (unsigned a = 0; a != pattern_count; ++a) {
        for (unsigned b = 0; b != pattern_count; ++b) {
            s = default_spec();
            s.record_count = 2;
            s.child_count = 0;
            s.seed = 0x30000000u + a * 32u + b;
            s.values[0] = patterns[a]; s.values[1] = patterns[b];
            s.scale[0] = patterns[a]; s.scale[1] = patterns[b];
            s.base[0] = patterns[(a + 1) % pattern_count];
            s.base[1] = patterns[(b + 2) % pattern_count];
            s.factor[0] = patterns[(a + 3) % pattern_count];
            s.factor[1] = patterns[(b + 4) % pattern_count];
            s.stored[0][0] = patterns[(a + 5) % pattern_count];
            s.stored[0][1] = patterns[(b + 6) % pattern_count];
            s.stored[1][0] = patterns[(a + 7) % pattern_count];
            s.stored[1][1] = patterns[(b + 8) % pattern_count];
            if (!run_case(s, ++case_number)) {
                print("FAIL: pattern matrix\n"); return 50;
            }
        }
    }

    // Deterministic pseudo-random differential cases over full fixtures.
    uint32_t random = 0x5a17e341u;
    for (unsigned n = 0; n != 4096; ++n) {
        s = default_spec();
        s.seed = random_word(random);
        s.record_count = random_word(random) % (RECORD_MAX + 1u);
        s.child_count = random_word(random) % (CHILD_MAX + 1u);
        s.null_record_mask = random_word(random) & 0xffu;
        s.null_empty_records = (random_word(random) & 1u) != 0;
        s.null_empty_children = (random_word(random) & 1u) != 0;
        s.duplicate_records = (random_word(random) & 1u) != 0;
        s.alias = random_word(random) % 5u;
        s.mode = random_word(random) % 6u;
        s.control = 0x1f80u | ((random_word(random) & 3u) << 13) |
                    ((random_word(random) & 1u) << 15) |
                    ((random_word(random) & 1u) << 6);
        s.values[0] = random_word(random); s.values[1] = random_word(random);
        s.scale[0] = random_word(random); s.scale[1] = random_word(random);
        s.base[0] = random_word(random); s.base[1] = random_word(random);
        s.factor[0] = random_word(random); s.factor[1] = random_word(random);
        for (unsigned i = 0; i != ATTACHMENT_MAX; ++i) {
            s.stored[i][0] = random_word(random);
            s.stored[i][1] = random_word(random);
            s.attachment_flags[i] = random_word(random);
        }
        if (!run_case(s, 100000u + n)) {
            print("FAIL: randomized differential case\n"); return 60;
        }
    }

    test_set_mxcsr(saved_mxcsr);
    if (test_get_fs_head() != installed_fs_head) {
        print("FAIL: FS head not restored at end\n");
        return 70;
    }
    if (dirty_changed_cases == 0 || dirty_unchanged_cases == 0) {
        print("FAIL: dirty branches were not both exercised\n");
        return 71;
    }

    print("PASS: item-set-scale differential comparisons=");
    {
        char digits[16];
        unsigned n = 0;
        unsigned v = comparisons;
        do { digits[n++] = static_cast<char>('0' + v % 10u); v /= 10u; } while (v);
        char out[16];
        for (unsigned i = 0; i != n; ++i) out[i] = digits[n - 1u - i];
        out[n++] = '\n';
        test_write(out, n);
    }
    return 0;
}
