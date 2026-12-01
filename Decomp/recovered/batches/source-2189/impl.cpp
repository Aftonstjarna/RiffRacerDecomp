#include "impl.hpp"

namespace riff {
namespace {
struct Point { float x, y; };
Point anchor_point(uint32_t anchor) {
    Point p = {0.0f, 0.0f};
    if (anchor <= 8) {
        p.x = static_cast<float>(anchor % 3) * 0.5f;
        p.y = static_cast<float>(anchor / 3) * 0.5f;
    }
    return p;
}
#if defined(_MSC_VER)
typedef void (__thiscall *DeleteFunction)(void*, unsigned);
typedef void (__thiscall *UpdateFunction)(Layout*);
#elif defined(__i386__)
typedef void (__attribute__((thiscall)) *DeleteFunction)(void*, unsigned);
typedef void (__attribute__((thiscall)) *UpdateFunction)(Layout*);
#else
typedef void (*DeleteFunction)(void*, unsigned);
typedef void (*UpdateFunction)(Layout*);
#endif
// The visual's first vtable contains a byte offset to a separate reference
// counted base, whose first word is its destructor vtable. The representation
// and ownership policy outside this temporary retain/release remain unknown.
void retain(Visual* v) {
    uint32_t offset = reinterpret_cast<uint32_t*>(v->vtable)[1];
    uint32_t* count = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(v) + offset + 4);
    ++*count;
}
void release(Visual* v) {
    uint32_t offset = reinterpret_cast<uint32_t*>(v->vtable)[1];
    uint8_t* base = reinterpret_cast<uint8_t*>(v) + offset;
    uint32_t* count = reinterpret_cast<uint32_t*>(base + 4);
    if (--*count == 0) {
        void** table = *reinterpret_cast<void***>(base);
        reinterpret_cast<DeleteFunction>(table[0])(base, 1);
    }
}
}
void Layout::update_layout() {
    Layout* p = parent;
    Layout* transform = p;
    if (flags & 0x400u) transform = p ? p->parent : 0;
    float dx = 0.0f, dy = 0.0f;
    if (transform) {
        float sx = transform->scale_x * x - x;
        float sy = transform->scale_y * y - y;
        // XOR with the float sign bit, including signed zero and NaN payloads.
        union { float f; uint32_t u; } angle;
        angle.f = transform->rotation;
        angle.u ^= 0x80000000u;
        float c = layout_cos(angle.f);
        float s = layout_sin(angle.f);
        float tx = x + sx;
        float ty = y + sy;
        dx = (ty * s + tx * c) - x;
        dy = (ty * c - tx * s) - y;
    }
    float origin_x = x, origin_y = y;
    if (p) {
        Point pa = anchor_point(p->anchor);
        float px = p->result_x + pa.x * p->width;
        float py = p->result_y + pa.y * p->height;
        origin_x = x + px;
        origin_y = y + py;
    }
    Point own = anchor_point(anchor);
    float ax = own.x * width;
    float ay = own.y * height;
    result_x = dx + (origin_x - ax);
    result_y = dy + (origin_y - ay);
    for (VisualEntry* entry = visuals_begin; entry != visuals_end; ++entry) {
        Visual* visual = entry->visual;
        if (!visual) continue;
        retain(visual);
        visual->flags |= 0x2000u;
        visual->anchor = anchor;
        float new_x = entry->offset_x + (result_x + ax);
        float new_y = entry->offset_y + (result_y + ay);
        if (visual->x != new_x || visual->y != new_y) visual->flags |= 1u;
        visual->x = new_x;
        visual->y = new_y;
        release(visual);
    }
    for (Layout** child = children_begin; child != children_end; ++child) {
        Layout* object = *child;
        reinterpret_cast<UpdateFunction>(object->vtable[0x74 / 4])(object);
    }
}
}
