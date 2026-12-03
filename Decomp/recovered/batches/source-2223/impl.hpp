#ifndef RIFF_WORKER_REFERENCE_VECTOR_STORAGE_RELEASE_HPP
#define RIFF_WORKER_REFERENCE_VECTOR_STORAGE_RELEASE_HPP

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#define RIFF_STDCALL __stdcall
#define RIFF_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_STDCALL __attribute__((stdcall))
#define RIFF_CDECL __attribute__((cdecl))
#else
#define RIFF_THISCALL
#define RIFF_STDCALL
#define RIFF_CDECL
#endif

namespace riff {

struct WorkerView;

// Accepted reference helper at original VA 0x43ee20.  The original target
// calls it directly with the vector's begin and end; the port supplies it.
void RIFF_STDCALL worker_view_pointer_range_destroy(WorkerView** first,
                                                    WorkerView** last);

// Scalar operator-delete import, resolved through original IAT slot 0x92d4b0.
typedef void (RIFF_CDECL *DeleteImport)(void*);
extern DeleteImport worker_view_delete;

// The three pointers are the usual begin/end/capacity words of a pointer
// vector.  The routine is the original thiscall release member.
struct WorkerReferenceVectorStorage {
    WorkerView** begin;    // +0x00
    WorkerView** end;      // +0x04
    WorkerView** capacity; // +0x08

    void RIFF_THISCALL release();
};

static_assert(sizeof(WorkerReferenceVectorStorage) == 12,
              "original vector header is three 32-bit pointers");
static_assert(offsetof(WorkerReferenceVectorStorage, begin) == 0x00,
              "begin offset");
static_assert(offsetof(WorkerReferenceVectorStorage, end) == 0x04,
              "end offset");
static_assert(offsetof(WorkerReferenceVectorStorage, capacity) == 0x08,
              "capacity offset");

} // namespace riff

#endif
