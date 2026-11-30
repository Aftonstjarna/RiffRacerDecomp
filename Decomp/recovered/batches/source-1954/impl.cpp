#include "impl.hpp"

namespace riff {
// x86 subtracts addresses modulo 2^32, treats the result as signed and
// divides by 20 with truncation toward zero. Express the wrap without signed
// overflow or subtraction of unrelated/null C++ pointers.
static int32_t record_distance(const void* high, const void* low) {
    uint32_t difference = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(high)) -
                          static_cast<uint32_t>(reinterpret_cast<uintptr_t>(low));
    if (difference <= 0x7fffffffu)
        return static_cast<int32_t>(difference / 20u);
    return -static_cast<int32_t>((0u - difference) / 20u);
}

// Original: VA 0x52c7e0; callers include the append routine at 0x52c610.
// The comparison of the spare count is unsigned, including for malformed
// pointer triples; normal vectors have begin <= end <= capacity_end.
void Record20Array::ensure_spare(const void* unused) {
    (void)unused;
    if (static_cast<uint32_t>(record_distance(capacity_end, end)) >= 1u)
        return;

    const uint32_t max_size = 0x0cccccccu;
    uint32_t size = static_cast<uint32_t>(record_distance(end, begin));
    if (max_size - size < 1u)
        record20_length_error(); // Original handler is expected not to return.

    uint32_t capacity = static_cast<uint32_t>(record_distance(capacity_end, begin));
    uint32_t required = size + 1u;
    uint32_t half = capacity / 2u;
    uint32_t grown = max_size - half < capacity ? 0u : capacity + half;
    if (grown < required)
        grown = required;
    record20_reallocate(this, grown);
}
}
