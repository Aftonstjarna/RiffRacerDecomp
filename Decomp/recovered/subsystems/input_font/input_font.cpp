#include "input_font.hpp"

#include <cmath>
#include <cstring>
#include <limits>

namespace rr::recovered::input_font {
namespace {

template <typename GlyphPtr>
GlyphPtr find_glyph_in_range(GlyphPtr begin, GlyphPtr end, std::uint16_t code) {
    for (GlyphPtr glyph = begin; glyph != end; ++glyph) {
        if (glyph->code == code) {
            return glyph;
        }
    }
    return nullptr;
}

template <typename GlyphPtr, typename FontRef>
GlyphPtr resolve_glyph(FontRef& font,
                       std::uint16_t character,
                       bool search_alternate,
                       std::uint8_t* used_secondary) {
    if (used_secondary != nullptr) {
        *used_secondary = 0u;
    }
    if (character == 13u || character == 10u) {
        return &font.line_break;
    }
    if (GlyphPtr primary = find_glyph_in_range<GlyphPtr>(font.begin, font.end, character);
        primary != nullptr) {
        return primary;
    }
    if (search_alternate && font.alternate != nullptr) {
        if (GlyphPtr alt = find_glyph_in_range<GlyphPtr>(
                font.alternate->begin, font.alternate->end, character);
            alt != nullptr) {
            if (used_secondary != nullptr) {
                *used_secondary = 1u;
            }
            return alt;
        }
    }
    return font.fallback;
}

float normalize_controller_axis(float value,
                                float deadzone,
                                float neg_deadzone,
                                float range) {
    float adjusted = 0.0f;
    if (value > deadzone) {
        adjusted = value - deadzone;
    } else if (neg_deadzone > value) {
        adjusted = (value + deadzone) + kControllerAxisMax;
    } else {
        return 0.0f;
    }
    const float scaled = adjusted / range;
    if (kControllerAxisMin > scaled) {
        return kControllerAxisMin;
    }
    if (kControllerAxisMax > scaled) {
        return scaled;
    }
    return kControllerAxisMax;
}

std::uint32_t remap_xinput_buttons(std::uint32_t raw_buttons) {
    std::uint32_t mapped = 0u;
    if ((raw_buttons & 0x1000u) != 0u) mapped |= 0x001u;
    if ((raw_buttons & 0x2000u) != 0u) mapped |= 0x002u;
    if ((raw_buttons & 0x4000u) != 0u) mapped |= 0x004u;
    if ((raw_buttons & 0x8000u) != 0u) mapped |= 0x008u;
    if ((raw_buttons & 0x0010u) != 0u) mapped |= 0x010u;
    if ((raw_buttons & 0x0020u) != 0u) mapped |= 0x020u;
    if ((raw_buttons & 0x0001u) != 0u) mapped |= 0x040u;
    if ((raw_buttons & 0x0002u) != 0u) mapped |= 0x080u;
    if ((raw_buttons & 0x0004u) != 0u) mapped |= 0x100u;
    if ((raw_buttons & 0x0008u) != 0u) mapped |= 0x200u;
    if ((raw_buttons & 0x0080u) != 0u) mapped |= 0x400u;
    return mapped;
}

std::int32_t truncate_float_to_i32(float value) {
    // Match x86 cvttss2si: return 0x80000000 on NaN or out-of-range inputs.
    if (!std::isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return static_cast<std::int32_t>(value);
}

} // namespace

std::uint32_t* get_input_pointer(const InputPointer& input, std::uint32_t* output) {
    if (output == nullptr) {
        return nullptr;
    }
    // Preserve ordered reads/writes because output may alias pointer_words.
    if (input.suppress_pointer != 0u) {
        output[0] = 0u;
        output[1] = 0u;
    } else {
        output[0] = input.pointer_words[0];
        output[1] = input.pointer_words[1];
    }
    return output;
}

void deactivate_input(InputState& state, const InputDeactivateHooks& hooks) {
    state.active = 0u;
    if (hooks.xinput_enable != nullptr) {
        hooks.xinput_enable(0, hooks.user_data);
    }

    state.fields_18_38[0] = 0u;
    state.fields_18_38[1] = 0u;
    state.fields_18_38[2] = 0u;
    state.fields_18_38[3] = 0u;
    state.fields_18_38[4] = 0u;
    state.fields_18_38[5] = 0u;
    state.fields_18_38[7] = 0u;
    state.fields_18_38[6] = 0u;
    state.fields_18_38[8] = 0u;

    if (hooks.clear_bytes != nullptr) {
        hooks.clear_bytes(state.input_bytes, 0, sizeof(state.input_bytes), hooks.user_data);
    } else {
        std::memset(state.input_bytes, 0, sizeof(state.input_bytes));
    }
}

float get_controller_indexed_float(const ControllerFloatState& state, std::uint32_t index) {
    if (index >= ControllerFloatState::kSlotCount) {
        return 0.0f;
    }
    return state.values[index];
}

FontGlyph* lookup_font_glyph(Font& font,
                             std::uint16_t character,
                             std::uint8_t* used_secondary) {
    return resolve_glyph<FontGlyph*>(font, character, used_secondary != nullptr, used_secondary);
}

const FontGlyph* lookup_font_glyph(const Font& font,
                                   std::uint16_t character,
                                   std::uint8_t* used_secondary) {
    return resolve_glyph<const FontGlyph*>(
        font, character, used_secondary != nullptr, used_secondary);
}

float measure_utf16_advance(const Font& font, const std::uint16_t* text) {
    if (text == nullptr) {
        return 0.0f;
    }
    float total = 0.0f;
    const bool use_alternate = font.alternate != nullptr;
    while (*text != 0u) {
        const FontGlyph* const glyph =
            resolve_glyph<const FontGlyph*>(font, *text++, use_alternate, nullptr);
        if (glyph != nullptr) {
            total += glyph->advance;
        }
    }
    return total;
}

float measure_utf16_advance(const Font& font, WideStringView text) {
    if (text.data == nullptr) {
        return 0.0f;
    }
    float total = 0.0f;
    const bool use_alternate = font.alternate != nullptr;
    for (std::size_t i = 0; i < text.length; ++i) {
        const FontGlyph* const glyph = resolve_glyph<const FontGlyph*>(
            font, static_cast<std::uint16_t>(text.data[i]), use_alternate, nullptr);
        if (glyph != nullptr) {
            total += glyph->advance;
        }
    }
    return total;
}

void update_controller_state(ControllerState& state,
                             float delta_time,
                             const ControllerUpdateHooks& hooks) {
    state.previous_buttons = state.current_buttons;
    state.prev_field_20 = state.field_20;

    XInputState polled{};
    std::uint32_t poll_result = kXInputDeviceNotConnected;
    if (state.controller_index == 0u && hooks.xinput_get_state != nullptr) {
        for (std::uint32_t attempt = 0u; attempt < kControllerPollMaxAttempts; ++attempt) {
            poll_result = hooks.xinput_get_state(state.controller_index, &polled, hooks.user_data);
            if (poll_result == 0u) {
                break;
            }
            polled = XInputState{};
        }
    }

    if (state.disabled == 0u && poll_result == 0u) {
        state.connected = 1u;
    } else {
        if (state.connected != 0u) {
            state.current_buttons = 0u;
            state.left_stick_x = 0.0f;
            state.left_stick_y = 0.0f;
            state.right_stick_x = 0.0f;
            state.right_stick_y = 0.0f;
            state.left_trigger = 0.0f;
            state.right_trigger = 0.0f;
        }
        state.connected = 0u;
    }

    // Original comiss 0.0f, timer; jb skip -> resets iff timer <= 0.0f (NaN skips).
    if (state.vibration_timer <= 0.0f) {
        state.vibration_dirty = 1u;
        state.vibration_timer = 0.0f;
        state.left_motor_speed = 0u;
        state.right_motor_speed = 0u;
    }

    if (state.connected != 0u && state.vibration_dirty != 0u && hooks.xinput_set_state != nullptr) {
        const XInputVibration vibration{state.left_motor_speed, state.right_motor_speed};
        (void)hooks.xinput_set_state(state.controller_index, &vibration, hooks.user_data);
    }

    // Original comiss timer, 0.0f; jbe skip -> decrements iff timer > 0.0f (NaN skips).
    if (state.vibration_timer > 0.0f) {
        state.vibration_timer -= delta_time;
    }

    state.vibration_dirty = 0u;

    if (state.connected != 0u &&
        (polled.packet_number != state.last_packet_number || state.last_packet_number == 0u)) {
        state.current_buttons = static_cast<std::uint32_t>(polled.buttons);
        state.last_packet_number = polled.packet_number;

        state.left_stick_x = normalize_controller_axis(
            static_cast<float>(polled.thumb_lx),
            kControllerLeftThumbDeadzone,
            kControllerLeftThumbNegDeadzone,
            kControllerLeftThumbRange);
        state.left_stick_y = normalize_controller_axis(
            static_cast<float>(polled.thumb_ly),
            kControllerLeftThumbDeadzone,
            kControllerLeftThumbNegDeadzone,
            kControllerLeftThumbRange);
        state.right_stick_x = normalize_controller_axis(
            static_cast<float>(polled.thumb_rx),
            kControllerRightThumbDeadzone,
            kControllerRightThumbNegDeadzone,
            kControllerRightThumbRange);
        state.right_stick_y = normalize_controller_axis(
            static_cast<float>(polled.thumb_ry),
            kControllerRightThumbDeadzone,
            kControllerRightThumbNegDeadzone,
            kControllerRightThumbRange);
        state.left_trigger = normalize_controller_axis(
            static_cast<float>(polled.left_trigger) * kControllerTriggerScale,
            kControllerTriggerDeadzone,
            kControllerTriggerNegDeadzone,
            kControllerTriggerRange);
        state.right_trigger = normalize_controller_axis(
            static_cast<float>(polled.right_trigger) * kControllerTriggerScale,
            kControllerTriggerDeadzone,
            kControllerTriggerNegDeadzone,
            kControllerTriggerRange);
    }

    const std::uint32_t mapped_buttons = remap_xinput_buttons(state.current_buttons);
    if (state.backing != nullptr) {
        state.backing->buttons = mapped_buttons;
        state.backing->left_stick_x = state.left_stick_x;
        state.backing->left_stick_y = state.left_stick_y;
        state.backing->right_stick_x = state.right_stick_x;
        state.backing->right_stick_y = state.right_stick_y;
        state.backing->left_trigger = state.left_trigger;
        state.backing->right_trigger = state.right_trigger;
    }
}

void update_input_pointer(InputPointerDevice& device,
                          InputState& input_state,
                          const InputWindowContext* window,
                          const InputPointerUpdateHooks& hooks) {
    device.is_primary = (device.device_index == 0u) ? 1u : 0u;

    std::memcpy(device.previous_keys, device.current_keys, sizeof(device.current_keys));
    std::memcpy(device.current_keys, input_state.input_bytes, sizeof(device.current_keys));

    std::memcpy(device.previous_mouse_buttons,
                device.current_mouse_buttons,
                sizeof(device.current_mouse_buttons));
    std::memcpy(device.current_mouse_buttons,
                input_state.fields_18_38,
                sizeof(device.current_mouse_buttons));

    device.wheel_x = input_state.fields_18_38[5];
    device.wheel_y = input_state.fields_18_38[6];
    input_state.fields_18_38[5] = 0u;
    input_state.fields_18_38[6] = 0u;

    if (input_state.active == 0u) {
        device.pointer_moved = 0u;
        device.pointer_in_bounds = 0u;
        device.pointer_x = -1.0f;
        device.pointer_y = -1.0f;
    } else {
        const float prev_x = device.pointer_x;
        const float prev_y = device.pointer_y;
        const std::uintptr_t hwnd = (window != nullptr) ? window->hwnd : 0u;
        const std::int32_t origin_x = (window != nullptr) ? window->viewport_origin_x : 0;
        const std::int32_t origin_y = (window != nullptr) ? window->viewport_origin_y : 0;

        ScreenPoint pt{};
        if (hooks.get_cursor_pos != nullptr) {
            hooks.get_cursor_pos(&pt, hooks.user_data);
        }
        if (hooks.screen_to_client != nullptr) {
            hooks.screen_to_client(hwnd, &pt, hooks.user_data);
        }

        const std::int32_t rel_x = static_cast<std::int32_t>(
            static_cast<std::uint32_t>(pt.x) - static_cast<std::uint32_t>(origin_x));
        const std::int32_t rel_y = static_cast<std::int32_t>(
            static_cast<std::uint32_t>(pt.y) - static_cast<std::uint32_t>(origin_y));
        device.pointer_x = static_cast<float>(rel_x);
        device.pointer_y = static_cast<float>(rel_y);

        float viewport_width = 0.0f;
        float viewport_height = 0.0f;
        if (hooks.get_viewport_size != nullptr) {
            hooks.get_viewport_size(&viewport_width, &viewport_height, 0u, hooks.user_data);
        }

        const bool in_bounds = (device.pointer_x >= 0.0f) && (device.pointer_y >= 0.0f) &&
                               (viewport_width > device.pointer_x) &&
                               (viewport_height > device.pointer_y);
        device.pointer_in_bounds = in_bounds ? 1u : 0u;

        if (device.relative_mode != 0u) {
            const float half_width = viewport_width * kPointerHalfScale;
            const float half_height = viewport_height * kPointerHalfScale;
            ScreenPoint center_pt{};
            center_pt.x = static_cast<std::int32_t>(
                static_cast<std::uint32_t>(truncate_float_to_i32(half_width)) +
                static_cast<std::uint32_t>(origin_x));
            center_pt.y = static_cast<std::int32_t>(
                static_cast<std::uint32_t>(truncate_float_to_i32(half_height)) +
                static_cast<std::uint32_t>(origin_y));
            if (hooks.client_to_screen != nullptr) {
                hooks.client_to_screen(hwnd, &center_pt, hooks.user_data);
            }
            if (hooks.set_cursor_pos != nullptr) {
                hooks.set_cursor_pos(center_pt.x, center_pt.y, hooks.user_data);
            }
            device.pointer_x -= half_width;
            device.pointer_y -= half_height;
        }

        if (device.normalize_to_720p != 0u) {
            const float scale_x = viewport_width / kPointerVirtualWidth;
            const float scale_y = viewport_height / kPointerVirtualHeight;
            device.pointer_x /= scale_x;
            device.pointer_y /= scale_y;
        }

        device.pointer_moved = (device.pointer_x != prev_x || device.pointer_y != prev_y) ? 1u : 0u;
    }

    std::uint32_t buttons = 0u;
    if (hooks.read_backing_buttons != nullptr) {
        buttons = hooks.read_backing_buttons(device.backing, hooks.user_data);
    }
    for (std::size_t i = 0; i < InputPointerDevice::kKeyBindingCount; ++i) {
        const std::uint32_t key_index = device.key_bindings[i];
        if (key_index < InputPointerDevice::kKeyCount && device.current_keys[key_index] != 0u) {
            buttons |= (1u << i);
        }
    }
    if (device.backing != nullptr) {
        device.backing->buttons = buttons;
    }
}

std::uint32_t unicode_scalar_cp1252_map(std::uint32_t scalar) {
    switch (scalar) {
    case 0x20ac: return 0x80u;
    case 0x201a: return 0x82u;
    case 0x0192: return 0x83u;
    case 0x201e: return 0x84u;
    case 0x2026: return 0x85u;
    case 0x2020: return 0x86u;
    case 0x2021: return 0x87u;
    case 0x02c6: return 0x88u;
    case 0x2030: return 0x89u;
    case 0x0160: return 0x8au;
    case 0x2039: return 0x8bu;
    case 0x0152: return 0x8cu;
    case 0x017d: return 0x8eu;
    case 0x2018: return 0x91u;
    case 0x2019: return 0x92u;
    case 0x201c: return 0x93u;
    case 0x201d: return 0x94u;
    case 0x2022: return 0x95u;
    case 0x2013: return 0x96u;
    case 0x2014: return 0x97u;
    case 0x02dc: return 0x98u;
    case 0x2122: return 0x99u;
    case 0x0161: return 0x9au;
    case 0x203a: return 0x9bu;
    case 0x0153: return 0x9cu;
    case 0x017e: return 0x9eu;
    case 0x0178: return 0x9fu;
    default: return scalar;
    }
}

} // namespace rr::recovered::input_font
