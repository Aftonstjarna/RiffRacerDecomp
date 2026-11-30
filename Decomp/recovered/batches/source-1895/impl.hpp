#ifndef RESOURCE_FLAG_BITMAP_UPDATE_HPP
#define RESOURCE_FLAG_BITMAP_UPDATE_HPP
#include <stdint.h>

// The original object contains a byte at +0x14; its other members are unknown.
struct ResourceFlagRecord {
    uint8_t unknown[0x14];
    uint8_t flag;
    void update_flag(uint8_t value);
};

// Port integration must bind these to the equivalent engine globals. They
// describe the 32-bit address of the record arena, bitmap words, and bit count.
extern uint32_t resource_record_base_address;
extern uint32_t* resource_flag_bitmap;
extern uint32_t resource_flag_bit_count;
#endif
