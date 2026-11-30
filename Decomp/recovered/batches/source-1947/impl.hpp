#ifndef WORKER_RECORD84_REALLOCATE_HPP
#define WORKER_RECORD84_REALLOCATE_HPP
#include <stdint.h>

// Three pointers at offsets 0, 4, 8 in the original 32-bit object.
// The meanings of individual 84-byte record fields remain unresolved.
struct WorkerRecord84Array {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    void reallocate(uint32_t capacity);
};

// Integration hooks for operator new, operator delete and std::_Xbad_alloc.
// The real failure function throws; it is not expected to return.
extern "C" void* worker_record84_allocate(uint32_t bytes);
extern "C" void worker_record84_deallocate(void* allocation);
extern "C" void worker_record84_bad_alloc();
#endif
