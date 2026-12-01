#include "impl.hpp"
#include <stddef.h>
using namespace riff;
extern "C" AnchorCoordinates* __attribute__((thiscall)) original_ui_anchor_coordinates(const UIAnchorObject*, AnchorCoordinates*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// The coordinator does not provide a mapping for the original jump table at
// 0x44910c. A local evidence-only link can map this non-executable data there.
const uint32_t anchor_dispatch[9] __attribute__((section(".anchor_dispatch"),used,aligned(4))) = {
    0x4490f6, 0x449056, 0x44906a, 0x44907e, 0x449092,
    0x4490a6, 0x4490ba, 0x4490ce, 0x4490e2
};
struct Guarded { uint32_t before; AnchorCoordinates point; uint32_t after; };
static bool equal(const void* a, const void* b, unsigned n) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < n; ++i) if (x[i] != y[i]) return false;
    return true;
}
static void initialize(UIAnchorObject& o, uint32_t value) {
    for (unsigned i = 0; i < sizeof(o.unknown); ++i) o.unknown[i] = (unsigned char)(i * 7 + 3);
    o.anchor = value;
}
static int check(uint32_t value, unsigned fs_head, bool mapped) {
    UIAnchorObject a, b; initialize(a, value); initialize(b, value);
    Guarded out_a = {0x10203040u, {-13.0f, 17.0f}, 0x50607080u};
    Guarded out_b = out_a;
    AnchorCoordinates* result = a.coordinates(&out_a.point);
    float expected_x = value <= 8 ? float(value % 3) * 0.5f : 0.0f;
    float expected_y = value <= 8 ? float(value / 3) * 0.5f : 0.0f;
    if (result != &out_a.point || out_a.point.x != expected_x || out_a.point.y != expected_y ||
        out_a.before != 0x10203040u || out_a.after != 0x50607080u || !equal(&a, &b, sizeof(a))) return 1;
    // In-range branches require the original external table. Never call them
    // when the trusted linker has not mapped that table.
    if (value <= 8 && !mapped) return 0;
    AnchorCoordinates* original_result = original_ui_anchor_coordinates(&b, &out_b.point);
    if (test_get_fs_head() != fs_head) return 2;
    if (original_result != &out_b.point || !equal(&out_a, &out_b, sizeof(out_a)) || !equal(&a, &b, sizeof(a))) return 3;
    return 0;
}
extern "C" int test_main() {
    if (offsetof(UIAnchorObject, anchor) != 0x38 || sizeof(AnchorCoordinates) != 8) return 1;
    uint32_t fs_storage[8] = {0x13579bdfu};
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 2;
    const bool mapped = (uintptr_t)anchor_dispatch == 0x44910c;
    const uint32_t cases[] = {0,1,2,3,4,5,6,7,8,9,10,0x7fffffffu,0x80000000u,0xffffffffu};
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        int status = check(cases[i], fs_storage[0], mapped);
        if (status) return 10 + status;
    }
    return 0;
}
