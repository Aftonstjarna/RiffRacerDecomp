#include "impl.hpp"

// Original VA 0x59ed70..0x59ede7 (119 bytes), thiscall, no stack arguments.
//
// The original body is:
//   this->vtable = 0xa05a40;
//   this->items.begin = this->items.end = this->items.capacity_end = 0;
//   if ((capacity_end - begin) >> 2 < 0x20) items.reallocate(0x20);
//   return this;
//
// The capacity test is the original signed SAR followed by an unsigned JB
// against 0x20.  Because the three header words were just cleared, the test is
// always true on the normal path and the branch-false path is unreachable from
// this constructor; it is kept in source form to document the observed code.
// The original does not free any pre-existing vector storage: the three words
// are overwritten before reserve, so an object reconstructed in place leaks
// the old block exactly as the original does.
//
// The /GS cookie load at 0xbaabc0 is part of the compiler frame, not object
// state.  The original pushes the cookie but never calls the cookie checker on
// this normal return path.

namespace rr {
namespace recovered {

namespace {

// Exact 32-bit arithmetic shift right by two, matching SAR eax,2 without
// relying on implementation-defined right shift of negative values.
inline uint32_t arithmetic_shift_right_2(uint32_t value) {
    return (value >> 2) | ((value & 0x80000000u) != 0 ? 0xc0000000u : 0u);
}

inline uint32_t element_capacity(uint32_t begin, uint32_t capacity_end) {
    return arithmetic_shift_right_2(capacity_end - begin);
}

}  // namespace

wsNetworkHTTP* RR_RECOVERED_THISCALL wsNetworkHTTP::construct() {
    vtable_identity = kPrimaryVtable;
    items.begin = 0;
    items.end = 0;
    items.capacity_end = 0;

    if (element_capacity(items.begin, items.capacity_end) < 0x20u) {
        items.reallocate(0x20u);
    }
    return this;
}

wsNetworkHTTP::wsNetworkHTTP() {
    construct();
}

}  // namespace recovered
}  // namespace rr
