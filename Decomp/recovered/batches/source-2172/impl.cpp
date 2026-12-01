#include "impl.hpp"

// Interpret the bit pattern produced by the unsigned DIV as the signed
// operand consumed by CVTDQ2PS. Avoid implementation-defined unsigned-to-
// signed conversion and signed overflow on the incremented coordinates.
static int32_t signedBits(uint32_t value) {
    if (value <= 0x7fffffffu) return static_cast<int32_t>(value);
    return -1 - static_cast<int32_t>(~value);
}

void UiSprite::setFrame(uint32_t newFrame, uint8_t force) {
    if (frame == newFrame && force == 0) return;
    frame = newFrame;
    if (newFrame == 0xffffffffu) {
        u0 = 0.0f; v0 = 0.0f; u1 = 1.0f; v1 = 1.0f;
        flags |= 0x8000u;
        return;
    }
    // A zero column count faults in the original; callers must provide a
    // nonzero divisor. There is no frame-range clamp.
    const uint32_t row = newFrame / columns;
    const uint32_t column = newFrame % columns;
    v0 = frameHeight * static_cast<float>(signedBits(row));
    u0 = frameWidth * static_cast<float>(signedBits(column));
    u1 = frameWidth * static_cast<float>(signedBits(column + 1u));
    v1 = frameHeight * static_cast<float>(signedBits(row + 1u));
    // COMISS followed by JB rejects negative values and unordered NaNs.
    if (originU >= 0.0f) {
        u0 = u0 + originU;
        v0 = v0 + originV;
        u1 = u1 + originU;
        v1 = v1 + originV;
    }
    flags |= 0x8000u;
}
