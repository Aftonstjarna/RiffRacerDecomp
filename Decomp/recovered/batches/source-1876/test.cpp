#include "impl.hpp"
#include <stdint.h>

extern "C" float __attribute__((cdecl)) original_float_pow_precise_bridge(float, float);
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);

// The internal import takes two scalar doubles in XMM0 and XMM1 and returns
// one in XMM0. This controlled stand-in observes the bridge, not CRT pow.
extern "C" {
__attribute__((section(".shared_iat"), used, aligned(4))) unsigned char shared_iat[4096] = {};
}
static uint32_t calls, marker, observed_marker;
static uint64_t observed_base, observed_exponent, response;
union FloatBits { float value; uint32_t bits; };
union DoubleBits { double value; uint64_t bits; };

static double dependency(double base, double exponent)
{
    DoubleBits b, e, result;
    b.value = base; e.value = exponent;
    observed_base = b.bits; observed_exponent = e.bits;
    ++calls; observed_marker = marker ^ 0x13579bdfu;
    result.bits = response;
    return result.value;
}
extern "C" double __attribute__((sseregparm, noinline)) test_sse_power(double base, double exponent)
{
    return dependency(base, exponent);
}

static bool check(uint32_t base_bits, uint32_t exponent_bits, uint64_t output, unsigned control)
{
    FloatBits b, e, actual, expected;
    b.bits = base_bits; e.bits = exponent_bits; response = output;
    marker = 0x87654321u; calls = 0; observed_base = observed_exponent = 0; observed_marker = 0;
    test_set_mxcsr(control);
    actual.value = float_pow_precise_bridge(b.value, e.value, dependency);
    const unsigned actual_flags = test_get_mxcsr();
    const uint32_t actual_calls = calls, actual_marker = observed_marker;
    const uint64_t actual_base = observed_base, actual_exponent = observed_exponent;
    calls = 0; observed_base = observed_exponent = 0; observed_marker = 0;
    test_set_mxcsr(control);
    expected.value = original_float_pow_precise_bridge(b.value, e.value);
    const unsigned expected_flags = test_get_mxcsr();
    return actual.bits == expected.bits && actual_calls == 1 && calls == 1 &&
        actual_base == observed_base && actual_exponent == observed_exponent &&
        actual_marker == observed_marker && marker == 0x87654321u &&
        actual_flags == expected_flags;
}

extern "C" int test_main()
{
    *reinterpret_cast<void (**)(void)>(shared_iat + 0x424) =
        reinterpret_cast<void (*)(void)>(test_sse_power);
    const uint32_t inputs[] = {0, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x40000000u, 0x3f000000u, 0x7f7fffffu, 1, 0x80000001u,
        0x007fffffu, 0x00800000u, 0x7f800000u, 0xff800000u,
        0x7fc12345u, 0xffc54321u, 0x7f812345u};
    const uint64_t outputs[] = {0, 0x8000000000000000ull, 0x3ff0000000000000ull,
        0xbfe0000000000000ull, 0x3ff0000010000000ull, 0x3ff0000030000000ull,
        0x3690000000000000ull, 0x36a0000000000000ull, 0x47f0000000000000ull,
        0x7ff0000000000000ull, 0xfff0000000000000ull,
        0x7ff8123456789abcull, 0x7ff0123456789abcull};
    const unsigned saved = test_get_mxcsr();
    int result = 0;
    for (unsigned mode = 0; mode != 4; ++mode) {
        for (unsigned rounding = 0; rounding != 4; ++rounding) {
            const unsigned control = (saved & ~0xe07fu) | 0x1f80u | (rounding << 13)
                | ((mode & 1) ? 0x40u : 0) | ((mode & 2) ? 0x8000u : 0);
            for (unsigned i = 0; i != sizeof(inputs)/sizeof(inputs[0]); ++i)
                for (unsigned j = 0; j != sizeof(inputs)/sizeof(inputs[0]); ++j)
                    for (unsigned k = 0; k != sizeof(outputs)/sizeof(outputs[0]); ++k)
                        if (!check(inputs[i], inputs[j], outputs[k], control)) result = 1;
        }
    }
    test_set_mxcsr(saved);
    for (unsigned i = 0; i != sizeof(shared_iat); ++i) {
        if (i >= 0x424 && i < 0x428) continue;
        if (shared_iat[i] != 0) result = 2;
    }
    return result;
}
