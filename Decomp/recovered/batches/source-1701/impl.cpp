#include "impl.hpp"

// Game.exe VA 0x561c80..0x561d33 (RVA 0x161c80, 179 bytes).
//
// Wide-entry vector reallocation, modelled as a genuine i386 thiscall member.
// The element type is a 28-byte record (leading 32-bit word plus a 24-byte
// wide string).  The routine implements the observed sequence:
//
//   1. If the requested capacity is zero, keep a null destination and skip
//      allocation entirely.  Otherwise reject capacities above 0x09249249
//      (the largest whole number of 28-byte records below 2^32, because
//      0x09249249 * 28 == 0xFFFFFFFC) through std::_Xbad_alloc, allocate
//      capacity * 28 bytes through operator new, and route a null result to
//      std::_Xbad_alloc as well.  Both failure paths call the same no-argument
//      import at 0x92d164; the original does not pass the "vector<T> too long"
//      text that the sibling ensure-spare guard uses.
//   2. Transfer the complete old live range [begin, end) into the new storage
//      with the 28-byte-record move helper, even when the destination is null
//      or the request is zero.  The helper consumes each old wide string:
//      heap storage is stolen, inline storage is copied with memmove, and the
//      source record is reset to an empty inline string.  A null destination
//      only skips the first record because the helper tests its running
//      destination address; the original zero-capacity path is therefore safe
//      only for an empty range or a single old record.
//   3. Compute the old element count from the *reloaded* header with the
//      original signed truncating division by 28.
//   4. If the old begin address is nonzero, destroy the old records and then
//      release the old block with operator delete.  An old begin of zero
//      skips both calls, even when end is nonzero.
//   5. Commit begin, capacity_end and end (in the original store order) using
//      32-bit wrapping arithmetic: begin = new block, capacity_end = new
//      block + capacity * 28, end = new block + old_count * 28.
//
// The old capacity_end field is never read.  A zero request with a nonzero
// old begin therefore leaves begin == 0 and capacity_end == 0 but end ==
// 28 * old_count, which is a dangling state the original also produces; the
// recovered code preserves it rather than "fixing" it.
//
// The allocation-failure and over-capacity paths do not return in the original
// (std::_Xbad_alloc is noreturn).  They are retained for source fidelity and
// are deliberately not executed by the controlled test.

namespace {

const uint32_t kElementBytes = 28u;
const uint32_t kMaxCapacity = 0x09249249u; // max_size() for 28-byte records

// Signed 32-bit truncating division by 28, matching the original magic
// multiply (0x92492493), SAR 4 and sign correction.
inline uint32_t element_count(uint32_t byte_count) {
    return static_cast<uint32_t>(
        static_cast<int32_t>(byte_count) / static_cast<int32_t>(kElementBytes));
}

} // namespace

void RIFF_THISCALL WideEntryVector::reallocate(uint32_t capacity) {
    uint32_t new_begin = 0;

    if (capacity != 0) {
        if (capacity > kMaxCapacity) {
            wide_entry_bad_alloc();
        }

        new_begin = static_cast<uint32_t>(
            reinterpret_cast<uintptr_t>(
                wide_entry_allocate(capacity * kElementBytes)));

        if (new_begin == 0) {
            wide_entry_bad_alloc();
        }
    }

    // The move call is unconditional in the original, including the
    // zero-capacity path.  A null destination skips only record zero; see the
    // header comment and known limits for that original hazard.
    (void)wide_entry_move_elements(begin, end, new_begin);

    // Reload the header, as the original does after the move call.
    const uint32_t size = element_count(end - begin);

    if (begin != 0) {
        wide_entry_destroy_elements(begin, end);
        wide_entry_deallocate(begin);
    }

    begin = new_begin;
    capacity_end = new_begin + capacity * kElementBytes;
    end = new_begin + size * kElementBytes;
}
