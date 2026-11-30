#ifndef SPRITE_RECORD_COPY_RANGE_HPP
#define SPRITE_RECORD_COPY_RANGE_HPP
#include <stdint.h>

// The original table has pointer-sized entries; on other architectures this
// models the corresponding native representation, not the original PE bytes.
// Game.exe is a 32-bit executable. The object begins with a pointer to a
// two-word table; on i386 its second word is a signed displacement to the shared
// reference-counted subobject. Names of the surrounding types are unknown.
struct SpriteReferenceTable {
    uintptr_t unknown;
    intptr_t count_base_offset;
};
struct SpriteReferencedObject {
    const SpriteReferenceTable* table;
};
struct SpriteRecord {
    SpriteReferencedObject* object;
    uint32_t field04;
    uint32_t field08;
    uint32_t field0c;
    uint8_t field10;
    uint8_t untouched[3];
};

// The original uses an internal register convention (ECX=first, EDX=last,
// destination on the stack), not a standard public C++ method ABI. This
// portable adapter represents the same operation. The range must advance in
// record steps to last and point to valid, properly aligned storage.
SpriteRecord* sprite_record_copy_range(const SpriteRecord* first,
                                       const SpriteRecord* last,
                                       SpriteRecord* destination);
#endif
