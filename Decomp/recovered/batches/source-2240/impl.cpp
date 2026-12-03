#include "impl.hpp"

namespace rr {
namespace recovered {

// Game.exe VA 0x0055C910..0x0055C985 (117 bytes).
//
// Original control flow:
//   *primary = 0; *metadata_out = 0;                 // each only if non-null
//   if (!self) return -1;
//   if ((*(uint8_t*)(self + 0x6EE8) & 3) == 0) return 0;
//   self->decode_metadata_names();                   // ECX=self, ret ignored
//   if (primary != nullptr &&
//       (*(uint8_t*)(self + 0x6D50) & 2)) *primary = self+0x6EEC;
//   if (metadata_out != nullptr) *metadata_out = self+0x6F70;
//   self->metadata_state = (self->metadata_state & ~1u) | 2u;
//   return 0;
//
// The output zeroing precedes the null-decoder test.  The stream flag is read
// after the helper, and the state dword is re-read after the helper before the
// final rewrite; reusing the pre-call value would lose helper-made changes.
// The helper's result is not inspected, and the routine only returns -1 for a
// null decoder.  A null decoder still clears any non-null outputs.
int32_t decode_worker_name_buffers(AudioDecoder* self,
                                    void** primary,
                                    void** metadata_out) {
    if (primary != 0)
        *primary = 0;
    if (metadata_out != 0)
        *metadata_out = 0;
    if (self == 0)
        return -1;

    // The original instruction is `test BYTE PTR [esi+0x6EE8],3`, so only the
    // low byte participates.  Masking the 32-bit word with 3 is equivalent for
    // a valid object and keeps the full dword available for the later update.
    if ((self->metadata_state & 0x00000003u) == 0)
        return 0;

    self->decode_metadata_names();

    if (primary != 0 && (self->stream_flags & 0x00000002u) != 0)
        *primary = static_cast<void*>(self->name_storage);
    if (metadata_out != 0)
        *metadata_out = static_cast<void*>(self->metadata_structure);

    // Re-read after the helper call, exactly as the original does.
    self->metadata_state = (self->metadata_state & 0xFFFFFFFEu) | 0x00000002u;
    return 0;
}

}  // namespace recovered
}  // namespace rr
