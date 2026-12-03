#ifndef RIFF_RESOURCE_INSTANCE_DESTRUCTOR_HPP
#define RIFF_RESOURCE_INSTANCE_DESTRUCTOR_HPP

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#define RIFF_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_CDECL __attribute__((cdecl))
#else
#define RIFF_THISCALL
#define RIFF_CDECL
#endif

namespace rr {
namespace resource {

// One eight-byte pool record.  The first word is an arena-relative offset to
// the record's name; zero means the empty string.  The second word is the
// reference count observed by the original destructor at 0x4533a0.
struct PoolRecord {
    uint32_t name_offset; // +0x00
    uint32_t references;  // +0x04
};

// Handle-removal manager reached at 0x41c090.  The original destructor passes
// ECX = singleton + 4, so this structure begins at the singleton's +0x04.
// The three-pointer arrays and the eight-byte records are the layout used by
// that helper; only these fields are named.
struct IndexPool {
    int16_t* handle_to_dense;          // +0x00
    int16_t* handle_to_dense_end;      // +0x04
    int16_t* handle_to_dense_capacity; // +0x08
    int16_t* dense_to_handle;          // +0x0c
    int16_t* dense_to_handle_end;      // +0x10
    int16_t* dense_to_handle_capacity; // +0x14
    int16_t* free_handles;             // +0x18
    int16_t* free_handles_end;         // +0x1c
    int16_t* free_handles_capacity;    // +0x20
    PoolRecord* records;               // +0x24
    PoolRecord* records_end;           // +0x28
    PoolRecord* records_capacity;      // +0x2c
    int16_t live_count;                // +0x30

    // Engine dependency: release one live handle through the original
    // 0x41c090 removal helper.  The test binds this to that accepted helper.
    void remove(int32_t handle);
};

// The lazy singleton returned by 0x4171e0 is 0x58 bytes.  The four-byte prefix
// precedes the pool selected by ECX = singleton + 4.
struct PoolSingleton {
    uint32_t unknown_prefix; // +0x00
    IndexPool pool;          // +0x04
    uint8_t trailing[0x58 - 4 - sizeof(IndexPool)];
};

// Resource instance layout observed at 0x4533a0.  The vbtable pointer at +4
// points at a signed displacement table; its second word (vbtable[1]) is the
// displacement from object+4 to the virtual-base vptr.  For the original
// layout that displacement is 0x10 and the secondary base is at +0x14.
struct ResourceInstance {
    uint32_t primary_vtable_address;   // +0x00
    int32_t* virtual_base_offsets;     // +0x04
    int32_t slot;                      // +0x08, -1 means no handle
    uint32_t unknown_0c;               // +0x0c
    uint32_t unknown_10;               // +0x10
    uint32_t secondary_vtable_address; // +0x14
    uint8_t tail[0x28];                // storage beyond the secondary vptr

    // Original non-deleting destructor body at VA 0x4533a0.  The original is
    // a thiscall member with ECX = ResourceInstance and no stack arguments.
    void RIFF_THISCALL destroy();
};

// Port hooks for the two engine dependencies.  The original calls fixed
// addresses 0x4171e0 and 0x41c090; a port supplies its own manager getter and
// thiscall release operation.  The test binds them to the accepted original
// helpers so both sides use the same dependencies.
PoolSingleton* RIFF_CDECL worker_resource_pool_get();

#if defined(__i386__) || defined(_M_IX86)
static_assert(sizeof(IndexPool) == 0x34, "observed pool layout");
static_assert(sizeof(PoolSingleton) == 0x58, "observed singleton size");
static_assert(offsetof(ResourceInstance, secondary_vtable_address) == 0x14,
              "observed secondary-base offset");
static_assert(offsetof(ResourceInstance, slot) == 0x08,
              "observed handle offset");
#endif

} // namespace resource
} // namespace rr

#endif
