#ifndef RIFF_POINTER_VECTOR_ENSURE_SPARE_HPP
#define RIFF_POINTER_VECTOR_ENSURE_SPARE_HPP
#include <stdint.h>

struct WorkerView;
// Original 32-bit layout: [begin, end, capacity_end]. The complete element
// and owning class types remain unknown.
struct PointerVector {
    WorkerView** begin;
    WorkerView** end;
    WorkerView** capacity_end;
    void ensure_spare(WorkerView** unused);
};

// Integration points for the original 0x43ee60 reallocation and 0x92d168
// length-error import. The latter normally does not return.
void pointer_vector_reallocate(PointerVector& vector, uint32_t capacity);
void pointer_vector_length_error();
#endif
