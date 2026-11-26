#include "impl.hpp"

// Game.exe VA 0x561b80..0x561bea (RVA 0x161b80, 106 bytes).
//
// This is the "reserve one spare element" guard used by the 28-byte
// wide-entry vector before a push_back.  The container header is three
// 32-bit addresses: begin, end and capacity_end.  The original computes
// unused capacity as the signed 32-bit byte difference (capacity_end - end)
// divided by 28 with truncation toward zero, then compares the result as an
// unsigned value against one.  Consequently a header with capacity_end just
// below end by fewer than 28 bytes still reports zero spare slots and grows,
// while a difference of -28 or less reports a huge unsigned spare count and
// returns immediately.
//
// When growth is needed the original computes size() the same way from
// (end - begin), checks max_size() - size() < 1 against 0x09249249, and calls
// the growth policy with size() + 1.  The growth policy result is passed
// straight to reallocation.  The stack argument is dead: all three call sites
// pass a live dword that the function never loads, and RET 4 discards it.
//
// max_size() is 0x09249249 because 0x09249249 * 28 == 0xFFFFFFFC, the largest
// whole number of 28-byte records that fits below 2^32.  A signed 32-bit
// division by 28 can only produce values in [-76695844, 76695844], however,
// so the max_size() guard can never fire for any 32-bit header.  It remains
// in the source because the original emits it.

extern const char wide_entry_vector_length_message[] =
    "vector<T> too long";

namespace {

const uint32_t kMaxSize = 0x09249249u; // max_size() for 28-byte elements

inline int32_t divide_by_element_size(uint32_t byte_count) {
    // The original uses a signed magic multiply followed by SAR and a sign
    // correction, which is exactly signed truncating division by 28.
    return static_cast<int32_t>(byte_count) / 28;
}

} // namespace

void RIFF_THISCALL WideEntryVector::ensure_spare(uint32_t unused_argument) {
    (void)unused_argument; // dead in the original; RET 4 only discards it

    const int32_t spare = divide_by_element_size(capacity_end - end);
    if (static_cast<uint32_t>(spare) >= 1u) {
        return;
    }

    const uint32_t size =
        static_cast<uint32_t>(divide_by_element_size(end - begin));

    if (kMaxSize - size < 1u) {
        wide_entry_vector_length_error(wide_entry_vector_length_message);
    }

    const uint32_t required = size + 1u; // size() + one element
    const uint32_t capacity = growth_policy(required);
    reallocate(capacity);
}
