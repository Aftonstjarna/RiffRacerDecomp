#include "input_font.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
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

void test_update_controller_state() {
    struct ControllerEnv {
        std::vector<std::uint32_t> poll_indices;
        std::vector<std::uint32_t> poll_results;
        std::vector<XInputState> poll_states;
        std::size_t poll_cursor = 0;

        struct VibCall {
            std::uint32_t index;
            std::uint16_t left;
            std::uint16_t right;
        };
        std::vector<VibCall> vib_calls;
    } env{};

    ControllerUpdateHooks hooks{};
    hooks.xinput_get_state = [](std::uint32_t index, XInputState* out, void* ud) -> std::uint32_t {
        auto* e = static_cast<ControllerEnv*>(ud);
        e->poll_indices.push_back(index);
        if (e->poll_cursor < e->poll_results.size()) {
            const std::size_t i = e->poll_cursor++;
            *out = e->poll_states[i];
            return e->poll_results[i];
        }
        return kXInputDeviceNotConnected;
    };
    hooks.xinput_set_state = [](std::uint32_t index,
                                const XInputVibration* vib,
                                void* ud) -> std::uint32_t {
        auto* e = static_cast<ControllerEnv*>(ud);
        e->vib_calls.push_back({index, vib->left_motor_speed, vib->right_motor_speed});
        return 0u;
    };
    hooks.user_data = &env;

    InputBackingState backing{};
    ControllerState state{};
    state.backing = &backing;
    state.controller_index = 0u;
    state.field_20 = 0x12345678u;
    state.current_buttons = 0x1000u;

    // 1. Retry loop: fails twice with dirty payload, succeeds on attempt 3.
    XInputState dirty{};
    dirty.packet_number = 99u;
    dirty.buttons = 0xffffu;
    XInputState good{};
    good.packet_number = 1u;
    good.buttons = 0x1000u | 0x4000u | 0x0010u | 0x0001u | 0x0080u | 0x0100u; // 0x0100 ignored
    good.thumb_lx = 32767;
    good.thumb_ly = -32768;
    good.thumb_rx = 8689;  // exact right deadzone -> 0
    good.thumb_ry = -8690; // (-8690 + 8689 + 1) / 24078 == 0.0f
    good.left_trigger = 1u;
    good.right_trigger = 255u;

    env.poll_results = {kXInputDeviceNotConnected, 5u, 0u};
    env.poll_states = {dirty, dirty, good};
    state.vibration_timer = 1.0f;
    state.vibration_dirty = 1u;
    state.left_motor_speed = 0x1111u;
    state.right_motor_speed = 0x2222u;

    update_controller_state(state, 0.25f, hooks);
    assert(env.poll_indices.size() == 3u);
    assert(state.previous_buttons == 0x1000u);
    assert(state.prev_field_20 == 0x12345678u);
    assert(state.connected == 1u);
    assert(state.last_packet_number == 1u);
    assert(state.current_buttons == good.buttons);
    assert(state.vibration_dirty == 0u);
    assert(state.vibration_timer == 0.75f);
    assert(env.vib_calls.size() == 1u);
    assert(env.vib_calls[0].index == 0u && env.vib_calls[0].left == 0x1111u &&
           env.vib_calls[0].right == 0x2222u);
    assert(float_bits(state.left_stick_x) == float_bits(1.0f));
    assert(float_bits(state.left_stick_y) == float_bits(-1.0f));
    assert(float_bits(state.right_stick_x) == float_bits(0.0f));
    assert(float_bits(state.right_stick_y) == float_bits(0.0f));
    assert(float_bits(state.left_trigger) == float_bits((129.0f - 30.0f) / 32737.0f));
    assert(float_bits(state.right_trigger) == float_bits(1.0f));
    // Remapped buttons: A(0x1) | X(0x4) | START(0x10) | DPAD_UP(0x40) | RTHUMB(0x400)
    assert(backing.buttons == (0x001u | 0x004u | 0x010u | 0x040u | 0x400u));
    assert(float_bits(backing.left_stick_x) == float_bits(state.left_stick_x));
    assert(float_bits(backing.left_stick_y) == float_bits(state.left_stick_y));
    assert(float_bits(backing.right_stick_x) == float_bits(state.right_stick_x));
    assert(float_bits(backing.right_stick_y) == float_bits(state.right_stick_y));
    assert(float_bits(backing.left_trigger) == float_bits(state.left_trigger));
    assert(float_bits(backing.right_trigger) == float_bits(state.right_trigger));

    // 2. Unchanged nonzero packet skips decoding; vibration_dirty==0 skips XInputSetState.
    XInputState same_pkt{};
    same_pkt.packet_number = 1u;
    same_pkt.buttons = 0x2000u;
    same_pkt.thumb_lx = 0;
    env.poll_indices.clear();
    env.poll_results = {0u};
    env.poll_states = {same_pkt};
    env.poll_cursor = 0u;
    env.vib_calls.clear();

    update_controller_state(state, 0.25f, hooks);
    assert(env.poll_indices.size() == 1u);
    assert(env.vib_calls.empty());
    assert(state.vibration_timer == 0.5f);
    assert(state.current_buttons == good.buttons); // unchanged!
    assert(float_bits(state.left_stick_x) == float_bits(1.0f));

    // 3. Vibration expiry (timer <= 0.0f) zeroes motors, sends (0, 0), and leaves timer 0.0f.
    state.vibration_timer = 0.0f;
    env.poll_results = {0u};
    env.poll_states = {same_pkt};
    env.poll_cursor = 0u;
    update_controller_state(state, 0.5f, hooks);
    assert(env.vib_calls.size() == 1u);
    assert(env.vib_calls[0].left == 0u && env.vib_calls[0].right == 0u);
    assert(state.left_motor_speed == 0u && state.right_motor_speed == 0u);
    assert(state.vibration_timer == 0.0f);
    assert(state.vibration_dirty == 0u);

    // 4. NaN vibration_timer neither resets motors nor decrements timer.
    state.left_motor_speed = 0x5555u;
    state.right_motor_speed = 0x6666u;
    state.vibration_timer = float_from_bits(0x7fc00001u);
    env.vib_calls.clear();
    env.poll_results = {0u};
    env.poll_states = {same_pkt};
    env.poll_cursor = 0u;
    update_controller_state(state, 0.25f, hooks);
    assert(env.vib_calls.empty());
    assert(state.left_motor_speed == 0x5555u && state.right_motor_speed == 0x6666u);
    assert(float_bits(state.vibration_timer) == 0x7fc00001u);

    // 5. All 4 polls fail -> connected-to-disconnected transition zeroes buttons and 6 axes.
    state.vibration_timer = 1.0f;
    state.vibration_dirty = 1u;
    env.poll_indices.clear();
    env.poll_results = {1u, 2u, 3u, 4u};
    env.poll_states = {dirty, dirty, dirty, dirty};
    env.poll_cursor = 0u;
    env.vib_calls.clear();
    update_controller_state(state, 0.25f, hooks);
    assert(env.poll_indices.size() == 4u);
    assert(state.connected == 0u);
    assert(env.vib_calls.empty()); // not connected -> no XInputSetState
    assert(state.vibration_dirty == 0u);
    assert(state.vibration_timer == 0.75f);
    assert(state.current_buttons == 0u);
    assert(state.left_stick_x == 0.0f && state.left_stick_y == 0.0f);
    assert(state.right_stick_x == 0.0f && state.right_stick_y == 0.0f);
    assert(state.left_trigger == 0.0f && state.right_trigger == 0.0f);
    assert(backing.buttons == 0u && backing.right_trigger == 0.0f);

    // 6. Already disconnected does NOT clear pre-existing buttons/axes; nonzero index never polls.
    state.controller_index = 1u;
    state.connected = 0u;
    state.current_buttons = 0x2000u; // B -> 0x2
    state.left_stick_x = 0.5f;
    env.poll_indices.clear();
    update_controller_state(state, 0.0f, hooks);
    assert(env.poll_indices.empty());
    assert(state.connected == 0u);
    assert(state.current_buttons == 0x2000u);
    assert(state.left_stick_x == 0.5f);
    assert(backing.buttons == 0x002u);
    assert(backing.left_stick_x == 0.5f);

    // 7. Disabled flag forces disconnect even when index-0 poll succeeds.
    state.controller_index = 0u;
    state.connected = 1u;
    state.disabled = 1u;
    env.poll_results = {0u};
    env.poll_states = {good};
    env.poll_cursor = 0u;
    update_controller_state(state, 0.0f, hooks);
    assert(state.connected == 0u);
    assert(state.current_buttons == 0u);
    assert(state.left_stick_x == 0.0f);

    // 8. Packet 0 -> 0 still decodes, exhaustive 256-value trigger check, stick boundaries,
    // and full 11-bit button mapping verification.
    state.disabled = 0u;
    state.last_packet_number = 0u;
    for (std::uint32_t t = 0u; t < 256u; ++t) {
        XInputState pkt{};
        pkt.packet_number = 0u;
        pkt.left_trigger = static_cast<std::uint8_t>(t);
        pkt.right_trigger = static_cast<std::uint8_t>(255u - t);
        env.poll_results = {0u};
        env.poll_states = {pkt};
        env.poll_cursor = 0u;
        update_controller_state(state, 0.0f, hooks);

        auto expected_trigger = [](std::uint32_t raw) -> float {
            const float scaled = static_cast<float>(raw) * 129.0f;
            if (scaled <= 30.0f) {
                return 0.0f;
            }
            const float v = (scaled - 30.0f) / 32737.0f;
            return (v >= 1.0f) ? 1.0f : v;
        };
        assert(float_bits(state.left_trigger) == float_bits(expected_trigger(t)));
        assert(float_bits(state.right_trigger) == float_bits(expected_trigger(255u - t)));
    }

    // Stick deadzone +/-1 boundary checks.
    XInputState stick_pkt{};
    stick_pkt.packet_number = 0u;
    stick_pkt.thumb_lx = 7850;
    stick_pkt.thumb_ly = -7851;
    stick_pkt.thumb_rx = 8690;
    stick_pkt.thumb_ry = -8691;
    env.poll_results = {0u};
    env.poll_states = {stick_pkt};
    env.poll_cursor = 0u;
    update_controller_state(state, 0.0f, hooks);
    assert(float_bits(state.left_stick_x) == float_bits(1.0f / 24918.0f));
    assert(float_bits(state.left_stick_y) == float_bits(-1.0f / 24918.0f));
    assert(float_bits(state.right_stick_x) == float_bits(1.0f / 24078.0f));
    assert(float_bits(state.right_stick_y) == float_bits(-1.0f / 24078.0f));

    // All 11 individual button mappings.
    const std::pair<std::uint16_t, std::uint32_t> kButtonMap[] = {
        {0x1000u, 0x001u}, {0x2000u, 0x002u}, {0x4000u, 0x004u}, {0x8000u, 0x008u},
        {0x0010u, 0x010u}, {0x0020u, 0x020u}, {0x0001u, 0x040u}, {0x0002u, 0x080u},
        {0x0004u, 0x100u}, {0x0008u, 0x200u}, {0x0080u, 0x400u},
    };
    for (const auto& entry : kButtonMap) {
        XInputState bp{};
        bp.packet_number = 0u;
        bp.buttons = entry.first;
        env.poll_results = {0u};
        env.poll_states = {bp};
        env.poll_cursor = 0u;
        update_controller_state(state, 0.0f, hooks);
        assert(backing.buttons == entry.second);
    }
    // Unmapped bits produce 0.
    XInputState unmapped{};
    unmapped.packet_number = 0u;
    unmapped.buttons = 0x0040u | 0x0100u | 0x0200u | 0x0400u | 0x0800u;
    env.poll_results = {0u};
    env.poll_states = {unmapped};
    env.poll_cursor = 0u;
    update_controller_state(state, 0.0f, hooks);
    assert(backing.buttons == 0u);
}

