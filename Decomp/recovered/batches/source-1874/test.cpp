#include "impl.hpp"
#include <stdint.h>

extern "C" float __attribute__((cdecl)) original_float_sin_precise_bridge(float);
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);
extern "C" void test_write(const char*, unsigned);

// The import at 0x92d420 uses the MSVC internal SSE2 ABI: one double in
// XMM0 and a double in XMM0 on return. GCC i386 sseregparm models it.
extern "C" {
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4))) = {};
}
static unsigned calls;
static uint64_t seen;
static uint64_t response;
union DoubleBits { double value; uint64_t bits; };
union FloatBits { float value; uint32_t bits; };

static double dependency(double value) {
    DoubleBits x; x.value = value; seen = x.bits; ++calls;
    DoubleBits result; result.bits = response; return result.value;
}
extern "C" double __attribute__((sseregparm)) test_sse_sin(double value) {
    return dependency(value);
}

static bool check(uint32_t input, uint64_t output, unsigned mxcsr) {
    FloatBits x; x.bits = input;
    response = output;
    calls = 0; seen = 0;
    test_set_mxcsr(mxcsr);
    FloatBits actual; actual.value = float_sin_precise_bridge(x.value, dependency);
    unsigned actual_flags = test_get_mxcsr();
    unsigned actual_calls = calls; uint64_t actual_seen = seen;
    calls = 0; seen = 0;
    test_set_mxcsr(mxcsr);
    FloatBits expected; expected.value = original_float_sin_precise_bridge(x.value);
    unsigned expected_flags = test_get_mxcsr();
    return actual.bits == expected.bits && calls == 1 && actual_calls == 1 &&
        seen == actual_seen && actual_flags == expected_flags;
}

extern "C" int test_main() {
    *reinterpret_cast<void (**)(void)>(shared_iat + 0x420) =
        reinterpret_cast<void (*)(void)>(test_sse_sin);
    unsigned saved = test_get_mxcsr();
    const uint32_t inputs[] = {0, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x3fc90fdbu, 0x7f7fffffu, 1, 0x007fffffu, 0x00800000u,
        0x7f800000u, 0xff800000u, 0x7fc12345u, 0xffc12345u, 0x7f812345u};
    const uint64_t outputs[] = {0, 0x8000000000000000ull,
        0x3feaed548f090ceeull, 0xbfeaed548f090ceeull,
        0x3ff0000010000000ull, 0x3ff0000030000000ull,
        0x3690000000000000ull, 0x36a0000000000000ull,
        0x47f0000000000000ull, 0x7ff0000000000000ull,
        0xfff0000000000000ull, 0x7ff8123456789000ull};
    for (unsigned mode = 0; mode != 4; ++mode) {
      for (unsigned rounding = 0; rounding != 4; ++rounding) {
        unsigned control = (saved & ~0xe07fu) | 0x1f80u | (rounding << 13)
                         | ((mode & 1) ? 0x40u : 0) | ((mode & 2) ? 0x8000u : 0);
        for (unsigned i = 0; i < sizeof(inputs)/sizeof(inputs[0]); ++i)
            for (unsigned j = 0; j < sizeof(outputs)/sizeof(outputs[0]); ++j)
                if (!check(inputs[i], outputs[j], control)) {
                    test_set_mxcsr(saved); return 1;
                }
      }
    }
    for (unsigned i = 0; i < sizeof(shared_iat); ++i) {
        if (i >= 0x420 && i < 0x424) continue;
        if (shared_iat[i] != 0) { test_set_mxcsr(saved); return 2; }
    }
    test_set_mxcsr(saved);
    const char message[] = "float sine bridge: comparisons passed\n";
    test_write(message, sizeof(message)-1);
    return 0;
}
