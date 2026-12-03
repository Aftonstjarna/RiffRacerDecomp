// Behavioral recovery of Game.exe VA 0x598BA0.  See impl.hpp for the original
// evidence, caller list and object layout.
#include "impl.hpp"

namespace rr {
namespace vfs {

// Port integration points.  The original loads free from PE IAT slot 0x92D3A4
// and calls the inflateEnd helper at VA 0x5B57F0 directly.  A portable build
// must bind both to equivalent host behavior before calling the recovered
// routine.  Neither pointer is null-checked here, matching the original.
FreeFn free_storage = 0;
StreamReleaseFn stream_release = 0;

// Genuine thiscall member entry, matching the original ECX = record ABI.
//
// Original control flow and side-effect order:
//
//   1. Null record: EAX = ECX - 0x66 (-102); nothing is read or written.
//   2. Null storage at record+0x58: EAX = storage - 0x66 (-102); the record is
//      left intact and free is not called.
//   3. free(storage->buffer), then clear storage->buffer.  The clear happens
//      after the callback returns, so a callback observes the old pointer.
//   4. Re-read storage->inflate_initialized.  If non-zero, call inflateEnd on
//      storage+4.  The helper result is ignored.
//   5. Clear storage->inflate_initialized before freeing the storage.  A free
//      callback therefore observes the flag as zero.
//   6. free(storage), clear record->storage, return 0.
//
// Step 4 deliberately reloads the flag after the first free callback, and
// step 3 deliberately stores the cleared pointer after that callback, matching
// the original's instruction order.  The storage contents otherwise remain
// untouched.
int32_t VfsRecord::release_storage() {
    // The original tests ECX itself before reading +0x58.  The portable free
    // adapter below handles the documented null-ECX call without invoking a
    // member on null; this check keeps the member's full original contract.
    const uint32_t self = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this));
    if (self == 0) {
        return static_cast<int32_t>(self - 0x66u);
    }

    VfsRecordStorage* storage = this->storage;
    if (storage == 0) {
        // Original: lea eax,[esi-0x66] with esi still zero from [edi+0x58].
        return static_cast<int32_t>(reinterpret_cast<uintptr_t>(storage) - 0x66u);
    }

    free_storage(storage->buffer);
    storage->buffer = 0;

    if (storage->inflate_initialized != 0) {
        stream_release(&storage->stream);
    }
    storage->inflate_initialized = 0;

    free_storage(storage);
    this->storage = 0;
    return 0;
}

// Portable null-safe entry for tests and ports that model the original
// ECX-only function without a null C++ member call.
int32_t RIFF_VFS_CDECL vfs_record_storage_release(VfsRecord* record) {
    if (record == 0) {
        return static_cast<int32_t>(reinterpret_cast<uintptr_t>(record) - 0x66u);
    }
    return record->release_storage();
}

} // namespace vfs
} // namespace rr
