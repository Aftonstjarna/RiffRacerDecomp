#ifndef WORKER_RECORD32_REALLOCATE_HPP
#define WORKER_RECORD32_REALLOCATE_HPP
#include <stdint.h>

// The original x86 container is three consecutive pointers. Individual record
// fields are unresolved; each occupies 32 bytes. Capacity is in records.
struct WorkerRecord32Array {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    void reallocate(uint32_t capacity);
};

// Port integration points: operator new, operator delete, and std::_Xbad_alloc.
// The latter normally throws and does not return; implementations may throw.
extern "C" void* worker_record32_allocate(uint32_t bytes);
extern "C" void worker_record32_deallocate(void* allocation);
extern "C" void worker_record32_bad_alloc();
#endif
