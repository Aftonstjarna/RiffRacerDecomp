#ifndef RIFF_WORKER_RESOURCE_STATE_UPDATE_HPP
#define RIFF_WORKER_RESOURCE_STATE_UPDATE_HPP

// Readable, non-byte-matching reconstruction of Game.exe VA 0x59efd0
// (RVA 0x19dfd0), 222 executable bytes.
//
// The original is a thiscall member routine with this in ECX and no stack
// arguments.  It walks a vector of resource-object pointers at list+4..list+8
// and advances each object's two-stage asynchronous state machine.  The vector
// end is re-read after every object, so callbacks may grow or shrink the range
// and the original loop follows the new size.  That dynamic count is preserved.
//
// The original compiler inlined the four-store completion block in both paths.
// The same block also exists as a separate thiscall method at VA 0x5c1060 and
// is reconstructed here as WorkerResource::commit_result().  The two helper
// calls at VA 0x5c1790 and VA 0x5c1d70 are larger routines outside this
// recovery scope; they remain explicit member-function dependencies rather
// than being guessed or expanded here.

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RIFF_RECOVERED_THISCALL
#endif

namespace riff_recovered {

static_assert(sizeof(void*) == 4, "original layout is 32-bit x86");

struct ResourceInterface;

// The embedded object at WorkerResource+0x08 uses vtable slots 0x08, 0x20 and
// 0x38.  Slot names below describe the control flow observed in the state
// update; they are not proven original identifier names.
typedef int (RIFF_RECOVERED_THISCALL *ResourceQueryFn)(ResourceInterface*);
typedef int (RIFF_RECOVERED_THISCALL *ResourcePollFn)(ResourceInterface*, int);

struct ResourceInterfaceVtable {
  uint32_t unknown_00;          // +0x00
  uint32_t unknown_04;          // +0x04
  ResourceQueryFn query_state;  // +0x08, no stack arguments
  uint32_t unknown_0c;          // +0x0c
  uint32_t unknown_10;          // +0x10
  uint32_t unknown_14;          // +0x14
  uint32_t unknown_18;          // +0x18
  uint32_t unknown_1c;          // +0x1c
  ResourcePollFn poll_transfer; // +0x20, one stack argument (the original pushes 0)
  uint32_t unknown_24;          // +0x24
  uint32_t unknown_28;          // +0x28
  uint32_t unknown_2c;          // +0x2c
  uint32_t unknown_30;          // +0x30
  uint32_t unknown_34;          // +0x34
  ResourceQueryFn result_code;  // +0x38, no stack arguments
};

struct ResourceInterface {
  const ResourceInterfaceVtable* vtable; // +0x00
};

static_assert(offsetof(ResourceInterfaceVtable, query_state) == 0x08,
              "original slot 0x08");
static_assert(offsetof(ResourceInterfaceVtable, poll_transfer) == 0x20,
              "original slot 0x20");
static_assert(offsetof(ResourceInterfaceVtable, result_code) == 0x38,
              "original slot 0x38");

// Layout observed from constructor 0x5c1090 and the 0xf4-byte allocation in
// 0x59ee40.  Only the fields touched by this routine are semantically typed;
// the string tail known from the constructor is represented as opaque storage
// so the test can still detect writes outside the observed fields.
struct WorkerResource {
  uint32_t main_vtable;           // +0x00, not used by this routine
  uint32_t unknown_04;            // +0x04
  ResourceInterface interface;    // +0x08
  uint8_t unknown_0c_to_63[0x58]; // +0x0c..+0x63
  int32_t state;                  // +0x64, 1 and 2 are handled
  uint8_t unknown_68_to_bf[0x58]; // +0x68..+0xbf
  uint32_t result_source;         // +0xc0
  uint32_t saved_result;          // +0xc4
  uint8_t unknown_c8_to_cf[8];    // +0xc8..+0xcf
  uint8_t completed;              // +0xd0
  uint8_t unknown_d1_to_d3[3];    // +0xd1..+0xd3
  int32_t result;                 // +0xd4
  uint32_t unknown_d8;            // +0xd8
  uint8_t unknown_dc_to_eb[16];   // +0xdc, inline string storage
  uint32_t unknown_ec;            // +0xec
  uint32_t unknown_f0;            // +0xf0, string capacity in the constructor

  // Original VA 0x5c1790: entered when state 1 reports status 3.  The original
  // then stores state 2.  Implementation is outside this recovery scope.
  void RIFF_RECOVERED_THISCALL begin_transfer();

  // Original VA 0x5c1d70: entered when state 2 reports status 1.  It leaves the
  // state field to that helper.  Implementation is outside this scope.
  void RIFF_RECOVERED_THISCALL continue_transfer();

  // The shared completion block, also present at original VA 0x5c1060.
  void RIFF_RECOVERED_THISCALL commit_result(int32_t value);
};

static_assert(offsetof(WorkerResource, interface) == 0x08, "interface offset");
static_assert(offsetof(WorkerResource, state) == 0x64, "state offset");
static_assert(offsetof(WorkerResource, result_source) == 0xc0, "source offset");
static_assert(offsetof(WorkerResource, saved_result) == 0xc4, "saved offset");
static_assert(offsetof(WorkerResource, completed) == 0xd0, "completion offset");
static_assert(offsetof(WorkerResource, result) == 0xd4, "result offset");
static_assert(offsetof(WorkerResource, unknown_d8) == 0xd8, "tail offset");
static_assert(sizeof(WorkerResource) == 0xf4, "original allocation size");

// The list object at global 0xc0055c is 16 bytes.  Its constructor 0x59ed70
// stores vtable 0xa05a40 at +0x00.  Only +0x04/+0x08 are read by this routine;
// +0x0c is the vector capacity and is untouched.
struct WorkerResourceList {
  uint32_t vtable;            // +0x00, manager vtable 0xa05a40
  WorkerResource** begin;     // +0x04
  WorkerResource** end;       // +0x08
  WorkerResource** capacity;  // +0x0c

  uint32_t RIFF_RECOVERED_THISCALL element_count() const;
  void RIFF_RECOVERED_THISCALL update();
};

static_assert(offsetof(WorkerResourceList, begin) == 0x04, "begin offset");
static_assert(offsetof(WorkerResourceList, end) == 0x08, "end offset");
static_assert(offsetof(WorkerResourceList, capacity) == 0x0c, "capacity offset");
static_assert(sizeof(WorkerResourceList) == 0x10, "observed list size");

}  // namespace riff_recovered

#endif
