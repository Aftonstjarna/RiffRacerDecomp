#include "impl.hpp"
#include <stdint.h>

extern "C" float original_floor_float(float);
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The accepted import thunk jumps to this test-owned IAT slot. The callback
// stands in for the separately imported CRT function, not the real CRT.
extern "C" {
__attribute__((section(".shared_iat"), used, aligned(4)))
unsigned char shared_iat[4096] = {};
}
static unsigned calls;
static double observed;

// GCC emits an x87 return for this cdecl double function. Separate code for
// floor uses integer operations on IEEE double bits, avoiding any math runtime.
extern "C" double floor(double x) {
    ++calls;
    observed = x;
    union { double d; uint64_t u; } v;
    v.d = x;
    const unsigned exponent = static_cast<unsigned>((v.u >> 52) & 0x7ff);
    if (exponent == 0x7ff || (v.u << 1) == 0 || exponent >= 1075) return x;
    if (exponent < 1023) {
        if (v.u >> 63) return -1.0;
        return 0.0;
    }
    const unsigned fraction_bits = 1075 - exponent;
    const uint64_t mask = (uint64_t(1) << fraction_bits) - 1;
    if ((v.u & mask) == 0) return x;
    v.u &= ~mask;
    if (v.u >> 63) v.u += uint64_t(1) << fraction_bits;
    return v.d;
}
static unsigned bits(float x) {
    union { float f; unsigned u; } v;
    v.f = x;
    return v.u;
}
static float from_bits(unsigned u) {
    union { float f; unsigned u; } v;
    v.u = u;
    return v.f;
}
static uint64_t double_bits(double x) {
    union { double d; uint64_t u; } v;
    v.d = x;
    return v.u;
}
static bool check(unsigned u) {
    const float x = from_bits(u);
    calls = 0;
    const float expected = original_floor_float(x);
    const unsigned orig_calls = calls;
    const uint64_t orig_argument = double_bits(observed);
    if (test_get_fs_head() != 0x13579bdf) return false;
    calls = 0;
    const float actual = recovered_floor_float(x);
    return orig_calls == 1 && calls == 1 &&
           orig_argument == double_bits(observed) && bits(expected) == bits(actual) &&
           test_get_fs_head() == 0x13579bdf;
}
extern "C" int test_main() {
    unsigned fs_storage[8] = {0x13579bdf};
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 1;
    *reinterpret_cast<double (**)(double)>(shared_iat + 0x418) = &floor;
    const unsigned saved = test_get_mxcsr();
    test_set_mxcsr(0x1f80);
    const unsigned edges[] = {
        0, 0x80000000, 1, 0x80000001, 0x007fffff, 0x807fffff,
        0x00800000, 0x80800000, 0x3effffff, 0xbeffffff, 0x3f000000,
        0xbf000000, 0x3f7fffff, 0xbf7fffff, 0x3f800000, 0xbf800000,
        0x3f800001, 0xbf800001, 0x3fc00000, 0xbfc00000, 0x4affffff,
        0xcaffffff, 0x4b000000, 0xcb000000, 0x4b800000, 0xcb800000,
        0x7f7fffff, 0xff7fffff, 0x7f800000, 0xff800000, 0x7fc12345,
        0xffc54321
    };
    for (unsigned i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i)
        if (!check(edges[i])) { test_set_mxcsr(saved); return 2; }
    unsigned state = 0x5a17e341;
    for (unsigned i = 0; i < 10000; ++i) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        if ((state & 0x7f800000) == 0x7f800000) continue;
        if (!check(state)) { test_set_mxcsr(saved); return 3; }
    }
    test_set_mxcsr(saved);
    return 0;
}
