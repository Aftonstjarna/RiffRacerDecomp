#ifndef RIFF_VFS_RECORD_DISPOSE_HPP
#define RIFF_VFS_RECORD_DISPOSE_HPP

#include <stddef.h>
#include <stdint.h>

// Recovery of Game.exe VA 0x598770 (73 bytes, RVA 0x198770).
//
// The original is a thiscall member: ECX receives the VFS record, no stack
// arguments are passed, and the routine returns an int32_t in EAX.  It is a
// closed function entered by four direct calls in the secondary archive
// loader at 0x55EA17, 0x55EA1E, 0x55F073 and 0x55F07E.  The loader also
// inlines the same cleanup sequence at 0x55F1D5..0x55F21F, which independently
// confirms the field offsets and call order used here.
//
// Only the fields touched by that routine are named.  The surrounding bytes
// belong to the archive/VFS subsystem and remain opaque.

#ifdef _MSC_VER
#define RIFF_VFS_STDCALL __stdcall
#define RIFF_VFS_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_VFS_STDCALL __attribute__((stdcall))
#define RIFF_VFS_CDECL __attribute__((cdecl))
#else
#define RIFF_VFS_STDCALL
#define RIFF_VFS_CDECL
#endif

namespace rr {
namespace vfs {

// CloseHandle is imported at 0x92D0D4 and is one-argument stdcall.
typedef int32_t (RIFF_VFS_STDCALL *CloseHandleFn)(uint32_t handle);
// free is imported at 0x92D3A4 and is one-argument cdecl.
typedef void (RIFF_VFS_CDECL *FreeFn)(void* block);

// Port integration must bind these to the host equivalents.  The original
// loads each import once and calls it for every listed field, with no null
// filtering.  Keeping the two imports separate preserves the original order
// and ownership behaviour.
extern CloseHandleFn close_handle;
extern FreeFn free_storage;

// The object allocated by VA 0x598420 is 0x78 bytes (malloc(0x78) at
// 0x598439).  +0x00 and +0x3C are the two CreateFileW handles; +0x6C and
// +0x70 are the two 0x20100-byte malloc buffers.  The exact purpose of
// +0x3C (created with access 0x40000080 instead of 0x80000000) is not
// established by the dispose routine.
struct VfsRecordInner {
    uint32_t file_handle;         // 0x00
    uint32_t opaque04[0x0e];      // 0x04..0x3B
    uint32_t secondary_handle;    // 0x3C
    uint32_t opaque40[0x0b];      // 0x40..0x6B
    void* buffer_6c;              // 0x6C
    void* buffer_70;              // 0x70
    uint32_t opaque74;            // 0x74
};

// The outer record is 0x60 bytes; VA 0x598720 clones exactly 0x60 bytes and
// the loader holds it at [ebp-0x74].  +0x00 is the pointer to VfsRecordInner
// and +0x58 is the optional storage object released by VA 0x598BA0.
struct VfsRecord {
    VfsRecordInner* inner;        // 0x00
    uint32_t opaque04[0x15];      // 0x04..0x57
    void* storage;                // 0x58
    uint32_t opaque5c;            // 0x5C

    // Original thiscall entry.  Always frees the record.
    int32_t dispose();
};

// Release of the optional storage at +0x58, original VA 0x598BA0.  It is a
// separate accepted reference; the port must bind it to the same behaviour.
int32_t vfs_record_storage_release(VfsRecord* record);

// Portable equivalent of the original ECX-only entry.  Passing a null record
// reproduces the original null-this guard without invoking a member function
// on a null pointer.
int32_t vfs_record_dispose(VfsRecord* record);

static_assert(sizeof(VfsRecordInner) == 0x78, "original inner record size");
static_assert(offsetof(VfsRecordInner, file_handle) == 0x00, "inner file handle");
static_assert(offsetof(VfsRecordInner, secondary_handle) == 0x3C, "inner secondary handle");
static_assert(offsetof(VfsRecordInner, buffer_6c) == 0x6C, "inner buffer 6c");
static_assert(offsetof(VfsRecordInner, buffer_70) == 0x70, "inner buffer 70");
static_assert(sizeof(VfsRecord) == 0x60, "original outer record size");
static_assert(offsetof(VfsRecord, inner) == 0x00, "record inner pointer");
static_assert(offsetof(VfsRecord, storage) == 0x58, "record storage pointer");

} // namespace vfs
} // namespace rr

#endif
