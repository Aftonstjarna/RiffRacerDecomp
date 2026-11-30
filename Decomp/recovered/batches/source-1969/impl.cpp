#include "impl.hpp"

// Game.exe 0x51fd40. The three fields are the beginning, logical end and
// allocation end. 0x520ad0 transfers bytes 0..53 of each 56-byte record;
// the last two bytes are padding and remain as supplied by the allocator.
void WorkerRecord56Vector::reallocate(uint32_t capacity) {
    unsigned char* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x04924924u)
            replacement = static_cast<unsigned char*>(worker_record56_allocate(capacity * 56u));
        if (!replacement)
            worker_record56_allocation_failure();
    }

    uintptr_t src = reinterpret_cast<uintptr_t>(first);
    uintptr_t end = reinterpret_cast<uintptr_t>(last);
    uintptr_t dst = reinterpret_cast<uintptr_t>(replacement);
    while (src != end) {
        if (dst != 0) {
            const unsigned char* from = reinterpret_cast<const unsigned char*>(src);
            unsigned char* to = reinterpret_cast<unsigned char*>(dst);
            // Each original 16-byte or 4-byte group is loaded before storing.
            unsigned char group[16];
            unsigned i;
            for (i = 0; i < 16; ++i) group[i] = from[i];
            for (i = 0; i < 16; ++i) to[i] = group[i];
            for (unsigned offset = 16; offset < 52; offset += 4) {
                for (i = 0; i < 4; ++i) group[i] = from[offset + i];
                for (i = 0; i < 4; ++i) to[offset + i] = group[i];
            }
            to[52] = from[52];
            to[53] = from[53];
        }
        src += 56;
        dst += 56;
    }

    // x86 subtracts pointers as 32-bit signed byte distances before division.
    int32_t bytes = static_cast<int32_t>(static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(last) - reinterpret_cast<uintptr_t>(first)));
    int32_t count = bytes / 56;
    if (first)
        worker_record56_deallocate(first);
    uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    first = replacement;
    limit = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(capacity * 56u));
    last = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(count) * 56u);
}
