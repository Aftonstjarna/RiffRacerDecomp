#include "impl.hpp"

// Original VA 0x4b53c0 is a callee-cleaned function taking the output pointer;
// it returns that pointer. No incoming this pointer is used. Its globals and
// critical-section calls are represented by the explicit environment.
AllocatorStatistics* allocator_statistics_snapshot(AllocatorStatistics* result,
                                                    const AllocatorSnapshotEnvironment& env) {
    result->traversed_and_initial_bytes = 0;
    result->unflagged_block_count = 0;
    result->total_minus_traversed = 0;
    result->recorded_size = 0;
    result->total_minus_unflagged = 0;
    result->unflagged_and_initial_bytes = 0;
    env.enter(env.lock);
    if (*env.end_marker != 0) {
        const uint32_t start = *env.region_start;
        const uint32_t aligned = start + ((0u - start) & 7u);
        uint32_t unflagged_bytes = *env.initial_bytes + 0x20u;
        uint32_t traversed_bytes = unflagged_bytes;
        uint32_t count = 1;
        if (aligned >= start) {
            const uint32_t end = start + *env.region_size;
            uint32_t cursor = aligned;
            while (cursor < end && cursor != *env.end_marker) {
                const uint32_t header = *reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(cursor + 4u));
                if (header == 7u) break;
                const uint32_t bytes = header & ~3u;
                traversed_bytes += bytes;
                if ((header & 2u) == 0) {
                    unflagged_bytes += bytes;
                    ++count;
                }
                cursor += bytes;
                if (cursor < *env.region_start) break;
            }
        }
        const uint32_t total = *env.total_bytes;
        result->traversed_and_initial_bytes = traversed_bytes;
        result->unflagged_block_count = count;
        result->total_minus_traversed = total - traversed_bytes;
        result->recorded_size = *env.recorded_size;
        result->total_minus_unflagged = total - unflagged_bytes;
        result->unflagged_and_initial_bytes = unflagged_bytes;
    }
    env.leave(env.lock);
    return result;
}
