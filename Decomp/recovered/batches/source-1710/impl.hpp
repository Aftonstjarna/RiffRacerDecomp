#pragma once

// Readable reconstruction of the original resource-name handle constructor at
// VA 0x418010.  This is high-level, non-byte-matching source, not a copied
// instruction sequence.  The original routine is a one-stack-argument thiscall
// that returns its this pointer in EAX and stores a 32-bit resource handle at
// this[0].
//
// The original body delegates four operations to separately compiled helpers:
//   * narrow-string normalization at 0x41a110
//   * resource-name lookup at 0x419ec0
//   * resource-name insertion at 0x41a050
//   * resource-manager singleton access at 0x417270
// It then maps the handle through the manager's int16 map, finds the matching
// 8-byte record, and increments the record's dword reference count at +4.
// A temporary normalized string is released through operator delete only when
// its capacity is at least 16 (the heap form of the narrow-string object).
//
// The four helpers and the temporary release are explicit dependency
// interfaces here.  They are intentionally not re-implemented in this file:
// they are larger routines outside the assigned recovery scope.  A native port
// supplies these operations from its own resource system.

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RIFF_RECOVERED_THISCALL
#endif

namespace riff_recovered {

// Layout of the original MSVC narrow-string temporary.  Offsets are taken from
// the original normalizer and the selection sequence in the constructor:
//   +0x00  inline buffer, or a heap pointer when capacity >= 16
//   +0x10  length
//   +0x14  capacity
struct NarrowString32 {
  char storage[16];
  uint32_t length;
  uint32_t capacity;

  const char* c_str() const {
    return capacity >= 16
        ? *reinterpret_cast<char* const*>(storage)
        : storage;
  }
};

static_assert(sizeof(NarrowString32) == 0x18, "original narrow-string size");
static_assert(offsetof(NarrowString32, length) == 0x10, "original length offset");
static_assert(offsetof(NarrowString32, capacity) == 0x14, "original capacity offset");

// One resource-manager record.  The constructor only observes the dword at +4.
struct ResourceRecord32 {
  int32_t pool_offset;
  uint32_t reference_count;
};

static_assert(sizeof(ResourceRecord32) == 8, "original record stride");

// Manager fields reached by the constructor.  The original manager singleton
// returns a wrapper pointer W; the actual manager starts at W+4.  This struct
// models that manager base M.  The constructor reads M+0x00 (the int16 handle
// map) and M+0x24 (the record vector), exactly matching W+4 and W+0x28 in the
// original instructions.  Other fields document the observed layout but are
// not touched by this constructor.
struct ResourceManager32 {
  int16_t* index_map;                 // +0x00
  int16_t* index_map_end;             // +0x04
  int16_t* index_map_capacity;        // +0x08
  int16_t* record_index_map;          // +0x0c
  int16_t* record_index_map_end;      // +0x10
  int16_t* record_index_map_capacity; // +0x14
  uint16_t* free_records;             // +0x18
  uint16_t* free_records_end;         // +0x1c
  uint16_t* free_records_capacity;    // +0x20
  ResourceRecord32* records;          // +0x24
  ResourceRecord32* records_end;      // +0x28
  ResourceRecord32* records_capacity; // +0x2c
  uint32_t live_and_max_count;        // +0x30 (two 16-bit counters)
  uint32_t high_water_and_free;       // +0x34 (two 16-bit counters)
  char name[0x18];                    // +0x38, observed embedded name string
};

static_assert(offsetof(ResourceManager32, index_map) == 0x00, "manager map offset");
static_assert(offsetof(ResourceManager32, records) == 0x24, "manager records offset");
static_assert(offsetof(ResourceManager32, name) == 0x38, "manager name offset");
static_assert(sizeof(ResourceManager32) == 0x50, "manager observed size");

// Dependency interface.  The original calls these at fixed VAs; a Linux port
// binds them to its resource system.  The declarations are cdecl so the
// recovered method remains a normal C++ member.  The original helper ABIs are:
//   0x41a110 normalize: ECX=destination string, EDX=source name, EAX=destination
//   0x419ec0 lookup:    ECX=normalized name, EAX=handle or negative, no stack
//   0x41a050 insert:    ECX=normalized name, EAX=new handle, no stack
//   0x417270 manager:   no arguments, EAX=wrapper W; manager base is W+4
//   0x92d4b0 delete:    cdecl operator delete(void*), caller pops one word
extern "C" {
void riff_recovered_resource_name_normalize(NarrowString32* output,
                                            const char* name);
int32_t riff_recovered_resource_name_lookup(const char* normalized_name);
int32_t riff_recovered_resource_name_insert(const char* normalized_name);
ResourceManager32* riff_recovered_resource_manager_get();
void riff_recovered_release_temporary(void* heap_pointer);
}

// The original object is only four bytes.  This member models the original
// thiscall entry point (ECX=this, one stack argument, CALLEE pops 4, EAX=this).
class ResourceNameHandle {
 public:
  int32_t index;

  ResourceNameHandle* RIFF_RECOVERED_THISCALL construct(const char* name);
};

static_assert(sizeof(ResourceNameHandle) == 4, "original handle size");

}  // namespace riff_recovered
