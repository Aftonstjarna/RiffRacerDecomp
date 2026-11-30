#ifndef RIFF_RESOURCE_NAME_INSERT_HPP
#define RIFF_RESOURCE_NAME_INSERT_HPP
#include <stdint.h>
#include <stddef.h>

// 0x41a790: ECX is the address of a terminated narrow name, not an object
// with known fields. Callers pass a character buffer directly in ECX.
struct ResourceName {
    int32_t insert();
};
struct PoolDescriptor { uint32_t offset; uint32_t references; };
struct ResourceManager; // pool object at singleton +4

// Integration points at 0x8f87c8, 0x8f8d7e, 0x426a30,
// 0x417420, 0x41bf60 and 0x426be0 respectively. The arena pointer is
// the original global 0xbfcb38. Allocation failure was not checked.
extern unsigned char* resource_name_arena;
void* resource_name_allocate(size_t bytes);
void resource_name_zero(void* destination, size_t bytes);
void resource_name_make(PoolDescriptor* descriptor, const char* name);
ResourceManager* resource_name_manager();
int32_t resource_name_manager_insert(ResourceManager*, PoolDescriptor*);
void resource_name_release(PoolDescriptor* descriptor);
#endif
