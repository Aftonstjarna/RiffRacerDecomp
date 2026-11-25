#ifndef RIFF_UI_SPRITE_SET_DEFINITION_HPP
#define RIFF_UI_SPRITE_SET_DEFINITION_HPP

#include <stdint.h>
#include <stddef.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

namespace riff {

// The original target is a 32-bit PE image.  These layouts describe the
// portions of the object graph touched by ui-sprite-set-definition.  The
// meanings of most bytes are unresolved; the names only identify offsets.
//
// The visual object is a reference-counted view.  Its first word points at a
// small adjustment table whose second word is a signed displacement to the
// reference-count owner.  The owner's count is at +4.  This is the same
// layout used by the accepted reference-slot helpers (0x43EFD0 and friends).
struct LifetimeTable; // opaque; only the vtable word is ever read by this code
struct ReferenceBase {
    const LifetimeTable* methods;
    uint32_t references;
};
struct AdjustmentTable {
    uint32_t unknown;
    int32_t base_displacement;
};
struct ReferenceView {
    const AdjustmentTable* adjustments;

    ReferenceBase* RIFF_THISCALL base() {
        return reinterpret_cast<ReferenceBase*>(
            reinterpret_cast<char*>(this) + adjustments->base_displacement);
    }
    void RIFF_THISCALL retain() { ++base()->references; } // original: non-atomic INC

    // Out-of-scope dependency at original VA 0x41F500.  This is a genuine
    // member so a port and the test can preserve the original ECX=visual ABI.
    void RIFF_THISCALL set_resource_flag(unsigned flag);
};

// Definition records are 0x64-byte elements in the singleton's array.  This
// function only computes their addresses; no definition field is read on the
// null-visual path.  The apply dependency (original VA 0x48B8F0) is a member
// of the definition record and consumes the retained reference in `visual`.
struct Definition {
    uint8_t storage[0x64];
    void RIFF_THISCALL apply_to(ReferenceView* visual);
};

struct DefinitionTable {
    uint32_t unknown[3];
    Definition* definitions; // original +0x0C
    uint32_t count;          // original +0x10
};

// A 0x14-byte draw record appended by ui-sprite-create.  The recovered
// function only reads +0 and writes +4.
struct SpriteRecord {
    ReferenceView* visual; // +0x00
    Definition* definition; // +0x04
    uint32_t unknown08;    // +0x08
    uint32_t unknown0c;    // +0x0C
    uint8_t unknown10;     // +0x10
    uint8_t padding[3];    // +0x11..0x13
};

// The original object is 0x194 bytes.  +0x184 is the vector begin pointer,
// i.e. a pointer to the first 0x14-byte record.  The target assumes that the
// vector is non-empty and that the first record is readable.
struct UiSprite {
    uint8_t unknown000[0x174];
    uint8_t flags_174;        // +0x174: low bit is forwarded to set_resource_flag
    uint8_t unknown175[0x0f]; // +0x175..0x183
    SpriteRecord* first_record; // +0x184
    uint8_t tail188[0x0c];    // +0x188..0x193

    // Original VA 0x00448830, 93 bytes, thiscall, RET 4.
    void RIFF_THISCALL set_definition(uint32_t index);
};

// Portable replacement for the original absolute singleton slot at
// VA 0xBFBAA4.  The original loads *(DefinitionTable**)0xBFBAA4.
extern DefinitionTable* definition_table;

#if defined(__i386__) || defined(_M_IX86)
static_assert(sizeof(void*) == 4, "original object graph is 32-bit");
static_assert(offsetof(DefinitionTable, definitions) == 0x0c, "definition array");
static_assert(offsetof(DefinitionTable, count) == 0x10, "definition count");
static_assert(sizeof(SpriteRecord) == 0x14, "draw record stride");
static_assert(offsetof(SpriteRecord, definition) == 0x04, "record definition slot");
static_assert(offsetof(UiSprite, flags_174) == 0x174, "sprite option byte");
static_assert(offsetof(UiSprite, first_record) == 0x184, "sprite record vector");
static_assert(sizeof(UiSprite) == 0x194, "sprite allocation size");
static_assert(sizeof(Definition) == 0x64, "definition record stride");
#endif

} // namespace riff

#endif
