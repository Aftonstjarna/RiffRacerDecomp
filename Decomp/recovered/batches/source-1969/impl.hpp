#ifndef WORKER_RECORD56_REALLOCATE_HPP
#define WORKER_RECORD56_REALLOCATE_HPP
#include <stdint.h>

// These hooks represent the original operator new, operator delete, and
// std::_Xbad_alloc imports. The last one is expected not to return.
extern "C" void* worker_record56_allocate(uint32_t bytes);
extern "C" void worker_record56_deallocate(void* allocation);
extern "C" void worker_record56_allocation_failure();

struct WorkerRecord56Vector {
    unsigned char* first;
    unsigned char* last;
    unsigned char* limit;
    void reallocate(uint32_t capacity);
};
#endif
