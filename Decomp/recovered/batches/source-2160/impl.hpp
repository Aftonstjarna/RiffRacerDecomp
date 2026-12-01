#ifndef GRAPHICS_SLOT16_COPY_RANGE_HPP
#define GRAPHICS_SLOT16_COPY_RANGE_HPP
#include <stdint.h>

// The address-valued result is the destination after one advance per slot.
// The caller supplies a range whose end is reached by 16-byte increments.
uintptr_t graphics_slot16_copy_range(const void* first, const void* last,
                                      void* destination);
#endif
