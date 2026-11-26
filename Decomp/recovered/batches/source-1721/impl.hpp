#ifndef RIFF_WORKER_THREAD_CREATE_B_HPP
#define RIFF_WORKER_THREAD_CREATE_B_HPP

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

// Import/service shapes used by the original routine.  The original calls the
// Win32/CRT slots directly through Game.exe's IAT; a native port binds
// equivalent services here before constructing the worker.
typedef int32_t (RR_STDCALL *InitializeCriticalSectionFunction)(void* critical_section,
                                                               uint32_t spin_count);
typedef uint32_t (RR_STDCALL *CreateEventAFunction)(void* security_attributes,
                                                    int32_t manual_reset,
                                                    int32_t initial_state,
                                                    const char* name);
typedef uint32_t (RR_STDCALL *WorkerEntryFunction)(void* argument);
typedef uint32_t (RR_CDECL *BeginThreadExFunction)(void* security,
                                                   uint32_t stack_size,
                                                   WorkerEntryFunction start_address,
                                                   void* argument,
                                                   uint32_t init_flag,
                                                   uint32_t* thread_id);
typedef int32_t (RR_STDCALL *SetThreadPriorityFunction)(uint32_t handle, int32_t priority);

struct WorkerThreadCreateBServices {
    InitializeCriticalSectionFunction initialize_critical_section;
    CreateEventAFunction create_event;
    BeginThreadExFunction begin_thread;
    SetThreadPriorityFunction set_thread_priority;
    WorkerEntryFunction thread_entry;
};

extern WorkerThreadCreateBServices worker_thread_create_b_services;

// Partial object layout established by the original constructor.  The large
// +0x48..+0x1047 region is deliberately not written by this routine; callers
// own its contents.  Trailing alignment padding has no recovered semantics.
struct WorkerThreadCreateB {
    uint32_t vtable_address;             // +0x000, original value 0x00a05a8c
    uint32_t priority_mode;              // +0x004, 0 low, 1 normal, 2 high
    uint32_t thread_handle;              // +0x008, _beginthreadex result
    uint32_t thread_id;                  // +0x00c, thread-ID output slot
    uint8_t critical_section[24];        // +0x010..+0x027, Win32 CRITICAL_SECTION
    uint32_t first_event;                // +0x028, first CreateEventA result
    uint32_t second_event;               // +0x02c, second CreateEventA result
    uint32_t field_30;                   // +0x030, initialized to -1
    uint32_t field_34;                   // +0x034, initialized to -1
    uint32_t field_38;                   // +0x038, initialized to zero
    uint32_t field_3c;                   // +0x03c, initialized to zero
    uint32_t field_40;                   // +0x040, initialized to zero
    uint32_t field_44;                   // +0x044, initialized to zero
    uint8_t uninitialized_48[0x1000];    // +0x048..+0x1047, untouched here
    uint32_t field_1048;                 // +0x1048, initialized to zero
    uint8_t field_104c;                  // +0x104c, initialized to zero
    uint8_t field_104d;                  // +0x104d, initialized to zero

    // Original VA 0x005a1850, thiscall, no stack arguments, returns this.
    WorkerThreadCreateB* RR_THISCALL initialize();
};

static_assert(offsetof(WorkerThreadCreateB, vtable_address) == 0x000, "layout");
static_assert(offsetof(WorkerThreadCreateB, priority_mode) == 0x004, "layout");
static_assert(offsetof(WorkerThreadCreateB, thread_handle) == 0x008, "layout");
static_assert(offsetof(WorkerThreadCreateB, thread_id) == 0x00c, "layout");
static_assert(offsetof(WorkerThreadCreateB, critical_section) == 0x010, "layout");
static_assert(offsetof(WorkerThreadCreateB, first_event) == 0x028, "layout");
static_assert(offsetof(WorkerThreadCreateB, second_event) == 0x02c, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_30) == 0x030, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_34) == 0x034, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_38) == 0x038, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_3c) == 0x03c, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_40) == 0x040, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_44) == 0x044, "layout");
static_assert(offsetof(WorkerThreadCreateB, uninitialized_48) == 0x048, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_1048) == 0x1048, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_104c) == 0x104c, "layout");
static_assert(offsetof(WorkerThreadCreateB, field_104d) == 0x104d, "layout");

} // namespace riff

#endif
