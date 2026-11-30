#include "impl.hpp"

void WorkerRecord40Vector::reallocate(uint32_t capacity)
{
    unsigned char* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x06666666u)
            replacement = static_cast<unsigned char*>(worker_record40_allocate(static_cast<size_t>(capacity) * 40));
        if (!replacement)
            worker_record40_bad_alloc();
    }

    // 0x520a60 transfers forward, grouping its first 16 bytes, then six
    // four-byte fields. The null-destination check is repeated per record.
    uintptr_t source = reinterpret_cast<uintptr_t>(first);
    const uintptr_t finish = reinterpret_cast<uintptr_t>(last);
    uintptr_t target = reinterpret_cast<uintptr_t>(replacement);
    while (source != finish) {
        if (target != 0) {
            const unsigned char* from = reinterpret_cast<const unsigned char*>(source);
            unsigned char* to = reinterpret_cast<unsigned char*>(target);
            unsigned char group[16];
            for (unsigned i = 0; i != 16; ++i) group[i] = from[i];
            for (unsigned i = 0; i != 16; ++i) to[i] = group[i];
            for (unsigned offset = 16; offset != 40; offset += 4) {
                unsigned char field[4];
                for (unsigned i = 0; i != 4; ++i) field[i] = from[offset + i];
                for (unsigned i = 0; i != 4; ++i) to[offset + i] = field[i];
            }
        }
        source += 40;
        target += 40;
    }

    // The original uses signed 32-bit pointer difference divided by 40.
    int32_t difference = static_cast<int32_t>(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(last) - reinterpret_cast<uintptr_t>(first)));
    int32_t count = difference / 40;
    if (first) worker_record40_deallocate(first);
    uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    first = replacement;
    limit = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(capacity * 40u));
    last = reinterpret_cast<unsigned char*>(base + static_cast<uint32_t>(count) * 40u);
}
