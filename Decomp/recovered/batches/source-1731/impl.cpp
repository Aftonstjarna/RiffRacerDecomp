#include "impl.hpp"

// Game.exe VA 0x52c880..0x52c99f (the registered extent is 290 bytes, ending
// after the INT3 padding at 0x52c9a2).  The extent contains two adjacent
// thiscall routines: vector<40-byte-record>::_Reallocate and the count==1
// _Reserve/_Grow_to helper used by push_back.  They are recovered together
// because the accepted 290-byte block names both instructions.
//
// All divisions below are the original signed 32-bit magic-multiply divide by
// 40, which truncates toward zero.  Address arithmetic is deliberately 32-bit
// and wraps like the original.

namespace {

const uint32_t kElementBytes = 40u;
const uint32_t kMaxCapacity = 0x06666666u; // 0x06666666 * 40 == 0xFFFFFFF0

inline uint32_t element_count(uint32_t byte_count) {
    return static_cast<uint32_t>(
        static_cast<int32_t>(byte_count) / static_cast<int32_t>(kElementBytes));
}

const char kLengthMessage[] = "vector<T> too long";

} // namespace

void RIFF_THISCALL RequestResourceVector::reallocate(uint32_t capacity) {
    uint32_t new_begin = 0;

    if (capacity != 0) {
        if (capacity > kMaxCapacity) {
            // The original jumps directly to the shared bad_alloc import.
            // If a controlled callback returns, execution falls through to
            // the same common path as a null allocation result.
            request_resource_bad_alloc();
        } else {
            new_begin = request_resource_allocate(capacity * kElementBytes);
            if (new_begin == 0) {
                request_resource_bad_alloc();
            }
        }
    }

    // The original calls the 40-byte range-copy helper unconditionally, even
    // for a zero capacity or an empty range.  The helper returns the advanced
    // destination but the reallocator ignores it.
    (void)request_resource_move_range(begin, end, new_begin);

    // Reload the header after the helper, as the original does.  It computes
    // size as signed (end - begin) / 40 and saves that count before releasing
    // the old block.
    const uint32_t old_begin = begin;
    const uint32_t old_size = element_count(end - begin);

    if (old_begin != 0) {
        request_resource_deallocate(old_begin);
    }

    // Store order in the original is begin, capacity_end, end.
    begin = new_begin;
    capacity_end = new_begin + capacity * kElementBytes;
    end = new_begin + old_size * kElementBytes;
}

void RIFF_THISCALL RequestResourceVector::ensure_spare(
    uint32_t unused_end_argument) {
    (void)unused_end_argument; // the original never reads this stack word

    // _Unused_capacity() = signed(capacity_end - end) / 40, then an unsigned
    // comparison against one.  A negative difference therefore looks huge and
    // returns without growing.
    const int32_t spare =
        static_cast<int32_t>(capacity_end - end) /
        static_cast<int32_t>(kElementBytes);
    if (static_cast<uint32_t>(spare) >= 1u) {
        return;
    }

    const uint32_t size = element_count(end - begin);

    // max_size() - size() < 1.  For any 32-bit header this is unreachable
    // because the signed division result is at most 0x03333333, but the
    // original call is retained for source fidelity.
    if (kMaxCapacity - size < 1u) {
        request_resource_length_error(kLengthMessage);
    }

    const uint32_t required = size + 1u;
    const uint32_t capacity = element_count(capacity_end - begin);
    const uint32_t half = capacity >> 1u;

    uint32_t grown;
    if (kMaxCapacity - half < capacity) {
        // The geometric term would overflow max_size(); the original clamps
        // it to max(0, required), which is required here.
        grown = 0;
        if (grown < required) {
            grown = required;
        }
    } else {
        grown = capacity + half;
        if (grown < required) {
            grown = required;
        }
    }

    reallocate(grown);
}
