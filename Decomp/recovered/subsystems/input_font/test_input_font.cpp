#include "input_font.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace rr::recovered;
using namespace rr::recovered::input_font;

std::uint32_t float_bits(float v) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

float float_from_bits(std::uint32_t bits) {
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

void test_get_input_pointer() {
    InputPointer input{};
    std::memset(static_cast<void*>(&input), 0x5a, sizeof(input));
    input.pointer_words[0] = 0x12345678u;
    input.pointer_words[1] = 0x9abcdef0u;
    input.suppress_pointer = 0u;

    assert(get_input_pointer(input, nullptr) == nullptr);

    std::uint32_t buf[4] = {0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u};
    std::uint32_t* ret = get_input_pointer(input, &buf[1]);
    assert(ret == &buf[1]);
    assert(buf[0] == 0x11111111u);
    assert(buf[1] == 0x12345678u);
    assert(buf[2] == 0x9abcdef0u);
    assert(buf[3] == 0x44444444u);
    assert(input.unknown_000[0] == 0x5au);
    assert(input.unknown_244[1] == 0x5au);

    // Nonzero suppress_pointer values (1, 0x80, 0xff) all zero output.
    for (std::uint8_t flag : {std::uint8_t{1}, std::uint8_t{0x80}, std::uint8_t{0xff}}) {
        input.suppress_pointer = flag;
        buf[1] = 0xaaaaaaaaU;
        buf[2] = 0xbbbbbbbbU;
        ret = get_input_pointer(input, &buf[1]);
        assert(ret == &buf[1]);
        assert(buf[1] == 0u);
        assert(buf[2] == 0u);
    }

    // Overlapping output == input.pointer_words.
    input.suppress_pointer = 0u;
    assert(get_input_pointer(input, input.pointer_words) == input.pointer_words);
    assert(input.pointer_words[0] == 0x12345678u);
    assert(input.pointer_words[1] == 0x9abcdef0u);

    input.suppress_pointer = 1u;
    assert(get_input_pointer(input, input.pointer_words) == input.pointer_words);
    assert(input.pointer_words[0] == 0u);
    assert(input.pointer_words[1] == 0u);
}

void test_deactivate_input() {
    struct DeactivateEnv {
        InputState* state = nullptr;
        std::vector<std::string> events;
        std::int32_t enabled_arg = -1;
        std::uint8_t active_at_xinput = 0xffu;
        std::uint32_t field0_at_xinput = 0u;
        std::uint8_t byte0_at_xinput = 0u;
        std::uint32_t field8_at_clear = 0xffffffffu;
    } env{};

    InputDeactivateHooks hooks{};
    hooks.xinput_enable = [](std::int32_t enabled, void* user_data) {
        auto* e = static_cast<DeactivateEnv*>(user_data);
        e->events.push_back("xinput");
        e->enabled_arg = enabled;
        e->active_at_xinput = e->state->active;
        e->field0_at_xinput = e->state->fields_18_38[0];
        e->byte0_at_xinput = e->state->input_bytes[0];
    };
    hooks.clear_bytes = [](void* dst, int value, std::size_t bytes, void* user_data) {
        auto* e = static_cast<DeactivateEnv*>(user_data);
        e->events.push_back("clear");
        assert(dst == e->state->input_bytes);
        assert(value == 0);
        assert(bytes == 0x100u);
        e->field8_at_clear = e->state->fields_18_38[8];
        std::memset(dst, value, bytes);
    };
    hooks.user_data = &env;

    InputState state{};
    std::memset(static_cast<void*>(&state), 0xa5, sizeof(state));
    for (std::size_t i = 0; i < 9; ++i) {
        state.fields_18_38[i] = static_cast<std::uint32_t>(0x1000u + i);
    }
    state.active = 1u;
    env.state = &state;

    deactivate_input(state, hooks);
    assert((env.events == std::vector<std::string>{"xinput", "clear"}));
    assert(env.enabled_arg == 0);
    assert(env.active_at_xinput == 0u);
    assert(env.field0_at_xinput == 0x1000u);
    assert(env.byte0_at_xinput == 0xa5u);
    assert(env.field8_at_clear == 0u);

    assert(state.active == 0u);
    for (std::uint32_t v : state.fields_18_38) {
        assert(v == 0u);
    }
    for (std::uint8_t b : state.input_bytes) {
        assert(b == 0u);
    }
    for (std::uint8_t b : state.unknown_00) {
        assert(b == 0xa5u);
    }
    for (std::uint8_t b : state.unknown_3c) {
        assert(b == 0xa5u);
    }

    // Default hooks fallback clears via std::memset.
    state.active = 0xffu;
    state.fields_18_38[6] = 42u;
    state.input_bytes[0xff] = 0x77u;
    deactivate_input(state);
    assert(state.active == 0u);
    assert(state.fields_18_38[6] == 0u);
    assert(state.input_bytes[0xff] == 0u);
    assert(state.unknown_3c[0] == 0xa5u);
}

void test_controller_indexed_float_get() {
    ControllerFloatState state{};
    std::memset(state.unknown_00, 0x3c, sizeof(state.unknown_00));
    state.values[0] = 1.25f;
    state.values[1] = -0.0f;
    state.values[7] = float_from_bits(0x00000001u); // smallest positive subnormal
    state.values[15] = -99.5f;
    state.values[ControllerFloatState::kSlotCount - 1] = float_from_bits(0x7fc01234u); // qNaN payload

    assert(float_bits(get_controller_indexed_float(state, 0u)) == float_bits(1.25f));
    assert(float_bits(get_controller_indexed_float(state, 1u)) == 0x80000000u);
    assert(float_bits(get_controller_indexed_float(state, 7u)) == 0x00000001u);
    assert(float_bits(get_controller_indexed_float(state, 15u)) == float_bits(-99.5f));
    assert(float_bits(get_controller_indexed_float(state, ControllerFloatState::kSlotCount - 1)) ==
           0x7fc01234u);

    // Out-of-bounds indices return 0.0f safely.
    assert(float_bits(get_controller_indexed_float(state, ControllerFloatState::kSlotCount)) == 0u);
    assert(float_bits(get_controller_indexed_float(state, 0xffffffffu)) == 0u);
    assert(state.unknown_00[0] == 0x3cu);
}

FontGlyph make_glyph(std::uint16_t code, float advance, std::uint8_t tag = 0u) {
    FontGlyph g{};
    g.code = code;
    g.advance = advance;
    g.unknown_02[0] = tag;
    return g;
}

void test_font_lookup_and_utf16_advance() {
    FontGlyph third_glyphs[1] = {make_glyph(u'Z', 99.0f)};
    FontGlyph third_fallback = make_glyph(u'?', 77.0f);
    Font third{};
    third.begin = third_glyphs;
    third.end = third_glyphs + 1;
    third.fallback = &third_fallback;

    FontGlyph alt_glyphs[3] = {
        make_glyph(u'B', 11.5f),
        make_glyph(u'C', 12.25f),
        make_glyph(0xd83du, 6.0f),
    };
    FontGlyph alt_fallback = make_glyph(u'?', 55.0f);
    Font alt{};
    alt.begin = alt_glyphs;
    alt.end = alt_glyphs + 3;
    alt.fallback = &alt_fallback;
    alt.alternate = &third; // must NOT be consulted by primary!

    FontGlyph primary_glyphs[4] = {
        make_glyph(u'A', 4.5f, 0x11u),
        make_glyph(u'A', 999.0f, 0x22u), // duplicate: first wins
        make_glyph(10u, 888.0f),         // LF in table must be overridden by line_break
        make_glyph(u'D', 5.0f, 0x33u),
    };
    FontGlyph primary_fallback = make_glyph(u'?', 3.25f);
    Font font{};
    font.begin = primary_glyphs;
    font.end = primary_glyphs + 4;
    font.fallback = &primary_fallback;
    font.line_break = make_glyph(10u, 1.5f);
    font.alternate = &alt;

    // 1. Primary hit (duplicate returns first record).
    std::uint8_t used_alt = 0xfeu;
    assert(lookup_font_glyph(font, u'A', &used_alt) == &primary_glyphs[0]);
    assert(used_alt == 0u);

    // 2. CR and LF return &line_break and clear used_secondary.
    used_alt = 0xfeu;
    assert(lookup_font_glyph(font, 13u, &used_alt) == &font.line_break);
    assert(used_alt == 0u);
    used_alt = 0xfeu;
    assert(lookup_font_glyph(font, 10u, &used_alt) == &font.line_break);
    assert(used_alt == 0u);

    // 3. Alternate hit when used_secondary != nullptr, fallback when nullptr.
    assert(lookup_font_glyph(font, u'B', &used_alt) == &alt_glyphs[0]);
    assert(used_alt == 1u);
    assert(lookup_font_glyph(font, u'B', nullptr) == &primary_fallback);

    // 4. Third-level alternate and alternate's fallback are NOT used.
    used_alt = 0xfeu;
    assert(lookup_font_glyph(font, u'Z', &used_alt) == &primary_fallback);
    assert(used_alt == 0u);

    // 5. Output flag aliased to a glyph byte is cleared at entry before search.
    primary_glyphs[3].unknown_02[0] = 0x7fu;
    assert(lookup_font_glyph(font, u'B', &primary_glyphs[3].unknown_02[0]) == &alt_glyphs[0]);
    assert(primary_glyphs[3].unknown_02[0] == 1u);
    primary_glyphs[3].unknown_02[0] = 0x7fu;
    assert(lookup_font_glyph(font, 13u, &primary_glyphs[3].unknown_02[0]) == &font.line_break);
    assert(primary_glyphs[3].unknown_02[0] == 0u);

    // 6. Empty range and null alternate.
    Font empty_font{};
    empty_font.fallback = &primary_fallback;
    empty_font.line_break = make_glyph(10u, 2.0f);
    used_alt = 0xfeu;
    assert(lookup_font_glyph(empty_font, u'A', &used_alt) == &primary_fallback);
    assert(used_alt == 0u);

    // 7. measure_utf16_advance: null, empty, mixed hits/CR/LF/surrogates/misses.
    assert(measure_utf16_advance(font, static_cast<const std::uint16_t*>(nullptr)) == 0.0f);
    assert(measure_utf16_advance(font, WideStringView{nullptr, 4u}) == 0.0f);
    const std::uint16_t empty_str[] = {0u};
    assert(measure_utf16_advance(font, empty_str) == 0.0f);
    assert(measure_utf16_advance(font, WideStringView{u"", 0u}) == 0.0f);

    // "A B\r\n<0xd83d>Z": 4.5 + 11.5 + 1.5 + 1.5 + 6.0 + 3.25 = 28.25
    const std::uint16_t sample_u16[] = {'A', 'B', 13u, 10u, 0xd83du, 'Z', 0u};
    assert(measure_utf16_advance(font, sample_u16) == 28.25f);

    const char16_t sample_c16[] = {u'A', u'B', 13, 10, u'\xd83d', u'Z'};
    assert(measure_utf16_advance(font, WideStringView{sample_c16, 6u}) == 28.25f);

    // Without alternate, 'B' falls back to primary_fallback (3.25).
    font.alternate = nullptr;
    const char16_t no_alt_text[] = {u'A', u'B'};
    assert(measure_utf16_advance(font, WideStringView{no_alt_text, 2u}) == 7.75f);
}

void test_unicode_scalar_cp1252_map() {
    struct MappingCase {
        std::uint32_t scalar;
        std::uint32_t expected;
    };
    const MappingCase kSpecial[27] = {
        {0x20ac, 0x80u}, {0x201a, 0x82u}, {0x0192, 0x83u}, {0x201e, 0x84u},
        {0x2026, 0x85u}, {0x2020, 0x86u}, {0x2021, 0x87u}, {0x02c6, 0x88u},
        {0x2030, 0x89u}, {0x0160, 0x8au}, {0x2039, 0x8bu}, {0x0152, 0x8cu},
        {0x017d, 0x8eu}, {0x2018, 0x91u}, {0x2019, 0x92u}, {0x201c, 0x93u},
        {0x201d, 0x94u}, {0x2022, 0x95u}, {0x2013, 0x96u}, {0x2014, 0x97u},
        {0x02dc, 0x98u}, {0x2122, 0x99u}, {0x0161, 0x9au}, {0x203a, 0x9bu},
        {0x0153, 0x9cu}, {0x017e, 0x9eu}, {0x0178, 0x9fu},
    };

    for (std::uint32_t cp = 0u; cp <= 0xffffu; ++cp) {
        std::uint32_t expected = cp;
        for (const auto& entry : kSpecial) {
            if (entry.scalar == cp) {
                expected = entry.expected;
                break;
            }
        }
        assert(unicode_scalar_cp1252_map(cp) == expected);
    }

    // Undefined CP1252 positions, surrogates, supplementary, and out-of-range scalars pass through.
    for (std::uint32_t scalar : {0x81u, 0x8du, 0x8fu, 0x90u, 0x9du, 0xd800u, 0xdfffu,
                                 0x10000u, 0x10ffffu, 0x110000u, 0x80000000u, 0xffffffffu}) {
        assert(unicode_scalar_cp1252_map(scalar) == scalar);
    }
}

} // namespace

int main() {
    test_get_input_pointer();
    test_deactivate_input();
    test_controller_indexed_float_get();
    test_font_lookup_and_utf16_advance();
    test_unicode_scalar_cp1252_map();
    std::printf("PASS: test-input-font\n");
    return 0;
}
