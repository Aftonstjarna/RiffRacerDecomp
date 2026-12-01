#ifndef RIFF_UI_UPDATE_LAYOUT_HPP
#define RIFF_UI_UPDATE_LAYOUT_HPP
#include <stdint.h>

namespace riff {
struct Layout;
struct Visual {
    void** vtable;
    uint8_t unknown04[0x64];
    float x, y;
    uint8_t unknown70[0x40];
    uint32_t anchor;
    uint8_t unknownb4[0xbc];
    uint32_t flags;
};
struct VisualEntry {
    Visual* visual;
    uint32_t unknown04;
    float offset_x, offset_y;
    uint32_t unknown10;
};
struct Layout {
    void** vtable;
    uint8_t unknown04[0x14];
    Layout* parent;
    uint8_t unknown1c[4];
    float x, y;
    float result_x, result_y;
    float width, height;
    uint32_t anchor;
    uint8_t unknown3c[0x70];
    float scale_x, scale_y;
    uint8_t unknownb4[0x40];
    float rotation;
    uint8_t unknownf8[0x7c];
    uint32_t flags;
    Layout** children_begin;
    Layout** children_end;
    uint32_t children_capacity;
    VisualEntry* visuals_begin;
    VisualEntry* visuals_end;
    void update_layout();
};
// Original 0x41f4a0 and 0x41f4d0 wrap the platform's precise cosine and
// sine, respectively. Port integration supplies these float-return bridges.
float layout_cos(float angle);
float layout_sin(float angle);
}
#endif
