#pragma once
// Behavioral recovery of Game.exe VA 0x5b57f0 (RVA 0x1b47f0).
//
// Evidence summary:
//   * The accepted reference at /reference/Decomp/native/vfs_callback_release_5b57f0.S
//     shows a one-argument ecx method: check this, this+0x1c, this+0x24, then
//     optionally call the +0x24 callback with (this+0x28, record+0x34), call the
//     callback again with (this+0x28, record), clear this+0x1c, and return 0.
//     All failure exits return 0xfffffffe (-2 / Z_STREAM_ERROR).
//   * Original callers are 0x598bd4 (with ecx = storage+4) and 0x5c22ed (with a
//     stack-resident object).  The latter also contains an inlined copy at
//     0x5c233f using exactly the same +0x1c/+0x24/+0x28 and record+0x34 fields.
//   * The layout and call sequence match 32-bit zlib's z_stream and
//     inflateEnd: state +0x1c, zalloc +0x20, zfree +0x24, opaque +0x28;
//     the zlib 1.2.8 version string is present at VA 0x9f8254 and the state
//     allocation in the related initializer is 0x1bcc bytes.  The pointer at
//     state+0x34 is the sliding window (see updatewindow-like code at 0x5b3fa0).
//     The original source's exact member names are not recoverable, so the
//     portable names below describe the observed z_stream/inflate_state roles.
//
// This is a high-level, non-byte-matching recovery.  It deliberately keeps the
// original's late field reloads: a freeing callback may mutate the stream, and
// the second free must observe the mutated zfree/opaque/state values.

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define RR_RECOVERED_CDECL __cdecl
#else
#define RR_RECOVERED_CDECL __attribute__((cdecl))
#endif

namespace rr {
namespace recovered {
namespace zlib {

typedef void* (RR_RECOVERED_CDECL *AllocFunc)(void* opaque, unsigned item_count, unsigned item_size);
typedef void (RR_RECOVERED_CDECL *FreeFunc)(void* opaque, void* address);

// The original inflate_state is 0x1bcc bytes.  inflateEnd only observes the
// sliding-window pointer at +0x34, so the recovery models the opaque prefix and
// that one field rather than inventing the rest of the state layout.
struct InflateState {
    uint8_t reserved_00[0x34];
    void* window; // +0x34
};

// 32-bit z_stream layout.  Offsets are fixed by the original ABI; the first
// seven words are untouched by this routine but are retained for readability.
struct ZStream {
    uint8_t* next_in;   // +0x00
    uint32_t avail_in;  // +0x04
    uint32_t total_in;  // +0x08
    uint8_t* next_out;  // +0x0c
    uint32_t avail_out; // +0x10
    uint32_t total_out; // +0x14
    char* msg;               // +0x18
    InflateState* state;     // +0x1c
    AllocFunc zalloc;        // +0x20
    FreeFunc zfree;          // +0x24
    void* opaque;            // +0x28

    // Original entry point.  The member form models the original ecx=this ABI.
    int inflateEnd();

    // Nullable form used by tests and callers that must preserve the original
    // explicit null-this check without invoking C++ null-member UB.
    static int inflateEndNullable(ZStream* stream);
};

static_assert(sizeof(void*) == 4, "the recovered layout is the original 32-bit x86 layout");
static_assert(offsetof(ZStream, state) == 0x1c, "z_stream.state offset");
static_assert(offsetof(ZStream, zalloc) == 0x20, "z_stream.zalloc offset");
static_assert(offsetof(ZStream, zfree) == 0x24, "z_stream.zfree offset");
static_assert(offsetof(ZStream, opaque) == 0x28, "z_stream.opaque offset");
static_assert(sizeof(ZStream) == 0x2c, "z_stream size");
static_assert(offsetof(InflateState, window) == 0x34, "inflate_state.window offset");

} // namespace zlib
} // namespace recovered
} // namespace rr
