#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>

// GCC i386 fastcall places the two pointer arguments in ECX and EDX, which
// matches the original routine's register-only convention (plain RET).
extern "C" void SWAP16_FASTCALL original_swap_16_bytes_two_buffers(uint16_t*,
                                                                   uint16_t*);

// Trusted freestanding test runtime.
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head(void);
extern "C" void test_write(const char*, unsigned);

// No C/C++ runtime is linked; provide the small support routines GCC may emit.
extern "C" void* memset(void* p, int v, size_t n) {
    unsigned char* d = (unsigned char*)p;
    while (n--) *d++ = (unsigned char)v;
    return p;
}

extern "C" void* memcpy(void* p, const void* q, size_t n) {
    unsigned char* d = (unsigned char*)p;
    const unsigned char* s = (const unsigned char*)q;
    while (n--) *d++ = *s++;
    return p;
}

namespace {

const unsigned kBufferBytes = 96;
const unsigned kLastOffset = 24;   // highest word offset exercised
const unsigned kSwapBytes = 16;

// FS:[0] must hold this value before and after every original call.
uint32_t fs_storage[8];
unsigned fs_head;

uint8_t pattern_a[kBufferBytes];
uint8_t pattern_b[kBufferBytes];

void fill_pattern(uint8_t* dst, unsigned seed) {
    for (unsigned i = 0; i < kBufferBytes; ++i) {
        // Asymmetric, position-dependent bytes so any width or direction
        // error in the exchange changes the result.
        dst[i] = (uint8_t)((i * 37u + seed * 101u + ((i >> 2) * 19u) + 0x53u) & 0xffu);
    }
}

bool bytes_equal(const uint8_t* a, const uint8_t* b, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Independent byte-addressed model of the original: eight ascending 16-bit
// exchanges.  Loads both words before storing, matching the original order.
void model_swap(uint8_t* first, uint8_t* second) {
    if (first == second) return;
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t* left = first + i * 2;
        uint8_t* right = second + i * 2;
        uint16_t left_word = (uint16_t)(left[0] | ((uint16_t)left[1] << 8));
        uint16_t right_word = (uint16_t)(right[0] | ((uint16_t)right[1] << 8));
        left[0] = (uint8_t)(right_word & 0xffu);
        left[1] = (uint8_t)(right_word >> 8);
        right[0] = (uint8_t)(left_word & 0xffu);
        right[1] = (uint8_t)(left_word >> 8);
    }
}

unsigned low_offset(unsigned a, unsigned b) { return a < b ? a : b; }
unsigned high_offset(unsigned a, unsigned b) { return a > b ? a : b; }

// Verifies that all 96 bytes match the model and that bytes outside the
// writable range [lo, hi) are unchanged.  Returns 0 on success.
int check_untouched(const uint8_t* got, const uint8_t* initial,
                    const uint8_t* model, unsigned lo, unsigned hi) {
    if (!bytes_equal(got, model, kBufferBytes)) return 1;
    for (unsigned i = 0; i < kBufferBytes; ++i) {
        if (i >= lo && i < hi) continue;
        if (got[i] != initial[i]) return 2;
    }
    return 0;
}

// Runs one (offsetA, offsetB) case.  When "shared" is true both operands
// point into one array, which produces adjacent, overlapping and identical
// ranges; otherwise they are separate arrays.
int run_case(bool shared, unsigned offset_a, unsigned offset_b, unsigned seed) {
    uint8_t impl_a[kBufferBytes], impl_b[kBufferBytes];
    uint8_t orig_a[kBufferBytes], orig_b[kBufferBytes];
    uint8_t model_a[kBufferBytes], model_b[kBufferBytes];

    fill_pattern(pattern_a, seed * 2u + 1u);
    fill_pattern(pattern_b, seed * 2u + 7u);

    memcpy(impl_a, pattern_a, kBufferBytes);
    memcpy(orig_a, pattern_a, kBufferBytes);
    memcpy(model_a, pattern_a, kBufferBytes);
    if (!shared) {
        memcpy(impl_b, pattern_b, kBufferBytes);
        memcpy(orig_b, pattern_b, kBufferBytes);
        memcpy(model_b, pattern_b, kBufferBytes);
    }

    if (shared) {
        swap_16_bytes_two_buffers((uint16_t*)(impl_a + offset_a),
                                  (uint16_t*)(impl_a + offset_b));
        original_swap_16_bytes_two_buffers((uint16_t*)(orig_a + offset_a),
                                           (uint16_t*)(orig_a + offset_b));
        if (test_get_fs_head() != fs_head) return 10;
        model_swap(model_a + offset_a, model_a + offset_b);
        const unsigned lo = low_offset(offset_a, offset_b);
        const unsigned hi = high_offset(offset_a, offset_b) + kSwapBytes;
        int r = check_untouched(impl_a, pattern_a, model_a, lo, hi);
        if (r) return 20 + r;
        if (!bytes_equal(impl_a, orig_a, kBufferBytes)) return 30;
    } else {
        swap_16_bytes_two_buffers((uint16_t*)(impl_a + offset_a),
                                  (uint16_t*)(impl_b + offset_b));
        original_swap_16_bytes_two_buffers((uint16_t*)(orig_a + offset_a),
                                           (uint16_t*)(orig_b + offset_b));
        if (test_get_fs_head() != fs_head) return 40;
        model_swap(model_a + offset_a, model_b + offset_b);
        int r = check_untouched(impl_a, pattern_a, model_a,
                                offset_a, offset_a + kSwapBytes);
        if (r) return 50 + r;
        r = check_untouched(impl_b, pattern_b, model_b,
                            offset_b, offset_b + kSwapBytes);
        if (r) return 60 + r;
        if (!bytes_equal(impl_a, orig_a, kBufferBytes)) return 70;
        if (!bytes_equal(impl_b, orig_b, kBufferBytes)) return 80;
        // The two operands must really have been exchanged.
        for (unsigned i = 0; i < kSwapBytes; i += 2) {
            uint16_t expect = (uint16_t)(pattern_b[offset_b + i] |
                                         ((uint16_t)pattern_b[offset_b + i + 1] << 8));
            uint16_t got = (uint16_t)(impl_a[offset_a + i] |
                                      ((uint16_t)impl_a[offset_a + i + 1] << 8));
            if (got != expect) return 90;
            expect = (uint16_t)(pattern_a[offset_a + i] |
                                ((uint16_t)pattern_a[offset_a + i + 1] << 8));
            got = (uint16_t)(impl_b[offset_b + i] |
                             ((uint16_t)impl_b[offset_b + i + 1] << 8));
            if (got != expect) return 91;
        }
    }
    return 0;
}

}  // namespace

extern "C" int test_main() {
    for (unsigned i = 0; i < 8; ++i) fs_storage[i] = 0x13579bdfu + i * 0x01010101u;
    fs_head = fs_storage[0];
    if (test_install_fs(fs_storage) != 0) return 1;
    if (test_get_fs_head() != fs_head) return 2;

    // Equal operands (including null) must be a complete no-op.
    swap_16_bytes_two_buffers((uint16_t*)0, (uint16_t*)0);
    original_swap_16_bytes_two_buffers((uint16_t*)0, (uint16_t*)0);
    if (test_get_fs_head() != fs_head) return 3;

    for (unsigned seed = 0; seed < 2; ++seed) {
        for (unsigned a = 0; a <= kLastOffset; ++a) {
            for (unsigned b = 0; b <= kLastOffset; ++b) {
                int r = run_case(true, a, b, seed);
                if (r) return 100 + r;
                r = run_case(false, a, b, seed);
                if (r) return 200 + r;
            }
        }
    }

    const char pass[] = "PASS: 2501 oracle comparisons, 16-byte swaps and guards\n";
    test_write(pass, sizeof(pass) - 1);
    return 0;
}
