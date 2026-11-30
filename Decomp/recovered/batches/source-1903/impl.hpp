#ifndef WORKER_RESOURCE_HANDLE_SET_HPP
#define WORKER_RESOURCE_HANDLE_SET_HPP
#include <stdint.h>

// Original 32-bit singleton layout. The pool starts at singleton +4.
struct ResourceRecord { uint32_t name_offset; uint32_t references; };
struct ResourcePool {
    int16_t* handle_to_dense;
    int16_t* handle_to_dense_end;
    int16_t* handle_to_dense_capacity;
    int16_t* dense_to_handle;
    int16_t* dense_to_handle_end;
    int16_t* dense_to_handle_capacity;
    int16_t* free_handles;
    int16_t* free_handles_end;
    int16_t* free_handles_capacity;
    ResourceRecord* records;
    ResourceRecord* records_end;
    ResourceRecord* records_capacity;
    int16_t live_count;
    void remove(int32_t handle);
};
struct ResourceSingleton { uint8_t prefix[4]; ResourcePool pool; };
struct ResourceHandle { int32_t value; };
struct WorkerResource {
    uint8_t unknown_00[12];
    WorkerResource* next; // bitmap helper chain link, original +0x0c
    uint8_t unknown_10[20];
    int32_t handle;      // original +0x24
    void set_handle(const ResourceHandle& source);
};
// Engine dependencies, retained as interfaces rather than recovered here.
ResourceSingleton* worker_resource_manager_get();
void worker_resource_mark_chain(WorkerResource* object);
#endif
