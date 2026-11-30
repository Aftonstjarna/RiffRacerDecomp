#include "impl.hpp"
namespace riff {
WorkerServices worker_services = {0, 0, 0, 0, 0};
// VA 0x528120: constructor-like thiscall, return this.  The base vtable
// 0x9fbe20 is briefly installed before the derived table 0x9fe644; no call
// occurs between those stores.  Addresses are identity tokens for this image.
Worker* RR_THISCALL Worker::initialize(uint32_t owner_value) {
    owner = owner_value;
    worker_vtable = 0x009fbe20u;
    priority_mode = 1;
    thread_handle = 0;
    thread_id = 0;
    outer_vtable = 0x009fe654u;
    worker_vtable = 0x009fe644u;
    stop = 0;
    completion_event = worker_services.create_event(0, 1, 0, 0);
    request_event = worker_services.create_event(0, 1, 0, 0);
    thread_handle = worker_services.begin_thread(0, 0, worker_services.entry,
                                                  &worker_vtable, 0, &thread_id);
    // Deliberately preserve the original's -1 sentinel, even though the CRT
    // normally reports failure as zero. The callback may change priority_mode.
    if (thread_handle != 0xffffffffu) {
        int32_t priority = 0;
        if (priority_mode == 0) priority = -1;
        else if (priority_mode == 2) priority = 1;
        worker_services.set_priority(thread_handle, priority);
    }
    worker_services.wait(completion_event, 0xffffffffu);
    return this;
}
}
