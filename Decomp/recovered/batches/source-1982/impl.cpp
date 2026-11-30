#include "impl.hpp"

// VA 0x41c5e0, thiscall, called by the capacity reservation at 0x440d5f.
// Caller supplies a valid range and enough capacity for all existing pairs.
void WorkerPairVector::reallocate(uint32_t capacity) {
    WorkerPair* replacement = 0;
    if (capacity) {
        if (capacity > 0x1fffffffu)
            worker_pair_allocation_failure();
        replacement = static_cast<WorkerPair*>(worker_pair_allocate(capacity * 8u));
        if (!replacement)
            worker_pair_allocation_failure();
    }
#ifdef _MSC_VER
    uint32_t constructed = 0;
    try {
#endif
        WorkerPair* destination = replacement;
        for (WorkerPair* source = begin; source != end; ++source, ++destination) {
            if (destination) {
                const char* text = reinterpret_cast<const char*>(
                    worker_pair_pool_base + source->name_offset + 4);
                worker_pair_construct_name(&destination->name_offset, text);
                destination->value = source->value;
#ifdef _MSC_VER
                ++constructed;
#endif
            }
        }
#ifdef _MSC_VER
    } catch (...) {
        for (uint32_t i = 0; i < constructed; ++i)
            worker_pair_release_name(&replacement[i].name_offset);
        worker_pair_deallocate(replacement);
        throw;
    }
#endif
    // Compute the original 32-bit signed byte difference, including when
    // begin is null; valid vectors have both endpoints null in that case.
    intptr_t byte_count = reinterpret_cast<intptr_t>(end) - reinterpret_cast<intptr_t>(begin);
    intptr_t count = byte_count / 8;
    if (begin) {
        for (WorkerPair* source = begin; source != end; ++source)
            worker_pair_release_name(&source->name_offset);
        worker_pair_deallocate(begin);
    }
    begin = replacement;
    capacity_end = reinterpret_cast<WorkerPair*>(reinterpret_cast<uintptr_t>(replacement) + capacity * 8u);
    end = reinterpret_cast<WorkerPair*>(reinterpret_cast<uintptr_t>(replacement) + count * 8);
}
