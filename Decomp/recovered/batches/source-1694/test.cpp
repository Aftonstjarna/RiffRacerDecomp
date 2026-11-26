// GCC/i386 freestanding behavioral harness for the recovered UI text setter.
// test.cpp is test-only and is not part of the Windows implementation build.

#include "impl.hpp"

extern "C" void __attribute__((thiscall))
original_ui_item_text_setter(UiItemText*, const uint16_t*);
extern "C" NarrowString* __attribute__((thiscall))
original_narrow_assign_range(NarrowString*, const char*, uint32_t);
extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// ---------------------------------------------------------------------------
// Test-only dependency doubles.
//
// Original 0x455520 (generateVisual) is a large unrecovered member. This task
// only establishes how the assigned setter marshals its arguments and consumes
// its eight-byte return. The oracle double below uses the exact original ABI:
// ECX = font, stack = {sret, text, primary, alternate, position, hAlign,
// vAlign, f1, b1, f2, b2}, RET 0x2C. It is placed in .oracle_genvis so a local
// linker (or a runner that supports fixed test sections) can map it at
// 0x455520. It is a controlled double, not recovered generateVisual code.
// ---------------------------------------------------------------------------

union FloatBits {
    uint32_t bits;
    float value;
};

static uint32_t to_bits(float value) {
    FloatBits v;
    v.value = value;
    return v.bits;
}

static float from_bits(uint32_t bits) {
    FloatBits v;
    v.bits = bits;
    return v.value;
}

struct GenCall {
    Font* self;
    const uint16_t* text;
    void* primary;
    void* alternate;
    const float* position;
    int32_t h_align;
    int32_t v_align;
    uint32_t f1_bits;
    uint8_t b1;
    uint32_t f2_bits;
    uint8_t b2;
};

static GenCall oracle_call;
static GenCall recovered_call;
static unsigned oracle_calls;
static unsigned recovered_calls;
static unsigned assign_calls;
static uint32_t out_width_bits;
static uint32_t out_height_bits;
static unsigned fs_head;
static bool fs_bad;
static UiItemText* active_item;
static const uint16_t* active_text;
static uint32_t expected_assign_count;
static bool order_bad;

static void record(GenCall& r, Font* self, const uint16_t* text, void* primary,
                   void* alternate, const float* position, int32_t h_align,
                   int32_t v_align, float f1, uint8_t b1, float f2, uint8_t b2) {
    r.self = self;
    r.text = text;
    r.primary = primary;
    r.alternate = alternate;
    r.position = position;
    r.h_align = h_align;
    r.v_align = v_align;
    r.f1_bits = to_bits(f1);
    r.b1 = b1;
    r.f2_bits = to_bits(f2);
    r.b2 = b2;
}

static void produce(TextExtent* out) {
    out->width = from_bits(out_width_bits);
    out->height = from_bits(out_height_bits);
}

extern "C" void __attribute__((thiscall, noinline, section(".oracle_genvis")))
oracle_genvis(Font* self, TextExtent* out, const uint16_t* text, void* primary,
              void* alternate, const float* position, int32_t h_align,
              int32_t v_align, float f1, uint8_t b1, float f2, uint8_t b2) {
    ++oracle_calls;
    record(oracle_call, self, text, primary, alternate, position,
           h_align, v_align, f1, b1, f2, b2);
    produce(out);
}

// Recovered-side dependency. This is a real member call under both GCC and
// MSVC. GCC's i386 thiscall+structure-return convention is not the original
// MSVC convention, so the differential oracle above is kept separate.
TextExtent RIFF_THISCALL Font::generate_visual(
    const uint16_t* text, void* primary, void* alternate, const float* position,
    int32_t h_align, int32_t v_align, float f1, uint8_t b1, float f2, uint8_t b2) {
    ++recovered_calls;
    record(recovered_call, this, text, primary, alternate, position,
           h_align, v_align, f1, b1, f2, b2);
    TextExtent out;
    produce(&out);
    return out;
}

