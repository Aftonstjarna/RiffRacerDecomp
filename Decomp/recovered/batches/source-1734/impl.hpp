#pragma once

// Readable reconstruction of the original resource-manager insertion routine at
// VA 0x41BF60 (Game.exe SHA-256
// 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2).
//
// This is high-level, non-byte-matching source.  The original is a thiscall
// member function taking one 4-byte argument and returning the newly assigned
// 16-bit handle sign-extended in EAX.  The object is the resource manager at
// the address returned by the singleton wrapper plus four bytes (the same base
// used by resource-handle-remove and the resource-name code).
//
// Original field layout observed at this object (all offsets are byte offsets):
//   +0x00  vector<int16_t> handle_to_slot   (begin/end/capacity)
//   +0x0c  vector<int16_t> slot_to_handle   (begin/end/capacity)
//   +0x18  vector<int16_t> free_handles     (begin/end/capacity, a stack)
//   +0x24  vector<ResourceRecord> records   (begin/end/capacity, 8-byte items)
//   +0x30  uint16_t live_records            (next record slot / record count)
//   +0x32  uint16_t max_records             (signed high-water mark)
//   +0x34  uint16_t next_fresh_handle       (never-reused handle counter)
//   +0x38  embedded manager name string
//
// The argument points at an 8-byte descriptor { pool_offset, reference_count }.
// When the argument is not the destination record itself, the original frees
// the destination's old pool allocation, copies the source string from the
// shared arena, and copies the source reference count.  The destination slot is
// the old record count; the returned handle is either popped from the free-handle
// stack or taken from the fresh-handle counter.
//
// The four helper calls at 0x41C3A0 (record-vector growth), 0x41C300 (int16
// vector resize), 0x426BE0 (pool-slot release) and 0x426A30 (pool-string
// allocate) are larger routines outside this assigned scope.  They remain
// explicit dependency interfaces so a native port can bind its own resource
// pool and vector storage.

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RIFF_RECOVERED_THISCALL
#endif

#if defined(_MSC_VER)
#define RIFF_RECOVERED_NORETURN __declspec(noreturn)
#elif defined(__GNUC__)
#define RIFF_RECOVERED_NORETURN __attribute__((noreturn))
#else
#define RIFF_RECOVERED_NORETURN
#endif

namespace riff_recovered {

struct ResourceRecord {
  int32_t pool_offset;      // +0x00, offset into the shared pool arena
  uint32_t reference_count; // +0x04, copied from the source descriptor
};

static_assert(sizeof(ResourceRecord) == 8, "original record stride");

struct ResourceVector16 {
  int16_t* begin;
  int16_t* end;
  int16_t* capacity;
};

static_assert(sizeof(ResourceVector16) == 12, "original vector stride");

struct ResourceVector8 {
  ResourceRecord* begin;
  ResourceRecord* end;
  ResourceRecord* capacity;
};

static_assert(sizeof(ResourceVector8) == 12, "original vector stride");

struct ResourceManager {
  ResourceVector16 handle_to_slot;   // +0x00
  ResourceVector16 slot_to_handle;   // +0x0c
  ResourceVector16 free_handles;     // +0x18
  ResourceVector8 records;           // +0x24
  uint16_t live_records;             // +0x30
  uint16_t max_records;              // +0x32
  uint16_t next_fresh_handle;        // +0x34
  uint16_t unused_0x36;              // +0x36
  char name[0x18];                   // +0x38, observed embedded name storage

  // Models the original thiscall entry point: ECX=this, one stack argument,
  // callee pops four bytes, EAX is the sign-extended handle.
  int32_t RIFF_RECOVERED_THISCALL insert(const ResourceRecord* source);
};

static_assert(offsetof(ResourceManager, handle_to_slot) == 0x00,
              "handle map offset");
static_assert(offsetof(ResourceManager, slot_to_handle) == 0x0c,
              "slot map offset");
static_assert(offsetof(ResourceManager, free_handles) == 0x18,
              "free-handle stack offset");
static_assert(offsetof(ResourceManager, records) == 0x24, "records offset");
static_assert(offsetof(ResourceManager, live_records) == 0x30,
              "record count offset");
static_assert(offsetof(ResourceManager, max_records) == 0x32,
              "high-water offset");
static_assert(offsetof(ResourceManager, next_fresh_handle) == 0x34,
              "fresh-handle counter offset");
static_assert(offsetof(ResourceManager, name) == 0x38, "name offset");
static_assert(sizeof(ResourceManager) == 0x50, "observed manager prefix");

// Dependency interfaces.  These correspond to the four original helper VAs but
// are declared as ordinary C functions so the recovered member remains portable.
// A native port supplies its own vector and resource-pool implementations.
extern "C" {
void riff_recovered_record_vector_resize(ResourceVector8* vector,
                                          int32_t new_size);
void riff_recovered_u16_vector_resize(ResourceVector16* vector,
                                       int32_t new_size,
                                       int16_t fill_value);
void riff_recovered_pool_slot_release(ResourceRecord* slot);
void riff_recovered_pool_string_allocate(ResourceRecord* slot,
                                          const char* text);

// Original global at VA 0xBFCB38: base of the shared pool arena.  The original
// reads it here, adds four bytes, and adds the temporary descriptor's offset.
extern unsigned char* riff_recovered_pool_arena;

// Original nonreturning CRT bounds/assert import at IAT VA 0x92D16C.  The
// shipped code passes the fixed message at 0x999EC8; invalid manager state is
// outside the recovered normal-path contract.
RIFF_RECOVERED_NORETURN void riff_recovered_bounds_failure();
}

}  // namespace riff_recovered

