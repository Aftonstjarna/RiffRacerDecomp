#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer input state, controller/pointer
// update, and font glyph/UTF-16/CP1252 helpers (VAs 0x55b470, 0x55b940, 0x48d240,
// 0x4f8180, 0x4f8260, 0x456e60, 0x456450, and 0x5c2380).
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::input_font {

/// Partial input pointer state (VA 0x55b470, virtual slot +0x20).
struct InputPointer {
    std::uint8_t unknown_000[0x23c]{}; // +0x000..+0x23b
    std::uint32_t pointer_words[2]{};  // +0x23c..+0x243
    std::uint8_t unknown_244[2]{};     // +0x244..+0x245
    std::uint8_t suppress_pointer = 0; // +0x246
};

static_assert(offsetof(InputPointer, pointer_words) == 0x23c,
              "InputPointer pointer_words offset mismatch");
static_assert(offsetof(InputPointer, suppress_pointer) == 0x246,
              "InputPointer suppress_pointer offset mismatch");

/// Partial input controller/keyboard state cleared on deactivation (VA 0x48d240).
struct InputState {
    std::uint8_t unknown_00[0x18]{};     // +0x000..+0x017
    std::uint32_t fields_18_38[9]{};     // +0x018..+0x03b
    std::uint8_t unknown_3c[4]{};        // +0x03c..+0x03f
    std::uint8_t input_bytes[0x100]{};   // +0x040..+0x13f
    std::uint8_t active = 0;             // +0x140
};

static_assert(offsetof(InputState, fields_18_38) == 0x18,
              "InputState fields_18_38 offset mismatch");
static_assert(offsetof(InputState, unknown_3c) == 0x3c,
              "InputState unknown_3c offset mismatch");
static_assert(offsetof(InputState, input_bytes) == 0x40,
              "InputState input_bytes offset mismatch");
static_assert(offsetof(InputState, active) == 0x140,
              "InputState active offset mismatch");

struct InputDeactivateHooks {
    void (*xinput_enable)(std::int32_t enabled, void* user_data) = nullptr;
    void (*clear_bytes)(void* dst, int value, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Indexed float table on controller state starting at +0x38 (VA 0x4f8180, RVA 0xf8180).
struct ControllerFloatState {
    static constexpr std::size_t kSlotCount = 64;

    std::uint8_t unknown_00[0x38]{}; // +0x00..+0x37
    float values[kSlotCount]{};      // +0x38..
};

static_assert(offsetof(ControllerFloatState, values) == 0x38,
              "ControllerFloatState values offset mismatch");

/// 0x2C-byte font glyph record shared by lookup (0x456e60) and UTF-16 advance (0x456450).
struct FontGlyph {
    std::uint16_t code = 0;            // +0x00
    std::uint8_t unknown_02[0x22]{};   // +0x02..+0x23
    float advance = 0.0f;              // +0x24
    std::uint8_t tail[4]{};            // +0x28..+0x2b
};

static_assert(offsetof(FontGlyph, advance) == 0x24, "FontGlyph advance offset mismatch");
static_assert(sizeof(FontGlyph) == 0x2c, "FontGlyph size mismatch");

/// Portable font record table for glyph lookup and UTF-16 advance measurement.
struct Font {
    std::uint8_t unknown_00[0x28]{};   // +0x00..+0x27
    FontGlyph* begin = nullptr;        // +0x28 (32-bit original offset)
    FontGlyph* end = nullptr;
    std::uint8_t unknown_30[4]{};
    FontGlyph* fallback = nullptr;
    FontGlyph line_break{};
    std::uint8_t unknown_64[4]{};
    Font* alternate = nullptr;
};

static_assert(offsetof(Font, begin) == 0x28, "Font begin offset mismatch");

/// Reads pointer_words (or zeroes when suppress_pointer != 0) into output in order
/// and returns output (original VA 0x55b470).
std::uint32_t* get_input_pointer(const InputPointer& input, std::uint32_t* output);

/// Deactivates InputState: clears active, invokes xinput_enable(0), clears
/// fields_18_38, and zeroes input_bytes[0..255] (original VA 0x48d240).
void deactivate_input(InputState& state, const InputDeactivateHooks& hooks = {});

/// Returns state.values[index] at +0x38 + index * 4 (original VA 0x4f8180, RVA 0xf8180),
/// or 0.0f if index >= ControllerFloatState::kSlotCount.
float get_controller_indexed_float(const ControllerFloatState& state, std::uint32_t index);

/// Looks up a UTF-16 glyph record (original VA 0x456e60): clears *used_secondary when
/// non-null, returns &line_break for CR/LF, searches [begin, end), optionally searches
/// one level into alternate (setting *used_secondary = 1), or falls back to fallback.
FontGlyph* lookup_font_glyph(Font& font,
                             std::uint16_t character,
                             std::uint8_t* used_secondary = nullptr);
const FontGlyph* lookup_font_glyph(const Font& font,
                                   std::uint16_t character,
                                   std::uint8_t* used_secondary = nullptr);

/// Sums glyph advances across a NUL-terminated UTF-16 string or WideStringView
/// using single-level alternate lookup, line_break for CR/LF, and fallback on miss
/// (original VA 0x456450).
float measure_utf16_advance(const Font& font, const std::uint16_t* text);
float measure_utf16_advance(const Font& font, WideStringView text);

/// Verified .rdata constants for controller_state_update (VA 0x4f8260) and
/// input_pointer_update (VA 0x55b940), matched against Game.exe.
inline constexpr std::uint32_t kXInputDeviceNotConnected = 0x48fu;
inline constexpr std::uint32_t kControllerPollMaxAttempts = 4u;
inline constexpr float kControllerLeftThumbDeadzone = 7849.0f;    // .rdata 0x00a06824
inline constexpr float kControllerLeftThumbNegDeadzone = -7849.0f; // .rdata 0x00a06908
inline constexpr float kControllerLeftThumbRange = 24918.0f;      // .rdata 0x00a06834
inline constexpr float kControllerRightThumbDeadzone = 8689.0f;   // .rdata 0x00a06828
inline constexpr float kControllerRightThumbNegDeadzone = -8689.0f; // .rdata 0x00a0690c
inline constexpr float kControllerRightThumbRange = 24078.0f;     // .rdata 0x00a06830
inline constexpr float kControllerTriggerScale = 129.0f;          // .rdata 0x00a067e0
inline constexpr float kControllerTriggerDeadzone = 30.0f;        // .rdata 0x00a06794
inline constexpr float kControllerTriggerNegDeadzone = -30.0f;    // .rdata 0x00a068fc
inline constexpr float kControllerTriggerRange = 32737.0f;        // .rdata 0x00a0683c
inline constexpr float kControllerAxisMax = 1.0f;                 // .rdata 0x00a06558
inline constexpr float kControllerAxisMin = -1.0f;                // .rdata 0x00a068ac
inline constexpr float kPointerHalfScale = 0.5f;                  // .rdata 0x00a06508
inline constexpr float kPointerVirtualWidth = 1280.0f;            // .rdata 0x00a06814
inline constexpr float kPointerVirtualHeight = 720.0f;            // .rdata 0x00a06804

/// 16-byte XINPUT_STATE layout polled by controller_state_update (VA 0x4f8260).
struct XInputState {
    std::uint32_t packet_number = 0; // +0x00
    std::uint16_t buttons = 0;       // +0x04
    std::uint8_t left_trigger = 0;   // +0x06
    std::uint8_t right_trigger = 0;  // +0x07
    std::int16_t thumb_lx = 0;       // +0x08
    std::int16_t thumb_ly = 0;       // +0x0a
    std::int16_t thumb_rx = 0;       // +0x0c
    std::int16_t thumb_ry = 0;       // +0x0e
};

static_assert(sizeof(XInputState) == 16u, "XInputState size mismatch");

/// 4-byte XINPUT_VIBRATION layout passed to XInputSetState (VA 0x4f8260).
struct XInputVibration {
    std::uint16_t left_motor_speed = 0;  // +0x00
    std::uint16_t right_motor_speed = 0; // +0x02
};

static_assert(sizeof(XInputVibration) == 4u, "XInputVibration size mismatch");

/// Shared combined-input backing object written by controller_state_update
/// (VA 0x4f8260: +0x08 buttons, +0x18..+0x2c axes) and input_pointer_update
/// (VA 0x55b940: vtable +0x10 base mask, +0x08 buttons).
struct InputBackingState {
    std::uint32_t buttons = 0;       // 32-bit +0x08
    float left_stick_x = 0.0f;       // 32-bit +0x18
    float left_stick_y = 0.0f;       // 32-bit +0x1c
    float right_stick_x = 0.0f;      // 32-bit +0x20
    float right_stick_y = 0.0f;      // 32-bit +0x24
    float left_trigger = 0.0f;       // 32-bit +0x28
    float right_trigger = 0.0f;      // 32-bit +0x2c
};

/// Portable XInput controller state updated by controller_state_update (VA 0x4f8260).
struct ControllerState {
    InputBackingState* backing = nullptr; // 32-bit +0x04
    std::uint32_t controller_index = 0;   // 32-bit +0x08
    std::uint8_t disabled = 0;            // 32-bit +0x0d
    std::uint8_t connected = 0;           // 32-bit +0x0e
    std::uint8_t vibration_dirty = 0;     // 32-bit +0x10
    std::uint32_t last_packet_number = 0; // 32-bit +0x14
    std::uint32_t current_buttons = 0;    // 32-bit +0x18
    std::uint32_t previous_buttons = 0;   // 32-bit +0x1c
    std::uint32_t field_20 = 0;           // 32-bit +0x20
    std::uint32_t prev_field_20 = 0;      // 32-bit +0x24
    float left_stick_x = 0.0f;            // 32-bit +0x28
    float left_stick_y = 0.0f;            // 32-bit +0x2c
    float right_stick_x = 0.0f;           // 32-bit +0x30
    float right_stick_y = 0.0f;           // 32-bit +0x34
    float left_trigger = 0.0f;            // 32-bit +0x38
    float right_trigger = 0.0f;           // 32-bit +0x3c
    std::uint16_t left_motor_speed = 0;   // 32-bit +0x40
    std::uint16_t right_motor_speed = 0;  // 32-bit +0x42
    float vibration_timer = 0.0f;         // 32-bit +0x44
};

/// Explicit external API hooks for controller_state_update (VA 0x4f8260).
struct ControllerUpdateHooks {
    std::uint32_t (*xinput_get_state)(std::uint32_t user_index,
                                      XInputState* out_state,
                                      void* user_data) = nullptr; // IAT 0x92d620
    std::uint32_t (*xinput_set_state)(std::uint32_t user_index,
                                      const XInputVibration* vibration,
                                      void* user_data) = nullptr; // IAT 0x92d624
    void* user_data = nullptr;
};

/// Win32 POINT equivalent for input_pointer_update (VA 0x55b940).
struct ScreenPoint {
    std::int32_t x = 0;
    std::int32_t y = 0;
};

/// Window object context read through global [0xbfcc28] in input_pointer_update (VA 0x55b940).
struct InputWindowContext {
    std::uintptr_t hwnd = 0;             // 32-bit +0x04
    std::int32_t viewport_origin_x = 0;  // 32-bit +0x14
    std::int32_t viewport_origin_y = 0;  // 32-bit +0x18
};

/// Portable keyboard/mouse pointer device state updated by input_pointer_update (VA 0x55b940).
struct InputPointerDevice {
    static constexpr std::size_t kKeyCount = 0x100;
    static constexpr std::size_t kKeyBindingCount = 11;
    static constexpr std::size_t kMouseButtonCount = 5;

    InputBackingState* backing = nullptr;               // 32-bit +0x04
    std::uint32_t device_index = 0;                     // 32-bit +0x08
    std::uint8_t is_primary = 0;                        // 32-bit +0x0c (device_index == 0)
    std::uint8_t current_keys[kKeyCount]{};             // 32-bit +0x0d..+0x10c
    std::uint8_t previous_keys[kKeyCount]{};            // 32-bit +0x10d..+0x20c
    std::uint32_t key_bindings[kKeyBindingCount]{};     // 32-bit +0x210..+0x23b
    float pointer_x = 0.0f;                             // 32-bit +0x23c
    float pointer_y = 0.0f;                             // 32-bit +0x240
    std::uint8_t pointer_moved = 0;                     // 32-bit +0x244
    std::uint8_t pointer_in_bounds = 0;                 // 32-bit +0x245
    std::uint8_t relative_mode = 0;                     // 32-bit +0x246
    std::uint8_t normalize_to_720p = 0;                 // 32-bit +0x247
    std::uint32_t current_mouse_buttons[kMouseButtonCount]{};  // 32-bit +0x248..+0x25b
    std::uint32_t previous_mouse_buttons[kMouseButtonCount]{}; // 32-bit +0x25c..+0x26f
    std::uint32_t wheel_x = 0;                          // 32-bit +0x270
    std::uint32_t wheel_y = 0;                          // 32-bit +0x274
};

/// Explicit external API hooks for input_pointer_update (VA 0x55b940).
struct InputPointerUpdateHooks {
    void (*get_cursor_pos)(ScreenPoint* out_point, void* user_data) = nullptr; // IAT 0x92d570
    void (*screen_to_client)(std::uintptr_t hwnd,
                             ScreenPoint* point,
                             void* user_data) = nullptr; // IAT 0x92d528
    void (*get_viewport_size)(float* out_width,
                              float* out_height,
                              std::uint32_t mode,
                              void* user_data) = nullptr; // [0xc0d408] vtable +0x10
    void (*client_to_screen)(std::uintptr_t hwnd,
                             ScreenPoint* point,
                             void* user_data) = nullptr; // IAT 0x92d534
    void (*set_cursor_pos)(std::int32_t x,
                           std::int32_t y,
                           void* user_data) = nullptr; // IAT 0x92d5b0
    std::uint32_t (*read_backing_buttons)(InputBackingState* backing,
                                          void* user_data) = nullptr; // backing vtable +0x10
    void* user_data = nullptr;
};

/// Updates XInput controller state (original VA 0x4f8260..0x4f8635,
/// Decomp/native/controller_state_update.S): archives button/field history,
/// polls index-0 XInput up to 4 times, handles connect/disconnect zeroing,
/// manages vibration expiry/dispatch/timer decrement, decodes sticks and triggers
/// with exact deadzones/ranges/clamping when packet changed or packet==0,
/// and writes the 11-bit remapped buttons and 6 axes to state.backing.
void update_controller_state(ControllerState& state,
                             float delta_time,
                             const ControllerUpdateHooks& hooks = {});

/// Updates keyboard, mouse button, wheel, pointer position, and bound-key mask
/// (original VA 0x55b940..0x55bc93, Decomp/native/input_pointer_update.S):
/// snapshots previous keys/mouse buttons from InputState, drains wheel fields
/// (+0x2c/+0x30), queries/bounds-checks/re-centers/normalizes cursor position
/// when active (or resets to -1.0f when inactive), and ORs the 11 key bindings
/// onto backing vtable +0x10 before storing backing->buttons.
void update_input_pointer(InputPointerDevice& device,
                          InputState& input_state,
                          const InputWindowContext* window,
                          const InputPointerUpdateHooks& hooks = {});

/// Maps the 27 special Unicode code points to their CP1252 byte values and passes
/// all other 32-bit values through unchanged (original VA 0x5c2380).
std::uint32_t unicode_scalar_cp1252_map(std::uint32_t scalar);

} // namespace rr::recovered::input_font
