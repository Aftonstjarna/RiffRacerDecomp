#include "impl.hpp"

// Game.exe VA 0x561740..0x5617a5 (RVA 0x161740, 101 bytes).
//
// This is the growth guard of the game-local "vectorfast<T>" container for a
// 4-byte element type.  Its shape follows Dinkumware's std::vector
// _Reserve/_Grow_to pair, but the compiled body is the count==1
// specialization reachable from push_back:
//
//     if (_Unused_capacity() < _Count)
//     {
//         if (max_size() - size() < _Count) _Xlen();
//         _Reallocate(_Grow_to(size() + _Count));
//     }
//
// with _Count == 1 and max_size() == 0x3fffffff.  All four observed call
// sites (0x5610db, 0x561102, 0x561494, 0x5614b9) condition the call on
// end == capacity_end and push an arbitrary live dword; the original never
// reads that stack slot, which is why it is modelled as an unused argument.
//
// Every division by the element size is the original signed arithmetic shift
// (SAR) followed by an unsigned compare, so a malformed header whose end
// precedes begin is treated as "enough spare room" and returns without doing
// anything.  The growth policy is: new_capacity = max(required,
// capacity + capacity/2), except that when max_size - capacity/2 underflows
// the geometric term the result is clamped to the required count.  The
// overlong guard is retained in source shape but is unreachable with the
// signed shift: SAR(diff,2) is either 0..0x1fffffff or 0xe0000000..0xffffffff,
// never 0x3fffffff, so _Xlength_error cannot be called for any 32-bit
// header.

extern const char riff_fast_vector_length_message[] =
    "vectorfast<T> too long";

namespace riff {

namespace {

// Exact 32-bit arithmetic shift right by two, matching SAR eax,2.
inline int32_t arithmetic_shift_right_2(int32_t value) {
    const uint32_t shifted = (static_cast<uint32_t>(value) >> 2) |
                             ((value < 0) ? 0xc0000000u : 0u);
    return static_cast<int32_t>(shifted);
}

const uint32_t kMaxSize = 0x3fffffffu; // max_size() for 4-byte elements

} // namespace

void RIFF_THISCALL FastU32Vector::ensure_one_spare(uint32_t unused_argument) {
    (void)unused_argument; // dead in the original; RET 4 only discards it

    // _Unused_capacity() = (capacity_end - end) / sizeof(element), using the
    // original signed shift and an unsigned ">= 1" comparison.
    const int32_t spare = arithmetic_shift_right_2(
        static_cast<int32_t>(capacity_end - end));
    if (static_cast<uint32_t>(spare) >= 1u) {
        return;
    }

    // size() = (end - begin) / sizeof(element), again signed then unsigned.
    const uint32_t size = static_cast<uint32_t>(
        arithmetic_shift_right_2(static_cast<int32_t>(end - begin)));

    // max_size() - size() < 1 raises the original length error.
    if (kMaxSize - size < 1u) {
        riff_fast_vector_length_error(riff_fast_vector_length_message);
    }

    const uint32_t capacity = static_cast<uint32_t>(
        arithmetic_shift_right_2(static_cast<int32_t>(capacity_end - begin)));
    const uint32_t required = size + 1u; // size() + _Count, _Count == 1

    // _Grow_to(required): try to grow by 50%, saturating the geometric term
    // to zero on overflow, then take at least the required capacity.
    const uint32_t half = capacity >> 1u;
    uint32_t grown = (kMaxSize - half < capacity) ? 0u : capacity + half;
    if (grown < required) {
        grown = required;
    }

    reallocate(grown);
}

} // namespace riff
