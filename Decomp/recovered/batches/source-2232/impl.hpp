#ifndef RR_RECOVERED_AUDIO_DECODE_FORMAT_STATE_HPP
#define RR_RECOVERED_AUDIO_DECODE_FORMAT_STATE_HPP

#include <stddef.h>
#include <stdint.h>

#ifndef RR_CDECL
#ifdef _MSC_VER
#define RR_CDECL __cdecl
#else
#define RR_CDECL
#endif
#endif

// MSVC already uses thiscall for x86 member functions.  Annotate the GCC i386
// build so the recovered member has the same ECX=this ABI as original 0x55cff0.
#ifndef RR_THISCALL
#ifdef _MSC_VER
#define RR_THISCALL
#elif defined(__i386__)
#define RR_THISCALL __attribute__((thiscall))
#else
#define RR_THISCALL
#endif
#endif

// Platform integration points for the two CRT imports used by the original
// decode-format reset at VA 0x55cff0:
//   [0x92d390] __iob_func, [0x92d38c] fprintf, and [0x8f8d7e] -> [0x92d484]
//   memset.  The reset passes __iob_func()+0x40 to fprintf as the stream.
extern "C" void* RR_CDECL rr_decode_iob_func(void);
extern "C" int RR_CDECL rr_decode_fprintf(void* stream, const char* format, ...);
extern "C" void* RR_CDECL memset(void* destination, int value, size_t count);

namespace rr {
namespace recovered {
namespace audio {

// Layout inferred from the original stores and reads.  The original routine
// names neither this object nor the members, so the non-observed gaps remain
// byte arrays.
#pragma pack(push, 1)
struct DecodeFormatState {
    // +0x00 (object+0x6da8): format id tested against 3 with a signed compare.
    int32_t format_id;
    // +0x04 (object+0x6dac): only bit 5 of the low byte is examined; when clear
    // and format_id >= 3 the original emits the "Disabling all formats" note.
    uint32_t flags;
    // +0x08..+0x1f: not touched by the reset.
    uint8_t unknown_08[0x18];
    // +0x20..+0x10f: 0xf0-byte table zeroed by the reset (the 12-entry
    // per-format table is visible in the neighbouring selector at 0x55d0e0).
    uint8_t format_table[0xf0];
};
#pragma pack(pop)

#pragma pack(push, 1)
struct AudioDecoder {
    // +0x0000..+0x6da7: surrounding decoder object is outside this routine.
    uint8_t unknown_00[0x6da8];
    // +0x6da8: embedded format-selection/state block reset by this method.
    DecodeFormatState format_state;
    // +0x6eb8..+0x6ed7: outside the 0xf0-byte clear extent.
    uint8_t unknown_6eb8[0x20];
    // +0x6ed8: status word written only by the impossible wrapped-pointer arm.
    int32_t last_error;

    // Genuine member method: MSVC x86 emits thiscall (this in ECX).
    int RR_THISCALL reset_format_state();
};
#pragma pack(pop)

enum : int32_t {
    // Status stored at +0x6ed8 on the wrapped-state-pointer failure arm.
    kFormatUnavailableStatus = 0x19
};

// Nullable adapter used by the original null-ECX early return and by callers
// that cannot express a null member invocation without undefined behaviour.
int reset_format_state(AudioDecoder* decoder);

} // namespace audio
} // namespace recovered
} // namespace rr

#endif
