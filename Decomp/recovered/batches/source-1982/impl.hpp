#ifndef WORKER_PAIR_VECTOR_HPP
#define WORKER_PAIR_VECTOR_HPP
#include <stdint.h>
#include <stddef.h>

// Original 32-bit layout: a pool string offset and an uninterpreted value.
struct WorkerPair { uint32_t name_offset; uint32_t value; };
struct WorkerPairVector {
    WorkerPair* begin;
    WorkerPair* end;
    WorkerPair* capacity_end;
    void reallocate(uint32_t capacity);
};

// Port integration points for the CRT and the pool helpers at 0x426a30 and
// 0x426be0. The pool base corresponds to the global at 0xbfcb38. The failure
// callback must not return, as in the original CRT failure path.
extern unsigned char* worker_pair_pool_base;
void* worker_pair_allocate(size_t bytes);
void worker_pair_deallocate(void* memory);
void worker_pair_allocation_failure();
void worker_pair_construct_name(uint32_t* slot, const char* text);
void worker_pair_release_name(uint32_t* slot);
#endif
