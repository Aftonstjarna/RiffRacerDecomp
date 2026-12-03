#include "impl.hpp"

// Preserve the original group granularity: every byte of a group is read
// before any byte of that group is written. The volatile staging prevents an
// optimiser from turning the sequence into a whole-record memcpy, which would
// change the observable result when source and destination overlap.
static void copy_group_ordered(const unsigned char* source, unsigned char* destination,
                               unsigned count) {
    volatile unsigned char staged[16];
    for (unsigned i = 0; i != count; ++i)
        staged[i] = source[i];
    for (unsigned i = 0; i != count; ++i)
        destination[i] = staged[i];
}

Record40* record40_range_copy_52c9b0(const Record40* first, const Record40* last,
                                     Record40* destination) {
    // The original advances raw addresses and compares ECX with EDX, so model
    // the loop with integer addresses rather than typed pointer arithmetic.
    uintptr_t source = reinterpret_cast<uintptr_t>(first);
    const uintptr_t finish = reinterpret_cast<uintptr_t>(last);
    uintptr_t target = reinterpret_cast<uintptr_t>(destination);

    while (source != finish) {
        if (target != 0) {
            const unsigned char* from = reinterpret_cast<const unsigned char*>(source);
            unsigned char* to = reinterpret_cast<unsigned char*>(target);
            copy_group_ordered(from, to, 16);         // movdqu 16 bytes
            copy_group_ordered(from + 16, to + 16, 16); // movdqu 16 bytes
            copy_group_ordered(from + 32, to + 32, 8);  // movq 8 bytes
        }
        // A null destination still advances, so a multi-record null copy would
        // next write at absolute address 40, exactly as the original does.
        source += 40;
        target += 40;
    }
    return reinterpret_cast<Record40*>(target);
}
