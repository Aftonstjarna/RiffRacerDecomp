#include "impl.hpp"
#include <stdint.h>
namespace {
// SAR by two, preserving the original's 32-bit wraparound and signed shift.
uint32_t shift2(uint32_t x) {
    return (x >> 2) | ((x & 0x80000000u) ? 0xc0000000u : 0u);
}
}
namespace riff {
// Game.exe 0x442bd0..0x442cb1. The method returns a raw storage address;
// callers subsequently construct objects there. It does not construct elements.
uint32_t RIFF_THISCALL FixedStridePool::allocate(uint32_t requested_size,
                                                uint32_t stride) {
    if (requested_size != stride) {
        uint32_t result = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(
            riff_pool_operator_new(requested_size)));
        ++direct_allocations;
        return result;
    }
    ++active_requests;
    last_stride = stride;
    if (free_slots.begin == free_slots.end) {
        if (active_requests != 1u) {
            uint32_t result = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(
                riff_pool_operator_new(requested_size)));
            ++direct_allocations;
            --active_requests;
            return result;
        }
        uint32_t base = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(
            riff_pool_array_new(block_count * stride)));
        blocks.append(&base);
        uint32_t required = shift2(free_slots.end - free_slots.begin) + block_count;
        uint32_t capacity = shift2(free_slots.capacity_end - free_slots.begin);
        if (capacity < required) {
            if (required > 0x3fffffffu)
                riff_pool_length_error("vector<T> too long");
            free_slots.reallocate(required);
        }
        uint32_t slot = base + (block_count - 1u) * stride;
        if (slot >= base) {
            do {
                free_slots.append(&slot);
                slot -= stride;
            } while (slot >= base);
        }
    }
    uint32_t result = *reinterpret_cast<const uint32_t*>(
        static_cast<uintptr_t>(free_slots.end - 4u));
    free_slots.end -= 4u;
    return result;
}
}
