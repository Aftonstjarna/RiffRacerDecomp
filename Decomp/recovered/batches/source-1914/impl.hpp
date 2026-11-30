#ifndef UI_VISUAL_HANDLE_UPDATE_1C_HPP
#define UI_VISUAL_HANDLE_UPDATE_1C_HPP
#include <stdint.h>

// Original 32-bit singleton layout. The pool starts at singleton +4.
struct ResourceRecord { uint32_t name_offset; uint32_t references; };
struct ResourcePool {
    int16_t* handle_to_dense;
    int16_t* handle_to_dense_end;
    int16_t* handle_to_dense_capacity;
    int16_t* dense_to_handle;
    int16_t* dense_to_handle_end;
    int16_t* dense_to_handle_capacity;
    int16_t* free_handles;
    int16_t* free_handles_end;
    int16_t* free_handles_capacity;
    ResourceRecord* records;
    ResourceRecord* records_end;
    ResourceRecord* records_capacity;
    int16_t live_count;
    void remove(int32_t handle);
};
struct ResourceSingleton { uint8_t prefix[4]; ResourcePool pool; };
struct ResourceHandle { int32_t value; };
struct UiVisual {
    uint8_t unknown_00[12];
    UiVisual* next; // bitmap helper chain link, original +0x0c
    uint8_t unknown_10[12];
    int32_t handle;      // original +0x1c
    uint8_t unknown_20[0x150];
    uint32_t dirty_flags; // original +0x170
    void set_handle(const ResourceHandle& source);
};
// Engine dependencies, retained as interfaces rather than recovered here.
ResourceSingleton* ui_resource_manager_get();
void ui_visual_mark_chain(UiVisual* object);
#endif