// The recovered side forwards to the accepted original range assignment. The
// original setter calls the same accepted routine directly at 0x416520. Its
// nonzero copy path reaches the accepted memcpy-import thunk at 0x8F8D66,
// whose IAT slot at 0x92D494 is filled with the controlled callback below.
NarrowString* RIFF_THISCALL NarrowString::assign_range(const char* source,
                                                       uint32_t count) {
    ++assign_calls;
    // The recovered setter must finish the layout call and publish both
    // extents before delegating the narrow-string update.
    if (active_item != 0) {
        if (recovered_calls != 1) {
            order_bad = true;
        }
        if (source != reinterpret_cast<const char*>(active_text) ||
            count != expected_assign_count) {
            order_bad = true;
        }
        if (this == &active_item->text) {
            if (to_bits(active_item->extent_x) != out_width_bits ||
                to_bits(active_item->extent_y) != out_height_bits) {
                order_bad = true;
            }
        } else {
            order_bad = true;
        }
    }
    NarrowString* result = original_narrow_assign_range(this, source, count);
    if (test_get_fs_head() != fs_head) {
        fs_bad = true;
    }
    return result;
}

static void* copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = s[i];
    }
    return destination;
}

typedef void* (*CopyFunction)(void*, const void*, unsigned);
CopyFunction copy_import
    __attribute__((section(".test_iat"), used, aligned(4))) = copy_bytes;

// ---------------------------------------------------------------------------
// Fixtures and independent expectations.
// ---------------------------------------------------------------------------

struct TextBuffer {
    uint32_t before;
    uint16_t units[64];
    uint32_t after;
};

struct HeapBuffer {
    uint32_t before;
    unsigned char data[200];
    uint32_t after;
};

struct Fixture {
    uint32_t before[4];
    UiItemText item;
    uint32_t after[4];
};

static void fill_bytes(void* destination, unsigned count, unsigned char value) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = value;
    }
}

static void copy_bytes_range(void* destination, const void* source,
                             unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = s[i];
    }
}

static bool equal_bytes(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i) {
        if (x[i] != y[i]) {
            return false;
        }
    }
    return true;
}

static uint32_t byte_length(const unsigned char* bytes) {
    uint32_t n = 0;
    while (bytes[n] != 0) {
        ++n;
    }
    return n;
}

struct TextCase {
    const uint16_t* units;
    unsigned count;
    unsigned expected_bytes;
};

static const uint16_t units_empty[] = {0};
static const uint16_t units_ascii1[] = {0x0041};
static const uint16_t units_ascii3[] = {0x0041, 0x0042, 0x0043};
static const uint16_t units_u0100[] = {0x0100};
static const uint16_t units_u0100_ascii[] = {0x0100, 0x0041};
static const uint16_t units_u4142[] = {0x4142};
static const uint16_t units_odd3[] = {0x4142, 0x0043};
static const uint16_t units_odd15[] = {0x4142, 0x4142, 0x4142, 0x4142,
                                       0x4142, 0x4142, 0x4142, 0x0043};
static const uint16_t units_odd17[] = {0x4142, 0x4142, 0x4142, 0x4142,
                                       0x4142, 0x4142, 0x4142, 0x4142,
                                       0x0043};
static const uint16_t units_odd63[] = {
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x0043};
static const uint16_t units_u4142_8[] = {0x4142, 0x4142, 0x4142, 0x4142,
                                         0x4142, 0x4142, 0x4142, 0x4142};
static const uint16_t units_u4142_31[] = {
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142,
    0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142, 0x4142};
static const uint16_t units_mixed[] = {0x0041, 0x4142, 0x0042, 0x4143};
static const uint16_t units_embedded_nul[] = {0x4142, 0x0000, 0x4142};
static const uint16_t units_high_nul[] = {0x4142, 0x4200, 0x4142};
static const uint16_t units_ff8[] = {0xffff, 0xffff, 0xffff, 0xffff,
                                     0xffff, 0xffff, 0xffff, 0xffff};

static const TextCase text_cases[] = {
    {units_empty, 0, 0},
    {units_ascii1, 1, 1},
    {units_ascii3, 3, 1},
    {units_u0100, 1, 0},
    {units_u0100_ascii, 2, 0},
    {units_u4142, 1, 2},
    {units_odd3, 2, 3},
    {units_odd15, 8, 15},
    {units_odd17, 9, 17},
    {units_odd63, 32, 63},
    {units_u4142_8, 8, 16},
    {units_u4142_31, 31, 62},
    {units_mixed, 4, 1},
    {units_embedded_nul, 3, 2},
    {units_high_nul, 3, 2},
    {units_ff8, 8, 16},
};

