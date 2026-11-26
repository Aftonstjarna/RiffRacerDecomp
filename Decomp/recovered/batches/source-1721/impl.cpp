#include "impl.hpp"

namespace riff {

WorkerThreadCreateBServices worker_thread_create_b_services = {0, 0, 0, 0, 0};

// Game.exe VA 0x005a1850 (RVA 0x001a1850), 242 bytes.  This is a thiscall
// constructor-like initializer for a worker subobject.  It sets the derived
// vtable, initializes a Win32 critical section with spin count 0x80001000,
// creates two unnamed auto-reset events, starts the worker thread, then maps
// the priority byte (0 -> -1, 2 -> +1, everything else -> 0).  It returns this
// even when _beginthreadex reports -1.  Event failures are stored unchecked.
WorkerThreadCreateB* RR_THISCALL WorkerThreadCreateB::initialize() {
    thread_id = 0;
    priority_mode = 0;
    thread_handle = 0;
    vtable_address = 0x00a05a8cu;

    worker_thread_create_b_services.initialize_critical_section(
        critical_section, 0x80001000u);

    field_30 = 0xffffffffu;
    field_34 = 0xffffffffu;
    field_38 = 0;
    field_3c = 0;
    field_40 = 0;
    field_44 = 0;
    field_1048 = 0;
    field_104c = 0;
    field_104d = 0;

    first_event = worker_thread_create_b_services.create_event(0, 0, 0, 0);
    second_event = worker_thread_create_b_services.create_event(0, 0, 0, 0);

    thread_handle = worker_thread_create_b_services.begin_thread(
        0, 0, worker_thread_create_b_services.thread_entry, this, 0, &thread_id);

    // The original compares only against UINT32_MAX, not zero.
    if (thread_handle != 0xffffffffu) {
        int32_t priority = 0;
        if (priority_mode == 0) priority = -1;
        else if (priority_mode == 2) priority = 1;
        // The original ignores this return value.
        worker_thread_create_b_services.set_thread_priority(thread_handle, priority);
    }
    return this;
}

} // namespace riff
