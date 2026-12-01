#ifndef RIFF_RESOURCE_NAME_FIND_HPP
#define RIFF_RESOURCE_NAME_FIND_HPP
#include <stdint.h>

// 0x41a9a0: ECX points directly to a NUL-terminated narrow name.
// Its actual C++ type is unknown; this member represents that ABI.
struct ResourceName {
    int32_t find();
};
struct ResourceNameDescriptor { uint32_t offset; uint32_t unused; };
struct ResourceNameEntry { uint32_t offset; uint32_t value; };
// Original 32-bit singleton layout, with fields not used here kept opaque.
struct ResourceNameManager {
    unsigned char unknown00[0x10];
    int16_t* values;
    unsigned char unknown14[0x14];
    ResourceNameEntry* entries;
    ResourceNameEntry* entries_end;
    unsigned char unknown30[4];
    int16_t count;
};
// The original pool temporary may initialize the arena, and release mutates it.
// The singleton accessor may construct the manager. Bounds failure at 0x41ab22
// is a nonreturning runtime error, supplied by the integration environment.
void resource_name_temporary_make(ResourceNameDescriptor*, const char*);
void resource_name_temporary_release(ResourceNameDescriptor*);
ResourceNameManager* resource_name_get_manager();
const unsigned char* resource_name_get_arena();
void resource_name_bounds_failure();
#endif