static const int32_t align_values[] = {0, 1, 2, 3, -1, 0x7fffffff};
static const uint32_t float_bits[] = {
    0x00000000u, 0x80000000u, 0x3f800000u,
    0xc0200000u, 0x7fc00001u, 0x7f800000u,
};
static const uint8_t byte_values[] = {0, 1, 0x7f, 0x80, 0xff};

static bool same_call(const GenCall& a, const GenCall& b) {
    if (a.self != b.self || a.text != b.text || a.primary != b.primary ||
        a.alternate != b.alternate || a.h_align != b.h_align ||
        a.v_align != b.v_align || a.f1_bits != b.f1_bits || a.b1 != b.b1 ||
        a.f2_bits != b.f2_bits || a.b2 != b.b2) {
        return false;
    }
    if (a.position == 0 || b.position == 0) {
        return a.position == b.position;
    }
    return to_bits(a.position[0]) == to_bits(b.position[0]) &&
           to_bits(a.position[1]) == to_bits(b.position[1]);
}

static bool call_matches(const GenCall& c, Font* font, const uint16_t* text,
                         void* primary, void* alternate, const float* position,
                         int32_t h_align, int32_t v_align, uint32_t f1_bits,
                         uint8_t b1, uint32_t f2_bits, uint8_t b2) {
    return c.self == font && c.text == text && c.primary == primary &&
           c.alternate == alternate && c.position == position &&
           c.h_align == h_align && c.v_align == v_align &&
           c.f1_bits == f1_bits && c.b1 == b1 &&
           c.f2_bits == f2_bits && c.b2 == b2;
}

static Font font_object;

