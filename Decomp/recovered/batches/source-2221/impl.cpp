#include "impl.hpp"

namespace riff {
CleanupImport decode_worker_cleanup = 0;
DeleteImport decode_worker_delete = 0;
} // namespace riff

namespace riff {

// Original VA 0x48d7d0..0x48d7f1, 34 bytes.  First run the non-deleting
// destructor body at 0x48d800, then release the full object only when bit 0 of
// the stack flags byte is set, and return the same pointer in either case.
DecodeWorker* RIFF_THISCALL DecodeWorker::scalar_deleting_destructor(uint32_t flags) {
    decode_worker_cleanup(this);

    if (flags & 1u)
        decode_worker_delete(this);

    return this; // Pointer value only; storage may already have been released.
}

} // namespace riff
