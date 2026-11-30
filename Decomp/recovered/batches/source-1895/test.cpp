#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>

extern "C" void __attribute__((thiscall)) original_resource_flag_bitmap_update(ResourceFlagRecord*, uint8_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The trusted linker maps this test-owned section at 0xbf0000.
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
static uint32_t fs_storage[8];
static uint8_t original_arena[0x220] __attribute__((aligned(32)));
static uint8_t recovered_arena[0x220] __attribute__((aligned(32)));
static uint32_t original_bits[8];
static uint32_t recovered_bits[8];

static void global32(unsigned offset, uint32_t value) {
    *reinterpret_cast<uint32_t*>(shared_globals + offset) = value;
}
static int same(const void* a, const void* b, unsigned n) {
    const uint8_t* x = static_cast<const uint8_t*>(a);
    const uint8_t* y = static_cast<const uint8_t*>(b);
    for (unsigned i = 0; i < n; ++i) if (x[i] != y[i]) return 0;
    return 1;
}
static uint32_t addr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }

// Each pair uses the same relative address and preexisting bytes, then checks
// the entire arena, bitmap and global fixture for unwanted side effects.
static int run_case(unsigned position, uint32_t delta, uint32_t count, uint8_t value, uint32_t seed, int null_bitmap) {
    for (unsigned i = 0; i < sizeof(original_arena); ++i)
        original_arena[i] = recovered_arena[i] = static_cast<uint8_t>((i * 37u + seed) & 255u);
    for (unsigned i = 0; i < 8; ++i)
        original_bits[i] = recovered_bits[i] = seed ^ (0x9e3779b9u * (i + 1));
    ResourceFlagRecord* o = reinterpret_cast<ResourceFlagRecord*>(original_arena + position);
    ResourceFlagRecord* c = reinterpret_cast<ResourceFlagRecord*>(recovered_arena + position);
    global32(0xcc0c, addr(o) - delta);
    global32(0x107b0, null_bitmap ? 0 : addr(original_bits));
    global32(0x107b4, count);
    resource_record_base_address = addr(c) - delta;
    resource_flag_bitmap = null_bitmap ? 0 : recovered_bits;
    resource_flag_bit_count = count;
    unsigned fs_before = test_get_fs_head();
    original_resource_flag_bitmap_update(o, value);
    if (test_get_fs_head() != fs_before) return 1;
    c->update_flag(value);
    if (!same(original_arena, recovered_arena, sizeof(original_arena))) return 2;
    if (!same(original_bits, recovered_bits, sizeof(original_bits))) return 3;
    if (*reinterpret_cast<uint32_t*>(shared_globals + 0xcc0c) != addr(o) - delta ||
        *reinterpret_cast<uint32_t*>(shared_globals + 0x107b0) != (null_bitmap ? 0u : addr(original_bits)) ||
        *reinterpret_cast<uint32_t*>(shared_globals + 0x107b4) != count) return 4;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0] = 0x5a93c761u;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 10;
    // Includes word transitions, both sides of each bound, zero and noncanonical
    // nonzero flag bytes, and unaligned offsets within the same 32-byte slot.
    const uint32_t deltas[] = {0, 1, 31, 32, 479, 480, 511, 512, 991, 992, 1023, 1024, 2016, 2047, 2048};
    const uint8_t values[] = {0, 1, 2, 0x80, 0xff};
    for (unsigned d = 0; d < sizeof(deltas)/sizeof(deltas[0]); ++d) {
        uint32_t bit = (deltas[d] >> 5) * 2u + 1u;
        uint32_t counts[] = {0, bit, bit + 1, bit + 2, 256};
        for (unsigned n = 0; n < 5; ++n)
            for (unsigned v = 0; v < sizeof(values); ++v) {
                int e = run_case(64, deltas[d], counts[n], values[v], 0x2d8b7311u + d * 79 + n * 13 + v, 0);
                if (e) return 20 + e;
            }
    }
    // Out-of-range and wrapping subtraction must avoid dereferencing null bitmap.
    if (run_case(64, 0xffffffffu, 256, 0xff, 7, 1)) return 30;
    if (run_case(64, 0, 1, 1, 9, 1)) return 31;
    return 0;
}
