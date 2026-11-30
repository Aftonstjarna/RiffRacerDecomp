#ifndef WORKER_VIEW_POINTER_VECTOR_HPP
#define WORKER_VIEW_POINTER_VECTOR_HPP
#include <stdint.h>
#include <stddef.h>

// The first table of a view has a signed offset at +4 to its reference
// subobject. That subobject has a virtual deleting function and a count.
struct WorkerView;
struct WorkerViewPointerVector {
    WorkerView** begin;
    WorkerView** end;
    WorkerView** capacity_end;
    void reallocate(uint32_t capacity);
};

// CRT allocation operations supplied by the surrounding port.
extern "C" void* worker_view_allocate(size_t bytes);
extern "C" void worker_view_deallocate(void* p);
extern "C" void worker_view_bad_alloc();
#endif
