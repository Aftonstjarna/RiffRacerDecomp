#ifndef RIFF_WORKER_VIEW_RELEASE_HPP
#define RIFF_WORKER_VIEW_RELEASE_HPP
#include <stdint.h>

// The original's pointers and vbtable offsets describe 32-bit objects. The
// owning engine supplies these two operations; their internals are outside this
// recovered routine. The delete callback uses the adjusted virtual base.
#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif
struct WorkerReference {
    const int32_t* virtual_base_offsets;
};
struct WorkerViewResource : WorkerReference {
    void remove_slot(WorkerReference* slot);
};
struct WorkerView {
    uint32_t unknown[5];
    WorkerViewResource* resource;
    WorkerReference* slots[4];
    void release();
};
typedef void (RIFF_THISCALL *WorkerDelete)(void* adjusted_base, unsigned flags);
#endif
