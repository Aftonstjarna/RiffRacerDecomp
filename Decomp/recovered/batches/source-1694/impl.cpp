#include "impl.hpp"

// Game.exe RVA 0x50930, VA 0x450930..0x4509D0.
//
// ECX is the UI item; the single stack argument is a UTF-16 string. The
// original forwards the string, both visual pointers, the item position and the
// alignment/scalar settings at +0x1C4..+0x1E0 to the font layout member at
// 0x455520. It then publishes the two returned extents at +0x30/+0x34 and
// copies the same string into the narrow cache at +0x194.
//
// The byte scan is deliberately preserved. The original computes strlen over
// the *byte* representation of the UTF-16 pointer, so an ASCII first code unit
// contributes only its low byte and a code unit such as U+0100 contributes
// zero bytes. This is original behavior, not a proposed text conversion.
static uint32_t riff_byte_length(const char* bytes) {
    uint32_t length = 0;
    while (bytes[length] != '\0') {
        ++length;
    }
    return length;
}

void RIFF_THISCALL UiItemText::set_text(const uint16_t* text) {
    // The hidden eight-byte return buffer is implicit in the original ABI.
    // Copying the two returned scalars separately matches the original stores
    // to +0x30 and +0x34.
    TextExtent extent = font->generate_visual(
        text,
        primary_visual,
        alternate_visual,
        position,
        h_align,
        v_align,
        field_1d8,
        field_1dc,
        field_1e0,
        field_1de);

    extent_x = extent.width;
    extent_y = extent.height;

    const char* bytes = reinterpret_cast<const char*>(text);
    this->text.assign_range(bytes, riff_byte_length(bytes));
}
