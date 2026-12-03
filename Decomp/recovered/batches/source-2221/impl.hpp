#ifndef RIFF_DECODE_WORKER_DELETING_DESTRUCTOR_HPP
#define RIFF_DECODE_WORKER_DELETING_DESTRUCTOR_HPP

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

// Original narrow-string storage at +0x20.  Capacity +0x34 selects the heap
// member; capacities below 16 use the inline bytes.
union NarrowStorage {
    uint32_t heap;
    uint8_t inline_bytes[16];
};

// Partial 32-bit layout observed in constructor 0x48d6e0 and cleanup 0x48d800.
// Only fields touched by those two routines are named.  The bytes after +0x38
// are retained as opaque storage so that whole-object callers preserve them.
struct DecodeWorker {
    uint32_t vtable_address;   // +0x00 original vtable identity, not a host vptr
    uint32_t priority;         // +0x04
    uint32_t thread_handle;    // +0x08
    uint32_t thread_id;        // +0x0c
    uint8_t  unknown_10;       // +0x10 byte followed by three padding bytes
    uint8_t  unknown_11[3];
    uint32_t request_event;    // +0x14
    uint32_t idle_event;       // +0x18
    uint8_t  stop;             // +0x1c
    uint8_t  unknown_1d[3];
    NarrowStorage text;        // +0x20
    uint32_t text_size;        // +0x30
    uint32_t text_capacity;    // +0x34
    uint32_t unknown_38;       // +0x38..+0x4b
    uint32_t unknown_3c;
    uint32_t unknown_40;
    uint32_t unknown_44;
    uint32_t unknown_48;
    uint8_t  unknown_4c[0x200]; // +0x4c..+0x24b, opaque in this recovery

    // Original VA 0x48d7d0, vtable 0x9fbdf0 slot 0.  The explicit method gives
    // the correct i386 thiscall ABI (ECX=this, callee-pops one stack argument).
    DecodeWorker* RIFF_THISCALL scalar_deleting_destructor(uint32_t flags);
};

// The original deleting destructor calls the ordinary cleanup at 0x48d800 and
// the cdecl operator-delete import at 0x92d4b0.  A port binds these two
// dependencies; they are not part of this bounded recovery.
typedef void (RIFF_THISCALL *CleanupImport)(DecodeWorker*);
typedef void (RIFF_CDECL *DeleteImport)(void*);

extern CleanupImport decode_worker_cleanup;
extern DeleteImport decode_worker_delete;

static_assert(sizeof(void*) == 4, "the original ABI and layout are 32-bit");
static_assert(offsetof(DecodeWorker, thread_handle) == 0x08, "thread handle");
static_assert(offsetof(DecodeWorker, request_event) == 0x14, "request event");
static_assert(offsetof(DecodeWorker, idle_event) == 0x18, "idle event");
static_assert(offsetof(DecodeWorker, stop) == 0x1c, "stop flag");
static_assert(offsetof(DecodeWorker, text) == 0x20, "string storage");
static_assert(offsetof(DecodeWorker, text_size) == 0x30, "string size");
static_assert(offsetof(DecodeWorker, text_capacity) == 0x34, "string capacity");
static_assert(sizeof(DecodeWorker) == 0x24c, "observed partial layout");

} // namespace riff

#endif
