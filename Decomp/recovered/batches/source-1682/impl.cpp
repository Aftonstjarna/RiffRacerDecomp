#include "impl.hpp"

/* Game.exe VA 0x5a07d0..0x5a081a, RVA 0x1a07d0, 74 bytes.
   ECX = this (std::string layout above); the stack carries the hidden
   iterator return pointer, `first`, and `last`; RET 0xc.

   The original computes the two 32-bit pointer differences exactly like this:
     - data word selected from capacity (>= 16 means heap)
     - offset is 0 when `first` is null, otherwise first - data
     - count starts as the machine value of `last`; when `last` is non-null it
       subtracts `first`, otherwise it stays 0
     - 0x416660 is then called with (offset, count)
     - the storage word is selected again from capacity and the returned
       iterator is data + offset
   No assignment or copy happens anywhere in the routine; the only string
   mutation is the delegated erase.  The assigned registry name says
   "assign", but the instructions are a null-tolerant range erase.

   `first` is a raw pointer into this string in all three callers
   (0x5c1f58, 0x5c1fc7, 0x5c2024), so first - data is the erase offset.
   A reversed pair wraps to a large count, which 0x416660 clamps to a
   suffix deletion.  A null `last` yields count 0 (erase is then a no-op
   unless offset == size, where it only rewrites the terminator).  A null
   `first` yields offset 0 and a huge count.  Offset > size is rejected by
   0x416660 before any write; it is not validated here. */
NarrowStringIterator RIFF_THISCALL NarrowString::erase_range(const char* first,
                                                             const char* last) {
    char* base = capacity < 16 ? storage.local : storage.heap;

    uint32_t offset = 0;
    if (reinterpret_cast<uintptr_t>(first) != 0)
        offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(first) -
                                       reinterpret_cast<uintptr_t>(base));

    /* Mirrors the original's materialisation of the count: the last
       pointer's machine value is kept when it is null (zero), and only a
       non-null last pointer subtracts first. */
    uint32_t count = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(last));
    if (reinterpret_cast<uintptr_t>(last) != 0)
        count -= static_cast<uint32_t>(reinterpret_cast<uintptr_t>(first));

    erase(offset, count);

    /* The original reloads capacity after the call instead of reusing the
       first storage selection. */
    base = capacity < 16 ? storage.local : storage.heap;
    return NarrowStringIterator(base + offset);
}
