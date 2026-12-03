#ifndef RIFF_RESOURCE_INSTANCE_DELETING_DESTRUCTOR_THUNK_HPP
#define RIFF_RESOURCE_INSTANCE_DELETING_DESTRUCTOR_THUNK_HPP

#include <stdint.h>
#include <stddef.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#define RIFF_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_CDECL __attribute__((cdecl))
#else
#define RIFF_THISCALL
#define RIFF_CDECL
#endif

namespace riff {

struct ResourceInstance;

// Secondary-base subobject embedded at +0x14 in ResourceInstance.  The
// original vtable at 0x9fa50c has the scalar deleting destructor at slot 0.
struct ResourceInstanceSecondary {
    uint32_t vtable_address; // original 32-bit vtable identity, not a host vptr
    ResourceInstance* RIFF_THISCALL scalar_deleting_destructor(uint32_t flags);
};

// Only the fields observed by the destructor called from the thunk are named.
// The vbtable's signed +4 entry selects the secondary base: with the original
// layout it is 0x10, so the secondary subobject starts at object + 0x14.
struct ResourceInstance {
    uint32_t primary_vtable_address;          // +0x00
    int32_t* virtual_base_offsets;            // +0x04
    int32_t slot;                             // +0x08, -1 means none
    uint32_t unknown_0c;                      // +0x0c
    uint32_t unknown_10;                      // +0x10
    ResourceInstanceSecondary secondary;      // +0x14
};

// Port integration binds these to the original call targets.  The original
// thunk calls the separate destructor at 0x4533a0 and the cdecl operator delete
// import at 0x92d4b0.  Binding the destructor also keeps this translation unit
// free of a non-member __thiscall declaration, which MSVC does not accept.
typedef void (RIFF_THISCALL *DestructorImport)(ResourceInstance*);
typedef void (RIFF_CDECL *DeleteImport)(void*);
extern DestructorImport resource_instance_destructor;
extern DeleteImport resource_instance_delete;

static_assert(sizeof(void*) == 4, "original layout is 32-bit");
static_assert(offsetof(ResourceInstance, secondary) == 0x14,
              "secondary-base offset observed through the original vbtable");

} // namespace riff

#endif
