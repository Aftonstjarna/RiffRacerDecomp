#include "impl.hpp"

namespace rr {
namespace recovered {
namespace audio {

namespace {
// The original reaches memset through an import thunk at 0x8f8d7e and the PE
// IAT slot 0x92d484.  A volatile function pointer keeps this an indirect call
// in the recovered source instead of allowing the compiler to inline the clear.
typedef void* (RR_CDECL *MemsetFunction)(void*, int, size_t);
MemsetFunction volatile rr_memset_import = &memset;
} // namespace

int reset_format_state(AudioDecoder* decoder) {
    if (decoder == 0) {
        // Original: test ecx,ecx; jne entry; or eax,-1; ret
        return -1;
    }

    // The original computes LEA ESI,[ECX+0x6da8] in 32-bit arithmetic and then
    // tests ESI for zero.  Model the same wrapping calculation so the
    // otherwise-unreachable failure arm has identical semantics.
    const uintptr_t base = reinterpret_cast<uintptr_t>(decoder);
    const uintptr_t state_address = base + 0x6da8u;
    if (state_address == 0u) {
        int32_t* const error = reinterpret_cast<int32_t*>(base + 0x6ed8u);
        *error = kFormatUnavailableStatus;
        return -1;
    }

    DecodeFormatState* const state =
        reinterpret_cast<DecodeFormatState*>(state_address);

    // Original tests BYTE PTR [ESI+4],0x20 (only bit 5 of the low byte) and
    // compares DWORD PTR [ESI],3 with a signed jl before printing.  Read one
    // byte here too so the access width matches the original instruction.
    const unsigned char quiet_flags =
        reinterpret_cast<const unsigned char*>(state)[4];
    if (((quiet_flags & 0x20u) == 0u) && state->format_id >= 3) {
        const uintptr_t streams =
            reinterpret_cast<uintptr_t>(rr_decode_iob_func());
        const uintptr_t stream = streams + 0x40u; // stderr slot selection
        rr_decode_fprintf(reinterpret_cast<void*>(stream),
                          "Note: Disabling all formats.\n");
    }

    // Original: push 0xf0; lea eax,[esi+0x20]; push 0; push eax; call memset
    rr_memset_import(state->format_table, 0, sizeof(state->format_table));
    return 0;
}

int AudioDecoder::reset_format_state() {
    return rr::recovered::audio::reset_format_state(this);
}

} // namespace audio
} // namespace recovered
} // namespace rr
