#include "impl.hpp"

namespace riff {

ArrayDeleteImport three_pointer_array_delete = 0;
ScalarDeleteImport three_pointer_scalar_delete = 0;

// Original VA 0x55ed40..0x55ed7c (the following byte is INT3 padding).
//
// Order is significant.  The original loads the delete[] import pointer once
// into a register before the first release, then for each owned pointer pushes
// the value at +0x18, +0x0c, +0x00, calls that cached pointer and immediately
// stores zero back to the same field.  It does not test for null: the import is
// called with null too.  After the third clear it pushes this, clears +0x00
// (already zero) and calls the scalar operator-delete slot.  EAX receives the
// original this pointer and is returned after the delete call.
//
// The single stack argument is never read; it is retained so the C++ member
// has the original thiscall argument count and RET 4 stack cleanup.  Deleting
// this and then returning the stale pointer reproduces the original ABI, but a
// caller must not dereference the returned pointer after actual deallocation.
ThreePointerRecord* RIFF_THISCALL
ThreePointerRecord::dispose(uint32_t unused_argument) {
    (void)unused_argument;

    // Local copy models the original's one-time load of IAT slot 0x92d4a0.
    ArrayDeleteImport const array_delete = three_pointer_array_delete;

    array_delete(owned_18);
    owned_18 = 0;

    array_delete(owned_0c);
    owned_0c = 0;

    array_delete(owned_00);
    owned_00 = 0;

    // Slot 0x92d4b0 is read at this call, not at entry.
    three_pointer_scalar_delete(this);

    return this;
}

} // namespace riff