// Run one storage configuration and one settings variant. Returns 0 on success
// and a nonzero diagnostic code otherwise.
static int run_case(const TextCase& tc, unsigned capacity, bool heap,
                    unsigned variant, bool run_original) {
    TextBuffer source;
    fill_bytes(&source, sizeof(source), 0xcc);
    for (unsigned i = 0; i < 64; ++i) {
        source.units[i] = 0x4142;
    }
    for (unsigned i = 0; i < tc.count; ++i) {
        source.units[i] = tc.units[i];
    }
    source.units[tc.count] = 0;
    TextBuffer source_saved = source;

    const uint16_t* text = source.units;
    unsigned count = byte_length(reinterpret_cast<const unsigned char*>(text));
    if (count != tc.expected_bytes) {
        return 1;
    }
    if (count > capacity) {
        return 2; // test matrix bug: would enter the unrecovered growth path
    }

    Fixture a;
    Fixture b;
    fill_bytes(&a, sizeof(a), 0xa5);
    fill_bytes(&b, sizeof(b), 0xa5);

    HeapBuffer heap_a;
    HeapBuffer heap_b;
    fill_bytes(&heap_a, sizeof(heap_a), 0xa5);
    fill_bytes(&heap_b, sizeof(heap_b), 0xa5);
    for (unsigned i = 0; i < sizeof(heap_a.data); ++i) {
        unsigned char value = static_cast<unsigned char>(0x31 + ((i * 29 + variant) % 191));
        heap_a.data[i] = value;
        heap_b.data[i] = value;
    }

    const int32_t h_align = align_values[variant % 6];
    const int32_t v_align = align_values[(variant / 6) % 6];
    const uint32_t f1_bits = float_bits[(variant * 5 + 1) % 6];
    const uint32_t f2_bits = float_bits[(variant * 7 + 3) % 6];
    const uint8_t b1 = byte_values[variant % 5];
    const uint8_t b2 = byte_values[(variant * 3 + 2) % 5];
    const uint32_t pos0_bits = float_bits[(variant * 2 + 1) % 6];
    const uint32_t pos1_bits = float_bits[(variant * 3 + 4) % 6];
    out_width_bits = float_bits[variant % 6];
    out_height_bits = float_bits[(variant + 3) % 6];

    const unsigned old_length = capacity == 0 ? 0 : (variant * 7 + 3) % (capacity + 1);

    for (unsigned side = 0; side < 2; ++side) {
        UiItemText& item = side == 0 ? a.item : b.item;
        item.extent_x = from_bits(0xdeadbeefu);
        item.extent_y = from_bits(0xcafebabeu);
        item.position[0] = from_bits(pos0_bits);
        item.position[1] = from_bits(pos1_bits);
        item.primary_visual = reinterpret_cast<void*>(0x11111111u);
        item.alternate_visual = reinterpret_cast<void*>(0x22222222u);
        item.font = &font_object;
        item.h_align = h_align;
        item.v_align = v_align;
        item.field_1d8 = from_bits(f1_bits);
        item.field_1dc = b1;
        item.field_1de = b2;
        item.field_1e0 = from_bits(f2_bits);
        item.text.capacity = capacity;
        item.text.length = old_length;
        item.text_1ac.capacity = 15;
        item.text_1ac.length = 0;
        for (unsigned i = 0; i < 16; ++i) {
            item.text_1ac.storage.local[i] =
                static_cast<char>(0x71 + ((i * 11 + variant) % 137));
        }
        item.text_1ac.storage.local[0] = 0;
        if (heap) {
            item.text.storage.heap = reinterpret_cast<char*>(
                side == 0 ? heap_a.data : heap_b.data);
        }
        if (!heap) {
            for (unsigned i = 0; i < 16; ++i) {
                item.text.storage.local[i] =
                    static_cast<char>(0x51 + ((i * 17 + variant) % 173));
            }
            item.text.storage.local[old_length] = 0;
        } else {
            unsigned char* data = side == 0 ? heap_a.data : heap_b.data;
            data[old_length] = 0;
        }
    }

    // Independent expected storage bytes.
    unsigned char expected_storage[200];
    if (heap) {
        copy_bytes_range(expected_storage, heap_a.data, sizeof(expected_storage));
    } else {
        copy_bytes_range(expected_storage, a.item.text.storage.local, 16);
    }
    if (count != 0) {
        copy_bytes_range(expected_storage, text, count);
    }
    expected_storage[count] = 0;

    Fixture pre_a = a;

    oracle_calls = recovered_calls = assign_calls = 0;
    fs_bad = false;
    order_bad = false;
    active_item = &a.item;
    active_text = text;
    expected_assign_count = count;
    oracle_call = GenCall();
    recovered_call = GenCall();

    // Recovered implementation.
    a.item.set_text(text);
    active_item = 0;
    active_text = 0;
    if (recovered_calls != 1 || assign_calls != 1) {
        return 3;
    }
    if (!call_matches(recovered_call, &font_object, text,
                      reinterpret_cast<void*>(0x11111111u),
                      reinterpret_cast<void*>(0x22222222u), a.item.position,
                      h_align, v_align, f1_bits, b1, f2_bits, b2)) {
        return 4;
    }
    if (test_get_fs_head() != fs_head || fs_bad || order_bad) {
        return 5;
    }
    if (to_bits(a.item.extent_x) != out_width_bits ||
        to_bits(a.item.extent_y) != out_height_bits) {
        return 6;
    }

    // Original implementation, only when the test double is mapped at 0x455520.
    if (run_original) {
        original_ui_item_text_setter(&b.item, text);
        if (oracle_calls != 1 || recovered_calls != 1 || assign_calls != 1) {
            return 7;
        }
        if (!call_matches(oracle_call, &font_object, text,
                          reinterpret_cast<void*>(0x11111111u),
                          reinterpret_cast<void*>(0x22222222u), b.item.position,
                          h_align, v_align, f1_bits, b1, f2_bits, b2)) {
            return 8;
        }
        if (test_get_fs_head() != fs_head || fs_bad) {
            return 9;
        }
        if (!same_call(recovered_call, oracle_call)) {
            return 10;
        }
        if (to_bits(b.item.extent_x) != out_width_bits ||
            to_bits(b.item.extent_y) != out_height_bits) {
            return 11;
        }
    }

    // Expected complete object state.
    Fixture expected = pre_a;
    expected.item.extent_x = from_bits(out_width_bits);
    expected.item.extent_y = from_bits(out_height_bits);
    expected.item.text.length = count;
    if (heap) {
        expected.item.text.storage.heap = pre_a.item.text.storage.heap;
    } else {
        copy_bytes_range(expected.item.text.storage.local, expected_storage, 16);
    }

    if (!equal_bytes(&a, &expected, sizeof(a))) {
        return 12;
    }
    if (run_original) {
        Fixture adjusted_b = b;
        if (heap) {
            adjusted_b.item.text.storage.heap = a.item.text.storage.heap;
        }
        if (!equal_bytes(&adjusted_b, &expected, sizeof(adjusted_b))) {
            return 13;
        }
        if (!equal_bytes(&a, &adjusted_b, sizeof(a))) {
            return 14;
        }
    }

    if (heap) {
        if (!equal_bytes(heap_a.data, expected_storage, sizeof(heap_a.data))) {
            return 15;
        }
        if (run_original &&
            !equal_bytes(heap_b.data, expected_storage, sizeof(heap_b.data))) {
            return 16;
        }
        if (heap_a.before != 0xa5a5a5a5u || heap_a.after != 0xa5a5a5a5u) {
            return 17;
        }
        if (heap_b.before != 0xa5a5a5a5u || heap_b.after != 0xa5a5a5a5u) {
            return 18;
        }
    }

    if (!equal_bytes(&source, &source_saved, sizeof(source))) {
        return 19;
    }
    if (a.item.text.capacity != capacity || b.item.text.capacity != capacity) {
        return 20;
    }
    return 0;
}

