#ifndef RESOURCE_INDEX_ASSIGN_HPP
#define RESOURCE_INDEX_ASSIGN_HPP
#include <stdint.h>

// Pool begins at singleton +4 on the original 32-bit ABI. The helper owns
// the reverse map, free list and removal/compaction behavior.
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
ResourceSingleton* animation_resource_singleton_get();

struct ResourceIndexObject {
    uint8_t unknown_00[8];
    int32_t index;
    uint8_t unknown_0c[0x1d];
    uint8_t dirty;
    // The original consumes two stack arguments; the second is unused.
    void assign_index(const int32_t* source, uint32_t unused);
};
#endif
