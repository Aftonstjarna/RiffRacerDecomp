#ifndef NARROW_MOVE_STORAGE_HPP
#define NARROW_MOVE_STORAGE_HPP
#include <stdint.h>

// Original 32-bit narrow-string representation at 0x416fa0.
// The first four storage bytes hold the pointer in heap mode.
struct NarrowStorage {
    unsigned char storage[16];
    uint32_t length;
    uint32_t capacity;
    void move_storage_from(NarrowStorage* source);
};
#endif
