#ifndef RR_RECOVERED_DECODE_WORKER_NAME_BUFFERS_HPP
#define RR_RECOVERED_DECODE_WORKER_NAME_BUFFERS_HPP

#include <stddef.h>
#include <stdint.h>

// Riff Racer original Game.exe
// SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
//
// Assigned routine: VA 0x0055C910 (RVA 0x15C910), 117 bytes ending at the
// plain RET at 0x0055C984; the following INT3 padding is not part of it.
// The original entry is the game's internal register convention, not C++
// thiscall or MSVC fastcall:
//   ECX = decoder object (or null)
//   EDX = primary out-parameter pointer (or null)
//   [ESP+4] = metadata out-parameter pointer (or null), caller-cleaned
//   EAX = result: -1 for a null decoder, otherwise 0
// The portable entry below reproduces the operation; integration with the
// original call site at 0x004F89E8 needs a small register-convention adapter.
//
// This is a partial layout of the 0x6FC8-byte decoder object established by the
// accepted decode-worker factory at 0x0055BE40. Unknown bytes are opaque.
#ifdef _MSC_VER
#define RR_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RR_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RR_RECOVERED_THISCALL
#endif

namespace rr {
namespace recovered {

struct AudioDecoder {
    // Everything below +0x6D50, except the fields named here, is outside this
    // 117-byte recovery extent and remains opaque.
    uint8_t unknown_0000[0x6D50];

    // Observed as a flags word; the original tests only bit 1 of its low byte.
    uint32_t stream_flags;                    // +0x6D50

    uint8_t unknown_6D54[0x6EE8 - 0x6D54];

    // Lazy metadata state.  The original tests only bits 0 and 1 of the low
    // byte, then rewrites the full dword as (old & ~1) | 2.
    uint32_t metadata_state;                  // +0x6EE8

    // Primary name storage returned through the EDX out-parameter when
    // stream_flags bit 1 is set.  The accepted name-free caller uses
    // substrings at +3 and +0x21 of this region; the full layout is opaque.
    uint8_t name_storage[0x6F70 - 0x6EEC];    // +0x6EEC

    // Start of the decoded metadata structure returned through the stack
    // out-parameter.  Fields beyond this start are outside this extent.
    uint8_t metadata_structure[0x6FC8 - 0x6F70]; // +0x6F70

    // Integration dependency, original VA 0x0058B720: thiscall, no arguments,
    // plain RET.  It rebuilds the metadata tag pointers (TIT2/TALB/TPE1/TYER/
    // TCON) at +0x6F74..+0x6F88 and is not recovered by this slice.  Its return
    // value is ignored by the assigned routine.
    void RR_RECOVERED_THISCALL decode_metadata_names();
};

static_assert(offsetof(AudioDecoder, stream_flags) == 0x6D50,
              "stream flag offset");
static_assert(offsetof(AudioDecoder, metadata_state) == 0x6EE8,
              "metadata state offset");
static_assert(offsetof(AudioDecoder, name_storage) == 0x6EEC,
              "primary name storage offset");
static_assert(offsetof(AudioDecoder, metadata_structure) == 0x6F70,
              "metadata structure offset");
static_assert(sizeof(AudioDecoder) == 0x6FC8, "known decoder extent");

// Original VA 0x0055C910.  Clears both optional outputs, rejects a null
// decoder with -1, and otherwise returns 0.  When either low state bit is set
// it refreshes the metadata through 0x0058B720, publishes the two internal
// addresses, and marks the state decoded (bit 1 set, bit 0 cleared) while
// preserving bits 2..31 of the value read back after the helper.
int32_t decode_worker_name_buffers(AudioDecoder* self,
                                    void** primary,
                                    void** metadata_out);

}  // namespace recovered
}  // namespace rr

#endif  // RR_RECOVERED_DECODE_WORKER_NAME_BUFFERS_HPP
