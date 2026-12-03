#ifndef RIFF_VFS_RECORD_STORAGE_RELEASE_HPP
#define RIFF_VFS_RECORD_STORAGE_RELEASE_HPP

#include <stddef.h>
#include <stdint.h>

// Readable behavioral recovery of Game.exe VA 0x598BA0 (RVA 0x198BA0),
// 86 bytes, [0x598BA0, 0x598BF6).
//
// Original evidence
// -----------------
// The accepted reference at /reference/Decomp/native/vfs_record_storage_release.S
// is a closed thiscall function: ECX is the outer VFS record pointer and the
// int32_t result is returned in EAX.  It never touches its stack arguments.
// Verified directly against the immutable Game.exe:
//
//   record == 0            -> EAX = ECX - 0x66 (0xFFFFFF9A, -102), no memory access
//   record->storage == 0   -> EAX = storage - 0x66 (0xFFFFFF9A, -102), no calls
//   otherwise:
//       free(storage->buffer);             // IAT slot 0x92D3A4, MSVCR120 free
//       storage->buffer = 0;
//       if (storage->inflate_initialized)
//           inflate_end(&storage->stream); // original helper VA 0x5B57F0
//       storage->inflate_initialized = 0;
//       free(storage);                     // same IAT slot
//       record->storage = 0;
//       return 0;
//
// The helper at 0x5B57F0 is the accepted zlib 1.2.8 inflateEnd recovery
// (reference vfs-callback-release-5b57f0).  It is an external dependency here,
// not part of this recovered scope.  The stream is passed at storage+4, exactly
// as the original `lea ecx,[esi+0x4]` does.
//
// Object layout evidence
// ----------------------
// The storage constructor at 0x598A80 allocates the storage with malloc(0x78),
// then allocates the +0x00 buffer with malloc(0x20000) (calls through IAT
// 0x92D39C, MSVCR120 malloc).  It initialises a 32-bit zlib z_stream at +0x04:
//   storage+0x20 -> z_stream.state    (set by inflateInit2-like code)
//   storage+0x24 -> z_stream.zalloc
//   storage+0x28 -> z_stream.zfree
//   storage+0x2c -> z_stream.opaque
// and sets storage+0x48 = 1 only after the inflate initializer returns 0
// (0x598B56).  The accepted inflateEnd helper independently confirms the
// z_stream field offsets (+0x1c state, +0x24 zfree, +0x28 opaque, and
// state+0x34 window).  The constructor also stores the record pointer at
// storage+0x68 and record-derived fields at +0x40/+0x60/+0x64/+0x6c/+0x70/
// +0x74, but this release routine never observes them, so they stay opaque.
//
// Callers
// -------
// Direct calls at 0x55EAC9, 0x55EB29, 0x55F1E1, 0x55F235, 0x55F434, 0x55F47B,
// 0x597ABC, 0x597B2A, 0x597BAC, 0x597DE9 and 0x598782 all pass ECX = record
// after testing record+0x58 != 0.  0x598AA4 is the storage-replacement path in
// the constructor/attacher and also passes ECX = record.
//
// The original source type/member names are not recoverable; the names below
// describe the observed roles.  This is high-level, non-byte-matching source.

#if defined(_MSC_VER)
#define RIFF_VFS_CDECL __cdecl
#define RIFF_VFS_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_VFS_CDECL __attribute__((cdecl))
#define RIFF_VFS_THISCALL __attribute__((thiscall))
#else
#define RIFF_VFS_CDECL
#define RIFF_VFS_THISCALL
#endif

// GCC needs an explicit thiscall attribute on the member declaration.
// MSVC x86 member functions already default to thiscall.
#if defined(__i386__) && !defined(_MSC_VER)
#define RIFF_VFS_MEMBER_THISCALL __attribute__((thiscall))
#else
#define RIFF_VFS_MEMBER_THISCALL
#endif

