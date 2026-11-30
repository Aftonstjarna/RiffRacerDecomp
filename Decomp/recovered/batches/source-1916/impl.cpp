#include "impl.hpp"

// Game.exe VA 0x520080. On 32-bit builds this models the original unsigned
// address arithmetic, including the null placement guard in its copy helper.
void WorkerRecord32Array::reallocate(uint32_t capacity) {
    unsigned char* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x07ffffffu)
            replacement = static_cast<unsigned char*>(worker_record32_allocate(capacity * 32u));
        if (!replacement)
            worker_record32_bad_alloc();
    }

    uintptr_t source = reinterpret_cast<uintptr_t>(begin);
    uintptr_t finish = reinterpret_cast<uintptr_t>(end);
    uintptr_t dest = reinterpret_cast<uintptr_t>(replacement);
    // The original helper snapshots the first 16 bytes and then each of the
    // four trailing words separately; this also preserves overlap behavior.
    while (source != finish) {
        if (dest != 0) {
            const unsigned char* from = reinterpret_cast<const unsigned char*>(source);
            unsigned char* to = reinterpret_cast<unsigned char*>(dest);
            unsigned char first[16];
            for (unsigned i = 0; i != 16; ++i) first[i] = from[i];
            for (unsigned i = 0; i != 16; ++i) to[i] = first[i];
            for (unsigned offset = 16; offset != 32; offset += 4) {
                unsigned char word[4];
                for (unsigned i = 0; i != 4; ++i) word[i] = from[offset + i];
                for (unsigned i = 0; i != 4; ++i) to[offset + i] = word[i];
            }
        }
        source += 32;
        dest += 32;
    }

    // Reload the fields after copying, as in the original, and compute the
    // occupied byte count before invoking delete. Update fields after delete.
    unsigned char* old_begin = begin;
    uintptr_t occupied = reinterpret_cast<uintptr_t>(end) - reinterpret_cast<uintptr_t>(old_begin);
    if (old_begin)
        worker_record32_deallocate(old_begin);
    uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    end = reinterpret_cast<unsigned char*>(base + (occupied & ~uintptr_t(31)));
    capacity_end = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(capacity * 32u));
    begin = replacement;
}
