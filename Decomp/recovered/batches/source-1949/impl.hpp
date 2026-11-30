#ifndef RECORD12_VECTOR_HPP
#define RECORD12_VECTOR_HPP
#include <stdint.h>
#include <stddef.h>

// Only the three 32-bit words are established; their individual meanings are unknown.
struct Record12 { uint32_t words[3]; };
struct Record12Vector {
    Record12 *begin;
    Record12 *end;
    Record12 *capacity_end;
    void reallocate(uint32_t capacity);
};

// Integration hooks model the original operator new/delete imports and the
// no-argument allocation-failure import. Failure ordinarily does not return.
extern "C" void *record12_allocate(size_t bytes);
extern "C" void record12_allocation_failure();
extern "C" void record12_deallocate(void *allocation);
#endif
