#ifndef RIFF_UI_SPRITE_SET_FRAME_HPP
#define RIFF_UI_SPRITE_SET_FRAME_HPP
#include <stdint.h>
#include <stddef.h>

// Partial 32-bit object layout, documented by accesses at VA 0x41f140.
// The intervening bytes and the larger enclosing sprite type are unresolved.
struct UiSprite {
    uint8_t unknown00[0x80];
    float u0, v0, u1, v1;
    uint8_t unknown90[0x6c];
    float frameWidth, frameHeight;
    uint32_t columns;
    uint8_t unknown108[4];
    uint32_t frame;
    uint8_t unknown110[0x50];
    float originU, originV;
    uint8_t unknown168[8];
    uint32_t flags;

    // ECX=this, two 4-byte stack arguments, callee pops 8 bytes.  Only
    // the low byte of force is examined by the original.
    void setFrame(uint32_t newFrame, uint8_t force);
};
static_assert(offsetof(UiSprite, u0)==0x80, "sprite u0 offset");
static_assert(offsetof(UiSprite, frameWidth)==0xfc, "sprite frame width offset");
static_assert(offsetof(UiSprite, columns)==0x104, "sprite columns offset");
static_assert(offsetof(UiSprite, frame)==0x10c, "sprite frame offset");
static_assert(offsetof(UiSprite, originU)==0x160, "sprite origin offset");
static_assert(offsetof(UiSprite, flags)==0x170, "sprite flags offset");
#endif
