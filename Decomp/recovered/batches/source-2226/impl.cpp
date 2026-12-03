#include "impl.hpp"

// Exchanges the 16 bytes of two buffers as eight 16-bit words.
//
// The original loads the second word before the first word within each
// iteration and then stores both back, so partially overlapping buffers are
// processed exactly in ascending word order.  This loop performs the same
// two loads before either store and therefore preserves that observable
// behavior for overlap.  It also keeps the early return for equal buffers,
// which is the only case in which the original does not access either range.
void SWAP16_FASTCALL swap_16_bytes_two_buffers(uint16_t* first,
                                               uint16_t* second) {
    if (first == second)
        return;

    uint16_t* const end = first + 8;
    for (uint16_t* left = first, *right = second; left != end; ++left, ++right) {
        const uint16_t saved_left = *left;
        const uint16_t saved_right = *right;
        *left = saved_right;
        *right = saved_left;
    }
}
