#ifndef GRAPHICS_VECTOR_ALLOCATE_HPP
#define GRAPHICS_VECTOR_ALLOCATE_HPP
#include <stdint.h>
#include <stddef.h>

// The element formats are opaque; the first three machine words are the
// vector's begin, used-end and allocation-end. The original ABI is i386.
struct GraphicsSlot16Vector {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    void allocate(uint32_t count);
};
struct GraphicsRecord68Vector {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    void allocate(uint32_t count);
};

// Integration points corresponding to operator new, operator delete and the
// non-returning allocation-failure import. Their implementation belongs to the
// platform/CRT layer. A returning failure hook follows the original fallthrough.
extern "C" void* graphics_vector_new(uint32_t bytes);
extern "C" void graphics_vector_delete(void* ptr);
extern "C" void graphics_vector_allocation_failure();
#endif