static unsigned append_capacity(unsigned* list, unsigned n, unsigned value) {
    for (unsigned i = 0; i < n; ++i) {
        if (list[i] == value) {
            return n;
        }
    }
    list[n] = value;
    return n + 1;
}

extern "C" int test_main() {
    static uint32_t tls[64];
    fill_bytes(tls, sizeof(tls), 0);
    tls[0] = 0x13579bdfu;
    if (test_install_fs(tls) != 0) {
        return 30;
    }
    if (test_get_fs_head() != tls[0]) {
        return 31;
    }
    fs_head = tls[0];
    fs_bad = false;

    const bool oracle_mapped =
        reinterpret_cast<uintptr_t>(&oracle_genvis) == 0x455520u;
    const bool accepted_mapped =
        reinterpret_cast<uintptr_t>(&original_ui_item_text_setter) == 0x450930u &&
        reinterpret_cast<uintptr_t>(&original_narrow_assign_range) == 0x416520u;
    const bool run_original = oracle_mapped && accepted_mapped;

    for (unsigned t = 0; t < sizeof(text_cases) / sizeof(text_cases[0]); ++t) {
        const TextCase& tc = text_cases[t];
        unsigned capacities[10];
        unsigned capacity_count = 0;
        if (tc.expected_bytes <= 15) {
            capacity_count = append_capacity(capacities, capacity_count, 15);
        }
        const unsigned fixed[] = {16, 31, 32, 63};
        for (unsigned i = 0; i < 4; ++i) {
            if (tc.expected_bytes <= fixed[i]) {
                capacity_count = append_capacity(capacities, capacity_count, fixed[i]);
            }
        }
        if (tc.expected_bytes >= 16) {
            capacity_count = append_capacity(capacities, capacity_count,
                                             tc.expected_bytes);
        }
        if (tc.expected_bytes + 1 >= 16 && tc.expected_bytes + 1 <= 63) {
            capacity_count = append_capacity(capacities, capacity_count,
                                             tc.expected_bytes + 1);
        }

        for (unsigned c = 0; c < capacity_count; ++c) {
            const unsigned capacity = capacities[c];
            const bool heap = capacity >= 16;
            for (unsigned variant = 0; variant < 24; ++variant) {
                int result = run_case(tc, capacity, heap, variant, run_original);
                if (result != 0) {
                    return 100 + result;
                }
            }
        }
    }

    if (run_original) {
        const char message[] =
            "PASS: ui-item-text-setter original differential with mapped layout double\n";
        test_write(message, sizeof(message) - 1);
    } else {
        const char message[] =
            "PASS: ui-item-text-setter recovered checks; LIMIT: original needs .oracle_genvis=0x455520\n";
        test_write(message, sizeof(message) - 1);
    }
    return 0;
}

extern "C" void* memcpy(void* destination, const void* source, unsigned count) {
    return copy_bytes(destination, source, count);
}

extern "C" void* memset(void* destination, int value, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = static_cast<unsigned char>(value);
    }
    return destination;
}