void test_update_input_pointer() {
    struct PointerEnv {
        std::vector<std::string> events;
        ScreenPoint cursor_screen{};
        std::int32_t client_offset_x = 100;
        std::int32_t client_offset_y = 50;
        float viewport_w = 1280.0f;
        float viewport_h = 720.0f;
        std::uint32_t viewport_mode_arg = 0xffffffffu;
        std::uintptr_t last_hwnd = 0u;
        ScreenPoint set_cursor_arg{};
        std::uint32_t base_buttons = 0u;
    } env{};

    InputPointerUpdateHooks hooks{};
    hooks.get_cursor_pos = [](ScreenPoint* pt, void* ud) {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("get_cursor_pos");
        *pt = e->cursor_screen;
    };
    hooks.screen_to_client = [](std::uintptr_t hwnd, ScreenPoint* pt, void* ud) {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("screen_to_client");
        e->last_hwnd = hwnd;
        pt->x -= e->client_offset_x;
        pt->y -= e->client_offset_y;
    };
    hooks.get_viewport_size = [](float* w, float* h, std::uint32_t mode, void* ud) {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("get_viewport_size");
        e->viewport_mode_arg = mode;
        *w = e->viewport_w;
        *h = e->viewport_h;
    };
    hooks.client_to_screen = [](std::uintptr_t hwnd, ScreenPoint* pt, void* ud) {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("client_to_screen");
        e->last_hwnd = hwnd;
        pt->x += e->client_offset_x;
        pt->y += e->client_offset_y;
    };
    hooks.set_cursor_pos = [](std::int32_t x, std::int32_t y, void* ud) {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("set_cursor_pos");
        e->set_cursor_arg = {x, y};
    };
    hooks.read_backing_buttons = [](InputBackingState* backing, void* ud) -> std::uint32_t {
        auto* e = static_cast<PointerEnv*>(ud);
        e->events.push_back("read_backing_buttons");
        (void)backing;
        return e->base_buttons;
    };
    hooks.user_data = &env;

    InputBackingState backing{};
    InputState input_state{};
    InputWindowContext window{};
    window.hwnd = 0x12345u;
    window.viewport_origin_x = 10;
    window.viewport_origin_y = 20;

    InputPointerDevice device{};
    device.backing = &backing;
    device.device_index = 0u;
    for (std::uint32_t i = 0u; i < InputPointerDevice::kKeyBindingCount; ++i) {
        device.key_bindings[i] = 0x41u + i; // 'A'..'K'
    }

    // Seed prior state to verify snapshot rotation.
    device.current_keys[0x41] = 1u;
    device.current_mouse_buttons[0] = 7u;
    input_state.input_bytes[0x42] = 1u; // bit 1 -> 0x002
    input_state.input_bytes[0x4b] = 1u; // bit 10 -> 0x400
    input_state.fields_18_38[0] = 11u;
    input_state.fields_18_38[4] = 55u;
    input_state.fields_18_38[5] = 120u; // wheel_x
    input_state.fields_18_38[6] = 240u; // wheel_y
    input_state.fields_18_38[7] = 999u; // untouched
    input_state.active = 0u;
    env.base_buttons = 0x800u;

    // 1. Inactive mode: resets pointer to (-1, -1), skips cursor/viewport hooks, still ORs keys.
    update_input_pointer(device, input_state, nullptr, hooks);
    assert((env.events == std::vector<std::string>{"read_backing_buttons"}));
    assert(device.is_primary == 1u);
    assert(device.previous_keys[0x41] == 1u && device.current_keys[0x41] == 0u);
    assert(device.current_keys[0x42] == 1u);
    assert(device.previous_mouse_buttons[0] == 7u && device.current_mouse_buttons[0] == 11u);
    assert(device.current_mouse_buttons[4] == 55u);
    assert(device.wheel_x == 120u && device.wheel_y == 240u);
    assert(input_state.fields_18_38[5] == 0u && input_state.fields_18_38[6] == 0u);
    assert(input_state.fields_18_38[7] == 999u);
    assert(device.pointer_moved == 0u && device.pointer_in_bounds == 0u);
    assert(float_bits(device.pointer_x) == float_bits(-1.0f));
    assert(float_bits(device.pointer_y) == float_bits(-1.0f));
    assert(backing.buttons == (0x800u | 0x002u | 0x400u));

    // 2. Active absolute mode (in bounds, moved then stationary).
    input_state.active = 1u;
    device.device_index = 2u; // non-primary
    env.cursor_screen = {100 + 10 + 300, 50 + 20 + 200}; // client (310, 220) -> viewport (300, 200)
    env.events.clear();
    update_input_pointer(device, input_state, &window, hooks);
    assert((env.events == std::vector<std::string>{
                              "get_cursor_pos", "screen_to_client", "get_viewport_size",
                              "read_backing_buttons"}));
    assert(device.is_primary == 0u);
    assert(env.last_hwnd == 0x12345u);
    assert(env.viewport_mode_arg == 0u);
    assert(device.pointer_x == 300.0f && device.pointer_y == 200.0f);
    assert(device.pointer_in_bounds == 1u);
    assert(device.pointer_moved == 1u);

    // Same cursor position -> pointer_moved == 0.
    env.events.clear();
    update_input_pointer(device, input_state, &window, hooks);
    assert(device.pointer_x == 300.0f && device.pointer_y == 200.0f);
    assert(device.pointer_in_bounds == 1u);
    assert(device.pointer_moved == 0u);

    // Out-of-bounds exact boundary: x == viewport_width is OOB (strict width > x).
    env.cursor_screen = {100 + 10 + 1280, 50 + 20 + 0};
    update_input_pointer(device, input_state, &window, hooks);
    assert(device.pointer_x == 1280.0f && device.pointer_y == 0.0f);
    assert(device.pointer_in_bounds == 0u);
    assert(device.pointer_moved == 1u);

    // 3. Relative mode with odd viewport dimensions: checks trunc(half) for SetCursorPos
    //    versus float half subtraction for pointer_x/y.
    device.relative_mode = 1u;
    device.normalize_to_720p = 0u;
    env.viewport_w = 1281.0f;
    env.viewport_h = 721.0f;
    env.cursor_screen = {100 + 10 + 650, 50 + 20 + 350};
    env.events.clear();
    update_input_pointer(device, input_state, &window, hooks);
    assert((env.events == std::vector<std::string>{
                              "get_cursor_pos", "screen_to_client", "get_viewport_size",
                              "client_to_screen", "set_cursor_pos", "read_backing_buttons"}));
    assert(device.pointer_in_bounds == 1u);
    // trunc(640.5) = 640, + origin_x(10) + client_offset_x(100) = 750
    // trunc(360.5) = 360, + origin_y(20) + client_offset_y(50)  = 430
    assert(env.set_cursor_arg.x == 750 && env.set_cursor_arg.y == 430);
    assert(device.pointer_x == 650.0f - 640.5f);
    assert(device.pointer_y == 350.0f - 360.5f);

    // 4. Relative + 720p normalization mode on 1920x1080 viewport (scale 1.5x).
    device.relative_mode = 1u;
    device.normalize_to_720p = 1u;
    env.viewport_w = 1920.0f;
    env.viewport_h = 1080.0f;
    // Viewport center is (960, 540); cursor at (975, 510) -> delta (+15, -30) -> normalized (+10, -20).
    env.cursor_screen = {100 + 10 + 975, 50 + 20 + 510};
    update_input_pointer(device, input_state, &window, hooks);
    assert(env.set_cursor_arg.x == 100 + 10 + 960);
    assert(env.set_cursor_arg.y == 50 + 20 + 540);
    assert(device.pointer_x == 10.0f);
    assert(device.pointer_y == -20.0f);
    assert(device.pointer_moved == 1u);

    // 5. Absolute + 720p normalization mode on 1920x1080 viewport.
    device.relative_mode = 0u;
    device.normalize_to_720p = 1u;
    env.cursor_screen = {100 + 10 + 960, 50 + 20 + 540};
    update_input_pointer(device, input_state, &window, hooks);
    assert(device.pointer_x == 640.0f && device.pointer_y == 360.0f);

    // 6. All 11 key bindings + out-of-range binding index safely ignored.
    std::memset(input_state.input_bytes, 0, sizeof(input_state.input_bytes));
    for (std::uint32_t i = 0u; i < InputPointerDevice::kKeyBindingCount; ++i) {
        input_state.input_bytes[0x41u + i] = 1u;
    }
    env.base_buttons = 0u;
    update_input_pointer(device, input_state, &window, hooks);
    assert(backing.buttons == 0x7ffu);

    device.key_bindings[0] = 0x999u; // out of range -> safely ignored
    update_input_pointer(device, input_state, &window, hooks);
    assert(backing.buttons == 0x7feu);
}

} // namespace

int main() {
    test_get_input_pointer();
    test_deactivate_input();
    test_controller_indexed_float_get();
    test_font_lookup_and_utf16_advance();
    test_unicode_scalar_cp1252_map();
    test_update_controller_state();
    test_update_input_pointer();
    std::printf("PASS: test-input-font\n");
    return 0;
}
