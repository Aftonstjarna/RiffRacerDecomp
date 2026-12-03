#include "impl.hpp"

namespace riff_recovered {
namespace {

// max_size() for 8-byte elements: 0xffffffff / 8.
const uint32_t kMaxSize = 0x1fffffffu;

// Exact x86 SAR reg,3: logical shift with sign fill.  Written explicitly so
// the result is defined for malformed 32-bit headers as well as valid vectors.
inline uint32_t arithmetic_shift_right_3(uint32_t value) {
    const uint32_t shifted = value >> 3;
    return (value & 0x80000000u) ? (shifted | 0xe0000000u) : shifted;
}

}  // namespace

const char resource_pair_vector_length_message[] = "vector<T> too long";

// Game.exe VA 0x41c4e0..0x41c553 (RVA 0x1c4e0, 115 bytes).
//
// The original is std::vector<T>::_Reserve for an 8-byte T, with the
// Dinkumware _Grow_to calculation inlined:
//
//     if (_Unused_capacity() < _Count)
//     {
//         if (max_size() - size() < _Count)
//             _Xlength_error("vector<T> too long");
//         _Reallocate(_Grow_to(size() + _Count));
//     }
//
// Element counts are formed by signed 32-bit byte differences followed by an
// arithmetic shift, then compared as unsigned.  The final reallocation is a
// tail jump in the original, so its callee returns directly to our caller.
void RIFF_RECOVERED_THISCALL ResourcePairVector::ensure_spare(uint32_t count) {
    // _Unused_capacity() = (capacity_end - end) / 8.
    const uint32_t spare = arithmetic_shift_right_3(capacity_end - end);
    if (spare >= count) {
        return;  // existing spare slots are sufficient
    }

    // size() = (end - begin) / 8.  The overlong check is unsigned.
    const uint32_t size = arithmetic_shift_right_3(end - begin);
    if (kMaxSize - size < count) {
        // The original import does not return.  A controlled test hook may
        // return only to observe the following arithmetic.
        riff_recovered_resource_pair_length_error(
            resource_pair_vector_length_message);
    }

    const uint32_t required = size + count;
    const uint32_t capacity = arithmetic_shift_right_3(capacity_end - begin);
    const uint32_t half = capacity >> 1;

    // _Grow_to(required): try 50% growth; if max_size() - capacity/2 would
    // underflow, the geometric candidate is zero.  Then take at least the
    // required capacity.  Wrapping arithmetic is intentional.
    uint32_t grown = (kMaxSize - half < capacity) ? 0u : capacity + half;
    if (grown < required) {
        grown = required;
    }

    // Original is a tail jump: reallocate returns directly to our caller.
    reallocate(grown);
}

}  // namespace riff_recovered
