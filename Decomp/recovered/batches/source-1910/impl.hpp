#ifndef RIFF_WORKER_BYTE_VECTOR_REALLOCATE_HPP
#define RIFF_WORKER_BYTE_VECTOR_REALLOCATE_HPP
#include <stdint.h>
#include <stddef.h>

// Allocation, failure and byte-moving operations are external integration
// dependencies. They correspond to the original CRT imports, and the failure
// handler normally throws. No assumption is made that it returns.
void* worker_byte_allocate(uint32_t bytes);
void worker_byte_allocation_failure();
void* worker_byte_move(void* destination, const void* source, size_t bytes);
void worker_byte_deallocate(void* allocation);

// On i386 these are the original three consecutive pointers at +0, +4, +8.
struct WorkerByteVector {
    uint8_t* begin;
    uint8_t* end;
    uint8_t* capacity_end;
    void reallocate(uint32_t capacity);
};
#endif
