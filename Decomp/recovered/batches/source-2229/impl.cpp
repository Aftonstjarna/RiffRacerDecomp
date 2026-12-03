#include "impl.hpp"

namespace rr {
namespace vfs {

CloseHandleFn close_handle = 0;
FreeFn free_storage = 0;

// Game.exe VA 0x598770, 73 bytes.
//
// Observed control flow:
//   1. Null ECX returns ECX-0x66 (0xFFFFFF9A, -102) and touches nothing.
//   2. If [record+0x58] is non-null, call the storage-release helper at
//      0x598BA0 with ECX still equal to record.  Its result is ignored.
//   3. inner = [record+0x00].
//   4. CloseHandle(inner+0x3C), then CloseHandle(inner+0x00).
//   5. free(inner+0x6C), free(inner+0x70), free(inner), free(record).
//   6. Return 0.  The record and inner pointers are not null-checked after
//      the initial record check, and all four free calls are unconditional.
//
// The two CloseHandle calls are stdcall and pop their own arguments.  The four
// free calls are cdecl; the original removes their 16 argument bytes once at
// 0x5987B0.  Expressing the calls in C++ preserves that side-effect order.
int32_t vfs_record_dispose(VfsRecord* record) {
    const uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(record));
    if (address == 0) {
        return static_cast<int32_t>(address - 0x66u);
    }

    if (record->storage != 0) {
        vfs_record_storage_release(record);
    }

    VfsRecordInner* inner = record->inner;

    close_handle(inner->secondary_handle);
    close_handle(inner->file_handle);

    free_storage(inner->buffer_6c);
    free_storage(inner->buffer_70);
    free_storage(inner);
    free_storage(record);

    return 0;
}

int32_t VfsRecord::dispose() {
    return vfs_record_dispose(this);
}

} // namespace vfs
} // namespace rr
