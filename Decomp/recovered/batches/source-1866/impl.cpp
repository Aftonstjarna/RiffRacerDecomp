#include "impl.hpp"
#include <stddef.h>
extern "C" void* memmove(void*, const void*, size_t);

// VA 0x44e140. The original forwards the low 32 bits of count * 2 to
// memmove whenever count is nonzero, including when the product wraps to zero.
void* wide_move_elements(void* destination, const void* source, uint32_t count)
{
    if (count == 0)
        return destination;
    const uint32_t byte_count = count * uint32_t(2);
    return memmove(destination, source, byte_count);
}
