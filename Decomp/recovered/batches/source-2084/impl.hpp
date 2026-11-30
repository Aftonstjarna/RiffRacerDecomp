#ifndef SPRITE_RECORD_RESERVE_HPP
#define SPRITE_RECORD_RESERVE_HPP
#include <stdint.h>

// PE32 layouts: the table's second word is a signed displacement from the
// reference to the count-bearing owner. Class and payload names are unknown.
struct SpriteReferenceTable { uintptr_t unknown; intptr_t owner_offset; };
struct SpriteReference { const SpriteReferenceTable* table; };
#if defined(_MSC_VER)
#define SPRITE_THISCALL __thiscall
#elif defined(__i386__)
#define SPRITE_THISCALL __attribute__((thiscall))
#else
#define SPRITE_THISCALL
#endif
struct SpriteOwner {
    virtual void SPRITE_THISCALL dispose(unsigned flags) = 0;
    uint32_t count;
};
struct SpriteRecord {
    SpriteReference* reference;
    uint32_t field04, field08, field0c;
    uint8_t field10;
    uint8_t padding[3];
};
struct SpriteRecordVector {
    SpriteRecord* first;
    SpriteRecord* last;
    SpriteRecord* capacity_end;
    // VA 0x44bc30: caller must supply enough room for the existing records.
    void reserve_records(uint32_t capacity);
};
// Allocation and failure hooks represent the original CRT imports. Allocation
// must return suitably aligned storage or signal failure; failure must not return.
extern "C" void* sprite_record_allocate(uint32_t bytes);
extern "C" void sprite_record_deallocate(void* block);
extern "C" void sprite_record_allocation_failure();
#endif
