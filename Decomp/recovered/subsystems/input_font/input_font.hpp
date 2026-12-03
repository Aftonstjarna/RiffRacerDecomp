#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer input state and font
// glyph/UTF-16/CP1252 helpers (VAs 0x55b470, 0x48d240, 0x4f8180, 0x456e60,
// 0x456450, and 0x5c2380).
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

/// Maps the 27 special Unicode code points to their CP1252 byte values and passes
/// all other 32-bit values through unchanged (original VA 0x5c2380).
std::uint32_t unicode_scalar_cp1252_map(std::uint32_t scalar);

} // namespace rr::recovered::input_font
