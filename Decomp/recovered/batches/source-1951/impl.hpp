#ifndef WORKER_RECORD40_REALLOCATE_HPP
#define WORKER_RECORD40_REALLOCATE_HPP
#include <stdint.h>
#include <stddef.h>

// The three fields at VA 0x51fc10. Record contents remain opaque.
struct WorkerRecord40Vector {
    unsigned char* first;
    unsigned char* last;
    unsigned char* limit;
    void reallocate(uint32_t capacity);
};

// Import dependencies, supplied by the embedding runtime. The failure hook is
// std::_Xbad_alloc in the original and normally does not return.
extern "C" void* worker_record40_allocate(size_t bytes);
extern "C" void worker_record40_deallocate(void* allocation);
extern "C" void worker_record40_bad_alloc();
#endif
