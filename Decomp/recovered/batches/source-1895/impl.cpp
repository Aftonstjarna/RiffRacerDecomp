#include "impl.hpp"
#include <stdint.h>

uint32_t resource_record_base_address;
uint32_t* resource_flag_bitmap;
uint32_t resource_flag_bit_count;

// Game.exe VA 0x41f500, x86 thiscall. Address subtraction is intentionally
// modulo 2^32, including for a record preceding the recorded arena base.
void ResourceFlagRecord::update_flag(uint8_t value) {
    flag = value;
    uint32_t offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this))
                    - resource_record_base_address;
    uint32_t bit = (offset >> 5) * 2u + 1u;
    if (bit < resource_flag_bit_count) {
        uint32_t word = bit >> 5;
        uint32_t mask = uint32_t(1) << (bit & 31u);
        resource_flag_bitmap[word] &= ~mask;
        if (value != 0)
            resource_flag_bitmap[word] |= mask;
    }
}
