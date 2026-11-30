#include "impl.hpp"

// Game.exe VA 0x51ff50. Its helper at 0x520bb0 copies in three 16-byte
// blocks followed by nine 4-byte words. Preserve that order even if a test
// allocator returns storage overlapping the old range.
void WorkerRecord84Array::reallocate(uint32_t capacity) {
    unsigned char* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x030c30c3u)
            replacement = static_cast<unsigned char*>(worker_record84_allocate(capacity * 84u));
        if (!replacement)
            worker_record84_bad_alloc();
    }

    uintptr_t source = reinterpret_cast<uintptr_t>(begin);
    uintptr_t finish = reinterpret_cast<uintptr_t>(end);
    uintptr_t dest = reinterpret_cast<uintptr_t>(replacement);
    while (source != finish) {
        if (dest != 0) {
            const unsigned char* from = reinterpret_cast<const unsigned char*>(source);
            unsigned char* to = reinterpret_cast<unsigned char*>(dest);
            for (unsigned offset = 0; offset < 84;) {
                unsigned count = offset < 48 ? 16 : 4;
                unsigned char chunk[16];
                for (unsigned i = 0; i < count; ++i) chunk[i] = from[offset + i];
                for (unsigned i = 0; i < count; ++i) to[offset + i] = chunk[i];
                offset += count;
            }
        }
        source += 84;
        dest += 84;
    }

    // Original subtraction wraps in 32 bits, then divides the signed result
    // by 84 toward zero. Reload after the helper and before the delete hook.
    unsigned char* old_begin = begin;
    uint32_t difference = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(end)) -
                          static_cast<uint32_t>(reinterpret_cast<uintptr_t>(old_begin));
    // Divide the magnitude so no out-of-range unsigned-to-signed conversion
    // or signed overflow is needed, even for the most negative difference.
    int32_t size = difference < 0x80000000u
        ? static_cast<int32_t>(difference / 84u)
        : -static_cast<int32_t>((0u - difference) / 84u);
    if (old_begin)
        worker_record84_deallocate(old_begin);
    uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    begin = replacement;
    capacity_end = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(capacity * 84u));
    end = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(size) * 84u);
}
