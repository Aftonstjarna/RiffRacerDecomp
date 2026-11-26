#include "impl.hpp"

// Game.exe 0x576e80..0x576edd (93 bytes), verified against direct original
// disassembly.  The routine is a two-operand narrow-string concatenation helper
// used twice while an HTTP request header is assembled.  It does not touch the
// request object itself: it chooses which temporary string buffer can be reused,
// concatenates there, move-constructs the result into the caller's output slot
// and returns that slot.
//
// Observed entry state:
//   ECX = uninitialized output object (also the returned pointer)
//   EDX = left operand (first string)
//   [EBP+8] = right operand (second string)
//   caller removes the one stack argument (plain RET, no callee pop)
// The output object is never read before move construction.  The dead local
// initialized to zero at [EBP-4] is never read by the original.
//
// Decision expressed by 0x576e80:
//   left_spare  = left.capacity  - left.length
//   right_spare = right.capacity - right.length
//   if right.length <= left_spare            -> append into left
//   else if right_spare >= left.length       -> insert left at offset 0 of right
//   else                                     -> append into left (grows)
// In both reachable non-growing cases the selected string is the move source.
// The unsigned comparisons and the wrapping 32-bit subtraction are preserved.
NarrowString* http_request_header_append(NarrowString* output,
                                         NarrowString* left,
                                         NarrowString* right) {
    const uint32_t left_spare = left->capacity - left->length;

    if (right->length > left_spare &&
        right->capacity - right->length >= left->length) {
        // Reuse the right buffer: move left to the front of right.
        NarrowString* result = right->insert_string_range(0, left, 0, 0xffffffffu);
        output->move_construct(result);
    } else {
        // Reuse the left buffer: append all of right.
        NarrowString* result = left->append_substring(right, 0, 0xffffffffu);
        output->move_construct(result);
    }
    return output;
}
