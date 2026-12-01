#include "impl.hpp"
extern "C" GraphicsRecord68* __attribute__((fastcall)) original_graphics_record68_copy_range(const GraphicsRecord68*, const GraphicsRecord68*, GraphicsRecord68*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

alignas(16) static unsigned char actual[768], oracle[768];
static unsigned fs_storage[16];
static const unsigned fs_head = 0x12345678u;

static int check(unsigned src, unsigned dst, unsigned count, unsigned pattern) {
    for (unsigned i = 0; i != sizeof(actual); ++i) {
        unsigned value = (i * 73u + pattern * 31u) ^ (i >> (pattern % 5));
        if (pattern == 0) value = 0;
        if (pattern == 1) value = 255;
        actual[i] = oracle[i] = static_cast<unsigned char>(value);
    }
    GraphicsRecord68* a = reinterpret_cast<GraphicsRecord68*>(actual + src);
    GraphicsRecord68* b = reinterpret_cast<GraphicsRecord68*>(oracle + src);
    GraphicsRecord68* d = reinterpret_cast<GraphicsRecord68*>(actual + dst);
    GraphicsRecord68* e = reinterpret_cast<GraphicsRecord68*>(oracle + dst);
    GraphicsRecord68* result = graphics_record68_copy_range(a, a + count, d);
    GraphicsRecord68* reference = original_graphics_record68_copy_range(b, b + count, e);
    if (test_get_fs_head() != fs_head) return 1;
    if (result != d + count || reference != e + count) return 2;
    for (unsigned i = 0; i != sizeof(actual); ++i)
        if (actual[i] != oracle[i]) return 3;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0] = fs_head;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_head) return 10;
    // 4-byte aligned destinations at every displacement, including exact
    // alias, both overlap directions, adjacent and disjoint ranges.
    for (unsigned pattern = 0; pattern != 5; ++pattern)
        for (unsigned count = 0; count != 4; ++count)
            for (unsigned dst = 16; dst <= 480; dst += 4) {
                int r = check(256, dst, count, pattern);
                if (r) return r;
            }
    // A null destination is skipped for a single record; no dereference.
    GraphicsRecord68* a = reinterpret_cast<GraphicsRecord68*>(actual + 256);
    GraphicsRecord68* b = reinterpret_cast<GraphicsRecord68*>(oracle + 256);
    GraphicsRecord68* r = graphics_record68_copy_range(a, a + 1, 0);
    GraphicsRecord68* o = original_graphics_record68_copy_range(b, b + 1, 0);
    if (test_get_fs_head() != fs_head) return 4;
    if (reinterpret_cast<uintptr_t>(r) != 68 || reinterpret_cast<uintptr_t>(o) != 68) return 5;
    for (unsigned i = 0; i != sizeof(actual); ++i) if (actual[i] != oracle[i]) return 6;
    // Empty range does not touch even an inaccessible destination.
    r = graphics_record68_copy_range(a, a, 0);
    o = original_graphics_record68_copy_range(b, b, 0);
    if (test_get_fs_head() != fs_head || r != 0 || o != 0) return 7;
    const char message[] = "PASS: record68 range differential tests\n";
    test_write(message, sizeof(message)-1);
    return 0;
}
