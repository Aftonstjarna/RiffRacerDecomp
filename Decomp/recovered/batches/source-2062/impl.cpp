#include "impl.hpp"

// VA 0x4428f0. Arithmetic uses the original 32-bit address differences and
// unsigned comparisons. The ignored argument belongs to the caller's append.
static uint32_t slot_difference(const void* a, const void* b) {
    uint32_t difference = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a)) -
                          static_cast<uint32_t>(reinterpret_cast<uintptr_t>(b));
    // x86 arithmetic right shift, expressed without implementation-defined
    // signed shifts or signed overflow.
    return (difference >> 2) | ((difference & 0x80000000u) ? 0xc0000000u : 0u);
}

void PointerVector::ensure_spare(WorkerView** unused) {
    (void)unused;
    if (slot_difference(capacity_end, end) >= 1u) return;

    const uint32_t maximum = 0x3fffffffu;
    uint32_t size = slot_difference(end, begin);
    if (maximum - size < 1u) pointer_vector_length_error();
    const uint32_t minimum = size + 1u;
    const uint32_t capacity = slot_difference(capacity_end, begin);
    const uint32_t half = capacity >> 1;
    uint32_t grown = maximum - half < capacity ? 0u : capacity + half;
    if (grown < minimum) grown = minimum;
    pointer_vector_reallocate(*this, grown);
}
