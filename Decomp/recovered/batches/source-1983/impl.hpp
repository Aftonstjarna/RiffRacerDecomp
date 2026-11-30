#ifndef ALLOCATOR_STATISTICS_SNAPSHOT_HPP
#define ALLOCATOR_STATISTICS_SNAPSHOT_HPP
#include <stdint.h>

// Six 32-bit result words; the exact original field names are unknown.
struct AllocatorStatistics {
    uint32_t traversed_and_initial_bytes;
    uint32_t unflagged_block_count;
    uint32_t total_minus_traversed;
    uint32_t recorded_size;
    uint32_t total_minus_unflagged;
    uint32_t unflagged_and_initial_bytes;
};

// This explicit environment makes the original process globals and lock usable
// by a native port. The 32-bit addresses and arithmetic are intentional.
struct AllocatorSnapshotEnvironment {
    uint32_t* end_marker;       // original 0xc00b78
    uint32_t* initial_bytes;    // original 0xc00b6c
    uint32_t* total_bytes;      // original 0xc00d04
    uint32_t* recorded_size;    // original 0xc00d08
    uint32_t* region_start;     // original 0xc00d0c
    uint32_t* region_size;      // original 0xc00d10
    void* lock;                 // original 0xbfcbd0
    void (*enter)(void*);
    void (*leave)(void*);
};
AllocatorStatistics* allocator_statistics_snapshot(AllocatorStatistics* result,
                                                    const AllocatorSnapshotEnvironment& env);
#endif
