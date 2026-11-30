#ifndef RESOURCE_BASE_IMPL_HPP
#define RESOURCE_BASE_IMPL_HPP
#include <stdint.h>

// Original 32-bit object storage. The first word points to a virtual-base
// displacement table; the rest of the derived object belongs to its caller.
struct ResourceBase {
    uint32_t vbtable;
    uint32_t field04, field08, next, field10;
    uint8_t active;
    ResourceBase* construct(uint32_t unused);
};

// The two referenced bitmap operations use the same engine globals.
struct ResourceBitmap {
    uint32_t pool_base;
    uint32_t* words;
    uint32_t bit_count;
};
// Portable adapter for controlled tests and port integration.
ResourceBase* resource_base_construct(ResourceBase* object, uint32_t unused,
                                      const ResourceBitmap& bitmap);
#endif
