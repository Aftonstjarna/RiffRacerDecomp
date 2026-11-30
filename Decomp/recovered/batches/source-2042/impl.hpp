#ifndef RIFF_UI_SPRITE_SET_HANDLE_HPP
#define RIFF_UI_SPRITE_SET_HANDLE_HPP
#include <stdint.h>

// Layout observed in the 32-bit executable. The pool owns the rest of these
// arrays and their lifetime; indices in handle_to_dense are signed shorts.
struct UiPoolRecord { uint32_t name_offset; uint32_t references; };
struct UiResourcePool {
    int16_t* handle_to_dense;
    int16_t* handle_to_dense_end;
    int16_t* handle_to_dense_capacity;
    int16_t* dense_to_handle;
    int16_t* dense_to_handle_end;
    int16_t* dense_to_handle_capacity;
    int16_t* free_handles;
    int16_t* free_handles_end;
    int16_t* free_handles_capacity;
    UiPoolRecord* records;
    UiPoolRecord* records_end;
    UiPoolRecord* records_capacity;
    int16_t live_count;
    void remove(int32_t handle);
};
struct UiPoolSingleton { uint8_t prefix[4]; UiResourcePool pool; };
struct UiHandle { int32_t value; void assign(const UiHandle& source); };

// External engine integration points, not recovered by this task.
UiPoolSingleton* ui_resource_singleton_get();
const char* ui_resource_arena_base();

struct UiSprite {
    uint8_t unknown[0x13c];
    UiHandle handle_13c;
    void set_handle_13c(const UiHandle& source);
};
#endif
