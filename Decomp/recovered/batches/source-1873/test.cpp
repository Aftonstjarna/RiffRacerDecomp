#include "impl.hpp"
#include <stdint.h>

extern "C" float original_float_cos_precise_bridge(float);
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);

// The CRT helper's i386 SSE ABI uses the low lane of XMM0 for its argument
// and return. GCC vector arguments and results use that same register. This
// test callback is a controlled substitute, not an implementation of cosine.
typedef double DoubleLanes __attribute__((vector_size(16)));
static uint32_t calls;
static uint64_t seen;
static uint64_t response;
static uint32_t marker;
static uint32_t marker_after;

static uint64_t double_bits(double x) { union { double d; uint64_t u; } v; v.d = x; return v.u; }
static double double_from_bits(uint64_t x) { union { double d; uint64_t u; } v; v.u = x; return v.d; }
static uint32_t float_bits(float x) { union { float f; uint32_t u; } v; v.f = x; return v.u; }
static float float_from_bits(uint32_t x) { union { float f; uint32_t u; } v; v.u = x; return v.f; }

static double controlled_cosine(double x)
{
    ++calls;
    seen = double_bits(x);
    marker_after = marker ^ 0x12345678u;
    return double_from_bits(response);
}
extern "C" __attribute__((noinline)) DoubleLanes oracle_cosine(DoubleLanes x)
{
    DoubleLanes result = { controlled_cosine(x[0]), 0.0 };
    return result;
}

// Exact-sized audited writable import region; only the cosine slot is changed.
extern "C" { __attribute__((section(".shared_iat"), used, aligned(4))) unsigned char shared_iat[4096]; }

static int check(uint32_t input, uint64_t output, unsigned mode)
{
    const unsigned mask = 0x1f80u | mode;
    response = output;
    marker = 0xbad43122u;
    calls = 0; seen = 0; marker_after = 0;
    test_set_mxcsr(mask);
    volatile float actual = original_float_cos_precise_bridge(float_from_bits(input));
    const uint32_t actual_bits = float_bits(actual);
    const uint64_t actual_seen = seen;
    const uint32_t actual_calls = calls, actual_marker = marker_after;
    const unsigned actual_flags = test_get_mxcsr();
    calls = 0; seen = 0; marker_after = 0;
    test_set_mxcsr(mask);
    volatile float recovered = float_cos_precise_bridge(float_from_bits(input), controlled_cosine);
    const uint32_t recovered_bits = float_bits(recovered);
    const unsigned recovered_flags = test_get_mxcsr();
    return actual_bits == recovered_bits && actual_seen == seen &&
           actual_calls == 1 && calls == 1 && actual_marker == marker_after &&
           marker == 0xbad43122u && actual_flags == recovered_flags;
}

extern "C" int test_main()
{
    *reinterpret_cast<void (**)(void)>(&shared_iat[0x42c]) = reinterpret_cast<void (*)(void)>(oracle_cosine);
    const uint32_t inputs[] = { 0, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x40490fdbu, 0x7f7fffffu, 1, 0x80000001u, 0x00800000u,
        0x7f800000u, 0xff800000u, 0x7fc12345u, 0xffc54321u, 0x7f812345u };
    const uint64_t outputs[] = { 0, 0x8000000000000000ull, 0x3ff0000000000000ull,
        0xbfe0000000000000ull, 0x3ff0000010000000ull, 0x3ff0000030000000ull,
        0x47f0000000000000ull, 1, 0x7ff0000000000000ull,
        0xfff0000000000000ull, 0x7ff8123456789abcull, 0x7ff0123456789abcull };
    unsigned saved = test_get_mxcsr();
    int ok = 1;
    for (unsigned m = 0; m != 4; ++m)
        for (unsigned i = 0; i != sizeof(inputs)/sizeof(inputs[0]); ++i)
            for (unsigned j = 0; j != sizeof(outputs)/sizeof(outputs[0]); ++j)
                if (!check(inputs[i], outputs[j], m << 13)) ok = 0;
    test_set_mxcsr(saved);
    for (unsigned i = 0; i != sizeof(shared_iat); ++i) {
        if (i >= 0x42c && i < 0x430) continue;
        if (shared_iat[i] != 0) ok = 0;
    }
    return ok ? 0 : 1;
}
