#ifndef RIFF_WORKER_THREAD_CREATE_HPP
#define RIFF_WORKER_THREAD_CREATE_HPP
#include <stdint.h>
#include <stddef.h>
#if defined(_MSC_VER)
#define RR_THISCALL __thiscall
#define RR_STDCALL __stdcall
#define RR_CDECL __cdecl
#else
#define RR_THISCALL __attribute__((thiscall))
#define RR_STDCALL __attribute__((stdcall))
#define RR_CDECL __attribute__((cdecl))
#endif
namespace riff {
typedef uint32_t (RR_STDCALL *WorkerEntry)(void*);
typedef uint32_t (RR_STDCALL *CreateEvent)(void*, int32_t, int32_t, const char*);
typedef uint32_t (RR_CDECL *BeginThread)(void*, uint32_t, WorkerEntry, void*, uint32_t, uint32_t*);
typedef int32_t (RR_STDCALL *SetPriority)(uint32_t, int32_t);
typedef uint32_t (RR_STDCALL *Wait)(uint32_t, uint32_t);
struct WorkerServices {
    CreateEvent create_event;
    BeginThread begin_thread;
    SetPriority set_priority;
    Wait wait;
    WorkerEntry entry;
};
extern WorkerServices worker_services;
// The two vtable words are original-image addresses, not portable vtables.
// Fields +0x20 and +0x24 and trailing padding are deliberately untouched.
struct Worker {
    uint32_t outer_vtable;       // +0x00
    uint32_t owner;              // +0x04 opaque caller argument
    uint32_t worker_vtable;      // +0x08 embedded thread subobject
    uint32_t priority_mode;      // +0x0c
    uint32_t thread_handle;      // +0x10
    uint32_t thread_id;          // +0x14
    uint32_t request_event;      // +0x18
    uint32_t completion_event;   // +0x1c
    uint32_t field_20;
    uint32_t field_24;
    uint8_t stop;                // +0x28
    uint8_t padding[3];
    Worker* RR_THISCALL initialize(uint32_t owner_value);
};
static_assert(sizeof(Worker) == 0x2c, "worker size");
static_assert(offsetof(Worker, worker_vtable) == 8, "worker subobject");
static_assert(offsetof(Worker, thread_id) == 0x14, "thread id");
static_assert(offsetof(Worker, request_event) == 0x18, "request event");
static_assert(offsetof(Worker, completion_event) == 0x1c, "completion event");
static_assert(offsetof(Worker, stop) == 0x28, "stop");
}
#endif
