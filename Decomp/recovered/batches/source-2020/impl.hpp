#ifndef WORKER_RECORD12_RANGE_DESTROY_HPP
#define WORKER_RECORD12_RANGE_DESTROY_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif

// i386 layouts observed at 0x41db40; names describe use, not original types.
struct WorkerPoolRecord { uint32_t name_offset; uint32_t references; };
struct WorkerResourcePool {
    int16_t* handle_to_dense;
    int16_t* handle_to_dense_end;
    int16_t* handle_to_dense_capacity;
    int16_t* dense_to_handle;
    int16_t* dense_to_handle_end;
    int16_t* dense_to_handle_capacity;
    int16_t* free_handles;
    int16_t* free_handles_end;
    int16_t* free_handles_capacity;
    WorkerPoolRecord* records;
    WorkerPoolRecord* records_end;
    WorkerPoolRecord* records_capacity;
    int16_t live_count;
    void remove(int32_t handle);
};
struct WorkerPoolSingleton { uint8_t prefix[4]; WorkerResourcePool pool; };
// Integration dependency: lazy singleton getter at 0x4171e0. It constructs
// the 0x58-byte singleton as needed; pool.remove is the helper at 0x41c090.
WorkerPoolSingleton* worker_resource_pool_get();

struct WorkerRefBase;
typedef void (RIFF_THISCALL *WorkerDeletingDestructor)(WorkerRefBase*, unsigned);
struct WorkerRefVtable { WorkerDeletingDestructor deleting_destructor; };
struct WorkerRefBase { WorkerRefVtable* vtable; uint32_t references; };
struct WorkerRecord12 {
    uint32_t opaque;
    int32_t handle;
    void* object;
};
// The original uses ECX=first, EDX=last (internal fastcall), no stack args.
// Expose a portable adapter; the original is only declared in the test.
void worker_record12_range_destroy(WorkerRecord12* first, WorkerRecord12* last);
#endif