namespace rr {
namespace vfs {

// 32-bit zlib z_stream layout used by the game's bundled zlib 1.2.8.
struct InflateState;

typedef void* (RIFF_VFS_CDECL *AllocFn)(void* opaque, unsigned item_count,
                                        unsigned item_size);
typedef void (RIFF_VFS_CDECL *ZFreeFn)(void* opaque, void* address);
// Original PE IAT 0x92D3A4 (MSVCR120 free) takes one pointer argument.
typedef void (RIFF_VFS_CDECL *FreeFn)(void* block);

struct ZStream {
    uint8_t* next_in;    // +0x00
    uint32_t avail_in;   // +0x04
    uint32_t total_in;   // +0x08
    uint8_t* next_out;   // +0x0C
    uint32_t avail_out;  // +0x10
    uint32_t total_out;  // +0x14
    char* msg;           // +0x18
    InflateState* state; // +0x1C
    AllocFn zalloc;      // +0x20
    ZFreeFn zfree;       // +0x24
    void* opaque;        // +0x28
};

// Only the sliding-window pointer at +0x34 is observed by inflateEnd.
// The rest of the 0x1BCC-byte inflate_state remains opaque.
struct InflateState {
    uint8_t reserved_00[0x34];
    void* window; // +0x34
};

struct VfsRecordStorage;

// The outer VFS record is 0x60 bytes (VA 0x598720 copies exactly 0x60 bytes).
// This routine only reads and clears the optional storage pointer at +0x58.
struct VfsRecord {
    void* inner;                    // +0x00, untouched here
    uint32_t opaque_04[0x15];       // +0x04..+0x57
    VfsRecordStorage* storage;      // +0x58
    uint32_t opaque_5c;             // +0x5C

    // Original thiscall entry, expressed as a genuine member method.  It
    // retains the original explicit ECX==0 guard, but C++ callers must use the
    // portable free function below to pass null without null-member UB.
    int32_t release_storage() RIFF_VFS_MEMBER_THISCALL;
};

// The storage object is 0x78 bytes (malloc(0x78) at 0x598ABB).
struct VfsRecordStorage {
    void* buffer;                    // +0x00, malloc(0x20000)
    ZStream stream;                  // +0x04, zlib inflate stream
    uint32_t opaque_30[6];           // +0x30..+0x47
    uint32_t inflate_initialized;    // +0x48, set to 1 after successful init
    uint32_t opaque_4c[11];          // +0x4C..+0x77
};

// Original import 0x92D3A4 is MSVCR120 free (one cdecl pointer argument).
extern FreeFn free_storage;
// Original direct helper call at 0x598BD4 targets VA 0x5B57F0, the accepted
// zlib inflateEnd recovery.  It is a thiscall routine (ECX = stream); the
// portable indirection below keeps that ABI on both GCC i386 and MSVC x86.
typedef int32_t (RIFF_VFS_THISCALL *StreamReleaseFn)(ZStream* stream);
extern StreamReleaseFn stream_release;

// Portable equivalent of the original ECX-only entry.  Passing null reproduces
// the original null-record guard without invoking a member on null.
int32_t RIFF_VFS_CDECL vfs_record_storage_release(VfsRecord* record);

static_assert(sizeof(void*) == 4, "the original layout is 32-bit x86");
static_assert(sizeof(ZStream) == 0x2C, "z_stream size");
static_assert(offsetof(ZStream, msg) == 0x18, "z_stream.msg offset");
static_assert(offsetof(ZStream, state) == 0x1C, "z_stream.state offset");
static_assert(offsetof(ZStream, zalloc) == 0x20, "z_stream.zalloc offset");
static_assert(offsetof(ZStream, zfree) == 0x24, "z_stream.zfree offset");
static_assert(offsetof(ZStream, opaque) == 0x28, "z_stream.opaque offset");
static_assert(offsetof(InflateState, window) == 0x34, "inflate_state.window offset");
static_assert(sizeof(VfsRecord) == 0x60, "original outer record size");
static_assert(offsetof(VfsRecord, storage) == 0x58, "record storage offset");
static_assert(sizeof(VfsRecordStorage) == 0x78, "original storage size");
static_assert(offsetof(VfsRecordStorage, buffer) == 0x00, "storage buffer offset");
static_assert(offsetof(VfsRecordStorage, stream) == 0x04, "storage stream offset");
static_assert(offsetof(VfsRecordStorage, inflate_initialized) == 0x48,
              "storage inflate-initialized flag offset");

} // namespace vfs
} // namespace rr

#endif
