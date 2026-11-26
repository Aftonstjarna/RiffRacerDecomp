#ifndef RIFF_ITEM_SET_SCALE_HPP
#define RIFF_ITEM_SET_SCALE_HPP

// Readable reconstruction of the item-object method at Game.exe VA
// 0x00448a10 (RVA 0x00048a10), size 236 bytes, ending in RET 4.
//
// The original is a thiscall member: ECX is the item, the single stack
// argument is a pointer to two consecutive floats (x, y), and the callee
// removes that argument.  Vtable slot 0x24 contains this method in the two
// observed vtables at 0x9f9c44 and 0xba5740.  Virtual call sites
// 0x448a5d/0x448ac6 and direct call site 0x450d7b all pass a two-float
// vector.
//
// Field meanings beyond "a scale pair" are not proven.  Offsets and the
// 0x14-byte attachment-record stride come from the original instructions and
// from the adjacent item methods at 0x448b40/0x448bb0.

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_ITEM_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_ITEM_THISCALL __attribute__((thiscall))
#else
#define RIFF_ITEM_THISCALL
#endif

namespace riff_recovered {

struct ScaleItem;
struct ScaleAttachment;

// The only vtable contract used by this routine is slot 0x74: ECX=object,
// no stack arguments, return value ignored.  Its concrete implementation is
// outside this recovery scope.
typedef void (RIFF_ITEM_THISCALL *ScaleItemNotify)(ScaleItem*);

struct ScaleItemVtable {
    uint32_t unknown_slots_00_to_70[29]; // +0x00 .. +0x70
    ScaleItemNotify slot_74;              // +0x74
};

// The objects referenced by the 0x14-byte records use a different observed
// layout from the item: this routine reads and writes their scale pair at
// +0x70/+0x74 and their flags at +0x170.  They share the same vtable slot
// contract, but this method never notifies them.
struct ScaleAttachment {
    const ScaleItemVtable* vtable; // +0x000
    uint8_t unknown_004[0x06c];    // +0x004 .. +0x06f
    float scale_x;                 // +0x070, propagated result x
    float scale_y;                 // +0x074, propagated result y
    uint8_t unknown_078[0x0f8];    // +0x078 .. +0x16f
    uint32_t dirty_flags;          // +0x170; bit 3 is set on a changed pair
    uint8_t trailing_174[0x01c];   // +0x174 .. +0x18f
};

// A 0x14-byte element in the array at +0x184..+0x188.  The original reads
// only the first dword (which may be null) and advances by 0x14.  Remaining
// fields are opaque here because this routine never reads them.
struct ScaleRecord {
    ScaleAttachment* attachment; // +0x00
    uint8_t unknown_04[0x10];    // +0x04 .. +0x13
};

// Observed prefix of the original object.  The object is larger than the
// fields below; trailing_18c is a test/guard tail so the fixture has a
// deterministic boundary.  Only the fields through +0x188 are read.
struct ScaleItem {
    const ScaleItemVtable* vtable; // +0x000
    uint8_t unknown_004[0x0a8];    // +0x004 .. +0x0ab
    float scale_x;                 // +0x0ac, first incoming value
    float scale_y;                 // +0x0b0, second incoming value
    uint8_t unknown_0b4[0x10];     // +0x0b4 .. +0x0c3
    float base_x;                  // +0x0c4, multiplied by scale_x
    float base_y;                  // +0x0c8, multiplied by scale_y
    uint8_t unknown_0cc[0x18];     // +0x0cc .. +0x0e3
    float factor_x;                // +0x0e4, multiplied by base_x*scale_x
    float factor_y;                // +0x0e8, multiplied by base_y*scale_y
    uint8_t unknown_0ec[0x84];     // +0x0ec .. +0x16f
    uint32_t dirty_flags;          // +0x170; observed but not changed here
    uint8_t unknown_174[0x04];     // +0x174 .. +0x177
    ScaleItem** child_begin;       // +0x178, vector of object pointers
    ScaleItem** child_end;         // +0x17c
    uint8_t unknown_180[0x04];     // +0x180 .. +0x183
    ScaleRecord* record_begin;     // +0x184, 0x14-byte records
    ScaleRecord* record_end;       // +0x188
    uint8_t trailing_18c[0x08];    // +0x18c .. +0x193

    // Original VA 0x00448a10.  Stores the pair, propagates the scaled pair
    // to every non-null attachment record, then notifies this object and
    // every object in the child pointer vector through vtable slot 0x74.
    void RIFF_ITEM_THISCALL set_scale(const float* values);
};

static_assert(sizeof(void*) == 4, "the original layout is 32-bit x86");
static_assert(sizeof(float) == 4, "original floats are IEEE binary32");
static_assert(sizeof(ScaleItemNotify) == 4, "32-bit vtable slot");
static_assert(offsetof(ScaleItemVtable, slot_74) == 0x74,
              "original vtable slot 0x74");
static_assert(sizeof(ScaleRecord) == 0x14, "original record stride 0x14");
static_assert(offsetof(ScaleRecord, attachment) == 0x00,
              "record attachment at +0");
static_assert(offsetof(ScaleAttachment, scale_x) == 0x70,
              "attachment scale_x +0x70");
static_assert(offsetof(ScaleAttachment, scale_y) == 0x74,
              "attachment scale_y +0x74");
static_assert(offsetof(ScaleAttachment, dirty_flags) == 0x170,
              "attachment dirty_flags +0x170");
static_assert(offsetof(ScaleItem, scale_x) == 0xac, "item scale_x +0xac");
static_assert(offsetof(ScaleItem, scale_y) == 0xb0, "item scale_y +0xb0");
static_assert(offsetof(ScaleItem, base_x) == 0xc4, "item base_x +0xc4");
static_assert(offsetof(ScaleItem, base_y) == 0xc8, "item base_y +0xc8");
static_assert(offsetof(ScaleItem, factor_x) == 0xe4, "item factor_x +0xe4");
static_assert(offsetof(ScaleItem, factor_y) == 0xe8, "item factor_y +0xe8");
static_assert(offsetof(ScaleItem, dirty_flags) == 0x170,
              "item dirty_flags +0x170");
static_assert(offsetof(ScaleItem, child_begin) == 0x178,
              "child pointer vector +0x178");
static_assert(offsetof(ScaleItem, child_end) == 0x17c,
              "child pointer vector end +0x17c");
static_assert(offsetof(ScaleItem, record_begin) == 0x184,
              "record vector +0x184");
static_assert(offsetof(ScaleItem, record_end) == 0x188,
              "record vector end +0x188");

} // namespace riff_recovered

#endif
