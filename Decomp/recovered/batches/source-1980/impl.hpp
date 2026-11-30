#ifndef RIFF_FIXED_STRIDE_ARRAY_HPP
#define RIFF_FIXED_STRIDE_ARRAY_HPP
#include <stdint.h>
#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif
namespace riff {
// 32-bit address fields describe the original i386 layout, not host pointers.
struct PointerVector {
    uint32_t begin, end, capacity_end;
    // Port integration points: original VAs 0x42c2a0 and 0x426800.
    void RIFF_THISCALL append(const uint32_t* value);
    void RIFF_THISCALL reallocate(uint32_t capacity);
};
struct FixedStridePool {
    uint32_t block_count;       // +00, slots per allocation
    uint32_t unknown_04;
    PointerVector free_slots;   // +08
    PointerVector blocks;       // +14
    uint32_t active_requests;   // +20
    uint32_t direct_allocations;// +24
    uint32_t last_stride;       // +28
    uint32_t RIFF_THISCALL allocate(uint32_t requested_size, uint32_t stride);
};
}
// Integrator supplies the corresponding throwing allocation and length error.
extern "C" void* riff_pool_operator_new(uint32_t bytes);
extern "C" void* riff_pool_array_new(uint32_t bytes);
extern "C" void riff_pool_length_error(const char* message);
#endif
