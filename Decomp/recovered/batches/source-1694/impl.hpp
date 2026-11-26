#ifndef RIFF_UI_ITEM_TEXT_HPP
#define RIFF_UI_ITEM_TEXT_HPP

#include <stdint.h>
#include <stddef.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#define RIFF_ALIGN8 __declspec(align(8))
#else
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_ALIGN8 __attribute__((aligned(8)))
#endif

// Original 32-bit narrow-string layout used by the accepted range-assignment
// reference at VA 0x416520. Only the fields touched through that dependency are
// modeled; allocation and error handling remain outside this task.
struct NarrowString {
    union Storage {
        char local[16];
        char* heap;
    } storage;
    uint32_t length;    // +0x10
    uint32_t capacity;  // +0x14

    NarrowString* RIFF_THISCALL assign_range(const char* source, uint32_t count);
};

// The original layout helper writes two single-precision extents through an
// eight-byte hidden return buffer at VA 0x455520. The field meanings are
// inferred from the caller's writes to item+0x30/+0x34; the original type name
// and every downstream consumer remain unknown.
// The original setter aligns ESP to eight bytes around the only eight-byte
// local (the hidden return buffer), so this inferred result type is modeled as
// eight-byte aligned. The original source-level declaration is unknown.
struct RIFF_ALIGN8 TextExtent {
    float width;
    float height;
};

// External font/layout interface. The original routine is a big SEH-bearing
// member at VA 0x455520 whose complete body (allocation, reference counting,
// glyph lookup, atlas work and alignment) is outside this bounded recovery.
// The parameter order below is fixed by the assigned setter's instruction
// sequence, not by a recovered original declaration.
struct Font {
    TextExtent RIFF_THISCALL generate_visual(
        const uint16_t* text,        // UTF-16 code units; NUL terminated
        void* primary_visual,        // item+0x1C4
        void* alternate_visual,      // item+0x1C8
        const float* position,       // item+0x28, two floats; only reads observed
        int32_t h_align,             // item+0x1D0
        int32_t v_align,             // item+0x1D4
        float field_1d8,             // item+0x1D8
        uint8_t field_1dc,           // item+0x1DC
        float field_1e0,             // item+0x1E0
        uint8_t field_1de);          // item+0x1DE
};

// Prefix view of the original UI text item. The original object is larger than
// the bytes below; only the offsets read or written by VA 0x450930 are claimed.
struct UiItemText {
    uint8_t unknown00[0x28];
    float position[2];          // +0x28: layout position input (read by helper)
    float extent_x;             // +0x30: first returned extent
    float extent_y;             // +0x34: second returned extent
    uint8_t unknown38[0x194 - 0x38];
    NarrowString text;          // +0x194: byte-oriented cache updated here
    NarrowString text_1ac;      // +0x1AC: second string, untouched here
    void* primary_visual;       // +0x1C4
    void* alternate_visual;     // +0x1C8
    Font* font;                 // +0x1CC
    int32_t h_align;            // +0x1D0
    int32_t v_align;            // +0x1D4
    float field_1d8;            // +0x1D8
    uint8_t field_1dc;          // +0x1DC
    uint8_t pad_1dd;
    uint8_t field_1de;          // +0x1DE
    uint8_t pad_1df;
    float field_1e0;            // +0x1E0

    // Original VA 0x450930..0x4509D0, RVA 0x50930, thiscall with one
    // callee-cleaned stack argument and void return.
    void RIFF_THISCALL set_text(const uint16_t* text);
};

static_assert(offsetof(UiItemText, position) == 0x28, "original item layout");
static_assert(offsetof(UiItemText, extent_x) == 0x30, "original item layout");
static_assert(offsetof(UiItemText, extent_y) == 0x34, "original item layout");
static_assert(offsetof(UiItemText, text) == 0x194, "original item layout");
static_assert(offsetof(UiItemText, primary_visual) == 0x1c4, "original item layout");
static_assert(offsetof(UiItemText, alternate_visual) == 0x1c8, "original item layout");
static_assert(offsetof(UiItemText, font) == 0x1cc, "original item layout");
static_assert(offsetof(UiItemText, h_align) == 0x1d0, "original item layout");
static_assert(offsetof(UiItemText, v_align) == 0x1d4, "original item layout");
static_assert(offsetof(UiItemText, field_1d8) == 0x1d8, "original item layout");
static_assert(offsetof(UiItemText, field_1dc) == 0x1dc, "original item layout");
static_assert(offsetof(UiItemText, field_1de) == 0x1de, "original item layout");
static_assert(offsetof(UiItemText, field_1e0) == 0x1e0, "original item layout");
static_assert(sizeof(NarrowString) == 24, "original narrow-string layout");

#endif
