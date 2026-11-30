#ifndef WORKER_RECORD12_REALLOCATE_HPP
#define WORKER_RECORD12_REALLOCATE_HPP
#include <stdint.h>
#include <stddef.h>

// PE32 record layout; the meaning of the first word and object type is unknown.
struct WorkerRecord12 {
    uint32_t word;
    int32_t handle;
    void* reference;
};

// These engine dependencies have the behavior of the routines at 0x41dcb0
// and 0x41db40, including resource and object reference accounting.
void* worker_record12_allocate(uint32_t bytes);
void worker_record12_allocation_failure(); // _Xbad_alloc; normally does not return
void worker_record12_copy_construct(WorkerRecord12* first, WorkerRecord12* last,
                                    WorkerRecord12* destination, uint32_t capacity);
void worker_record12_destroy_range(WorkerRecord12* first, WorkerRecord12* last,
                                   int32_t count);
void worker_record12_deallocate(void* storage);

struct WorkerRecord12Vector {
    WorkerRecord12* begin;
    WorkerRecord12* end;
    WorkerRecord12* capacity_end;
    void reallocate(uint32_t capacity);
};
#endif
