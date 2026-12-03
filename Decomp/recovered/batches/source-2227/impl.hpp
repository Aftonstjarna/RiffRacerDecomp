#ifndef RIFF_RESOURCE_POINTER_VECTOR_STORAGE_DISPOSE_HPP
#define RIFF_RESOURCE_POINTER_VECTOR_STORAGE_DISPOSE_HPP

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_RECOVERED_THISCALL __thiscall
#define RIFF_RECOVERED_CDECL __cdecl
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_RECOVERED_THISCALL __attribute__((thiscall))
#define RIFF_RECOVERED_CDECL __attribute__((cdecl))
#else
#define RIFF_RECOVERED_THISCALL
#define RIFF_RECOVERED_CDECL
#endif

namespace riff_recovered {

// Original Game.exe VA 0x4178f0 (RVA 0x178f0), 67 bytes.
//
// Eight-byte element observed in the resource pointer vector.  The first word
// is an offset into the shared resource-pool arena (0xbfcb38 plus a four-byte
// prefix); the second word is a reference count copied by other resource
// routines.  This disposal routine only consumes the first word through the
// pool-slot-release dependency and never reads or writes the second word.
struct ResourcePointerRecord {
    int32_t pool_offset;       // +0x00, zero means no pool allocation
    uint32_t reference_count;  // +0x04, untouched here
};

static_assert(sizeof(ResourcePointerRecord) == 8,
              "original resource pointer record stride");

// Three pointers, in the conventional MSVC vector layout.  The routine ignores
// capacity_end except to clear it after a successful deallocation.
struct ResourcePointerVector {
    ResourcePointerRecord* begin;         // +0x00
    ResourcePointerRecord* end;           // +0x04
    ResourcePointerRecord* capacity_end;  // +0x08

    // Genuine member function so the original ECX=this convention is retained.
    void RIFF_RECOVERED_THISCALL dispose();
};

static_assert(sizeof(ResourcePointerVector) == 12,
              "original pointer-vector layout requires 32-bit pointers");
static_assert(sizeof(void*) != 4 ||
                  offsetof(ResourcePointerVector, begin) == 0x00,
              "begin offset");
static_assert(sizeof(void*) != 4 ||
                  offsetof(ResourcePointerVector, end) == 0x04,
              "end offset");
static_assert(sizeof(void*) != 4 ||
                  offsetof(ResourcePointerVector, capacity_end) == 0x08,
              "capacity offset");

// Original scalar operator-delete import at IAT VA 0x92d4b0.  The embedding
// port supplies the binding; the original calls it with the vector's begin
// pointer even when the range is empty.
typedef void (RIFF_RECOVERED_CDECL *ScalarDelete)(void*);
extern ScalarDelete scalar_delete;

}  // namespace riff_recovered

// Original dependency call at VA 0x426be0 (accepted pool-slot-release).  The
// original enters it with ECX pointing to an eight-byte element, and the callee
// clears the element's pool offset while updating shared-arena metadata.  The
// recovered source keeps this as a normal C integration point so the same
// helper can be bound on both GCC and MSVC; its thiscall ABI belongs to the
// accepted helper, not to this declaration.  Arena management remains outside
// this bounded task.
extern "C" void
riff_recovered_pool_slot_release(riff_recovered::ResourcePointerRecord* slot);

#endif  // RIFF_RESOURCE_POINTER_VECTOR_STORAGE_DISPOSE_HPP
