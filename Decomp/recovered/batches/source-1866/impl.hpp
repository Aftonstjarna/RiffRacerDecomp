#ifndef WIDE_MOVE_ELEMENTS_HPP
#define WIDE_MOVE_ELEMENTS_HPP
#include <stdint.h>

// The original uses ECX and EDX for destination and source, respectively,
// and a caller-cleaned stack argument for count (an internal fastcall-like ABI).
// This portable entry point represents the same operation, not that ABI.
void* wide_move_elements(void* destination, const void* source, uint32_t count);

#endif
