#ifndef RIFF_RESOURCE_NAME_FIND_HPP
#define RIFF_RESOURCE_NAME_FIND_HPP
#include <stdint.h>

// The original ECX points directly to a NUL-terminated character buffer.
struct ResourceName {
    int32_t find_worker();
};
struct ResourceNamePair { uint32_t offset; uint32_t value; };
// Layout of the worker singleton (32-bit); names and identity remain tentative.
struct WorkerResourceManager {
    uint8_t prefix[4];
    int16_t* handles;
    uint8_t unknown08[8];
    int16_t* reverse;
    uint8_t unknown14[20];
    ResourceNamePair* records;
    ResourceNamePair* records_end;
    uint8_t unknown30[4];
    int16_t count;
};
struct PooledName { uint32_t offset; uint32_t value; };

// Integration points: pool helpers 0x426a30 / 0x426be0, getter 0x417420,
// singleton 0xc0d3e0 and arena 0xbfcb38. ensure() models the repeated lazy
// singleton initialization. The bounds failure callback must not return.
extern unsigned char* find_name_arena;
extern WorkerResourceManager* find_name_singleton;
void find_name_make(PooledName* result, const char* name);
void find_name_release(PooledName* result);
WorkerResourceManager* find_name_get_manager();
WorkerResourceManager* find_name_ensure_singleton();
void find_name_bounds_failure();
#endif
