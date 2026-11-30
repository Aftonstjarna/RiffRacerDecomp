#ifndef SPRITE_RECORD_RELEASE_RANGE_HPP
#define SPRITE_RECORD_RELEASE_RANGE_HPP
#include <stdint.h>

// The table at the start of a referenced object contains a signed byte offset
// at +4. The meaning and original class names of these structures are unknown.
struct SpriteReferenceTable {
    uint32_t unknown;
    int32_t owner_offset;
};
struct SpriteReference {
    const SpriteReferenceTable* table;
};
#if defined(_MSC_VER)
#define SPRITE_THISCALL __thiscall
#elif defined(__i386__)
#define SPRITE_THISCALL __attribute__((thiscall))
#else
#define SPRITE_THISCALL
#endif
struct SpriteOwner {
    virtual void SPRITE_THISCALL dispose(unsigned int flags) = 0;
    uint32_t count;
};
struct SpriteRecord {
    SpriteReference* reference;
    uint32_t unknown[4];
};
#if defined(_MSC_VER)
#define SPRITE_STDCALL __stdcall
#elif defined(__i386__)
#define SPRITE_STDCALL __attribute__((stdcall))
#else
#define SPRITE_STDCALL
#endif
// Callee pops both arguments in the original. ECX is unused.
void SPRITE_STDCALL sprite_record_release_range(SpriteRecord* first, SpriteRecord* last);
#endif
