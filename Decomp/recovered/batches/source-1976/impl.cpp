#include "impl.hpp"

// VA 0x453430. The parameter is an unused compiler-generated constructor
// argument. The displacement at vbtable+4 selects the virtual base vptr.
// The helper at 0x453580 walks links at +0x0c, but this constructor has
// just cleared that link, so exactly this object is visited.
ResourceBase* resource_base_construct(ResourceBase* object, uint32_t unused,
                                      const ResourceBitmap& bitmap) {
    (void)unused;
    const uint32_t* table = reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(object->vbtable));
    uint32_t displacement = table[1];
    *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(object) + displacement) = 0x009fa570u;
    object->field04 = 0;
    object->field08 = 0;
    object->next = 0;
    object->field10 = 0;
    object->active = 1;

    // Address subtraction and both shifts are 32-bit unsigned operations.
    uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(object));
    uint32_t even = ((address - bitmap.pool_base) >> 5) * 2u;
    if (even < bitmap.bit_count) {
        uint32_t mask = 1u << (even & 31u);
        volatile uint32_t* word = bitmap.words + (even >> 5);
        *word &= ~mask;
        *word |= mask;
    }
    uint32_t odd = even + 1u;
    if (odd < bitmap.bit_count) {
        uint32_t mask = 1u << (odd & 31u);
        volatile uint32_t* word = bitmap.words + (odd >> 5);
        *word &= ~mask;
        *word |= mask;
    }
    return object;
}

ResourceBase* ResourceBase::construct(uint32_t unused) {
    // Original globals are addresses in the 32-bit Windows image. A Linux
    // port should supply its own storage via resource_base_construct instead.
    ResourceBitmap bitmap;
    bitmap.pool_base = *reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(0x00bfcc0cu));
    bitmap.words = *reinterpret_cast<uint32_t* const*>(static_cast<uintptr_t>(0x00c007b0u));
    bitmap.bit_count = *reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(0x00c007b4u));
    return resource_base_construct(this, unused, bitmap);
}
