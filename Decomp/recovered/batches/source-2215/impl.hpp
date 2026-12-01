#ifndef RIFF_RESOURCE_NAME_LOOKUP_HPP
#define RIFF_RESOURCE_NAME_LOOKUP_HPP
#include <stdint.h>

// Original 32-bit singleton layout; other manager fields remain opaque.
struct ResourceNameRecord { uint32_t arena_offset; uint32_t unknown; };
struct ResourceNameSingleton {
    uint8_t prefix[0x10];
    int16_t* dense_to_handle;
    uint8_t unknown[0x14];
    ResourceNameRecord* records;
    ResourceNameRecord* records_end;
    ResourceNameRecord* records_capacity;
    int16_t count;
};
// These are integration dependencies, not recovered by this task. The temporary
// handle allocates and releases a pooled arena slot, including for empty input.
struct ResourceNameTemporary {
    uint32_t offset;
    uint32_t unused;
    explicit ResourceNameTemporary(const char* name);
    ~ResourceNameTemporary();
};
ResourceNameSingleton* resource_name_singleton_get();
// Reads the already-published singleton without allocation.
ResourceNameSingleton* resource_name_singleton_current();
const char* resource_name_arena_base();
// Original bounds failure invokes a non-returning runtime diagnostic.
void resource_name_index_out_of_range();
struct ResourceNameInput { int32_t lookup() const; };
#endif
