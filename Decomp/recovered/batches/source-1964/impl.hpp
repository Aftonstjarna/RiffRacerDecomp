#ifndef WORKER_RECORD12_HPP
#define WORKER_RECORD12_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RECORD_THISCALL __thiscall
#elif defined(__i386__)
#define RECORD_THISCALL __attribute__((thiscall))
#else
#define RECORD_THISCALL
#endif

// Original pool is 32-bit; only fields accessed by this method are modeled.
struct WorkerPoolEntry { uint32_t value; uint32_t references; };
struct WorkerPool {
    uint32_t unknown0;
    int16_t* handle_to_index; // +4
    uint8_t unknown08[0x20];
    WorkerPoolEntry* entries; // +0x28
};
// Provided by the engine. The getter may create the singleton, and removal is
// a thiscall operation on the resource manager beginning at pool +4.
WorkerPool* worker_record_pool_get();
struct WorkerResourceManager {
    void remove(int32_t handle);
};

struct WorkerRecord12 {
    uint32_t unknown0;
    int32_t handle;
    void* reference;
    void destroy_one();
};
#endif
