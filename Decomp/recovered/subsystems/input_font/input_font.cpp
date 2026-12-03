#include "input_font.hpp"

#include <cstring>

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
