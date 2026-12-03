#include "impl.hpp"
#include <stdint.h>

// Original VA 0x52c9b0 uses ECX, EDX and one caller-cleaned stack argument.
// GCC's i386 fastcall declaration provides that register placement; the plain
// RET in the original leaves the stack argument for this frame's epilogue to
// discard, so the adapter must not be inlined.
extern "C" Record40* __attribute__((fastcall)) original_record40_range_copy_52c9b0(
    const Record40*, const Record40*, Record40*);

__attribute__((noinline, optimize("O0"))) static Record40* oracle(const Record40* first,
                                                  const Record40* last,
                                                  Record40* destination) {
    return original_record40_range_copy_52c9b0(first, last, destination);
}

extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

static uint32_t fs_storage[16];
static unsigned char recovered_buffer[1024];
static unsigned char original_buffer[1024];

static void fill(unsigned char* buffer) {
    for (unsigned i = 0; i != 1024; ++i)
        buffer[i] = (unsigned char)((i * 73u + 19u) ^ (i >> 3));
}

// src/dst are byte offsets. count records start at each source offset.
static int trial(unsigned src, unsigned dst, unsigned count, unsigned head) {
    fill(recovered_buffer);
    fill(original_buffer);

    Record40* a = record40_range_copy_52c9b0(
        reinterpret_cast<const Record40*>(recovered_buffer + src),
        reinterpret_cast<const Record40*>(recovered_buffer + src + 40u * count),
        reinterpret_cast<Record40*>(recovered_buffer + dst));
    if (test_get_fs_head() != head) return 1;

    Record40* b = oracle(
        reinterpret_cast<const Record40*>(original_buffer + src),
        reinterpret_cast<const Record40*>(original_buffer + src + 40u * count),
        reinterpret_cast<Record40*>(original_buffer + dst));
    if (test_get_fs_head() != head) return 2;

    // Empty ranges return the unchanged destination; non-empty ones return
    // the destination advanced by one 40-byte record per copied record.
    if (reinterpret_cast<uintptr_t>(a) !=
        reinterpret_cast<uintptr_t>(recovered_buffer + dst + 40u * count)) return 3;
    if (reinterpret_cast<uintptr_t>(b) !=
        reinterpret_cast<uintptr_t>(original_buffer + dst + 40u * count)) return 4;

    for (unsigned i = 0; i != 1024; ++i)
        if (recovered_buffer[i] != original_buffer[i]) return 5;
    return 0;
}

extern "C" int test_main() {
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0) return 1;
    const unsigned head = test_get_fs_head();
    if (head != fs_storage[0]) return 2;

    // Empty ranges, disjoint copies, and the record-boundary overlap cases.
    static const unsigned cases[][3] = {
        {64, 512, 0},
        {64, 0, 1},
        {64, 512, 1},
        {64, 512, 3},
        {64, 512, 5},
        {64, 64, 4},     // identity
        {65, 512, 4},    // unaligned source
        {64, 513, 4},    // unaligned destination
        {64, 104, 4},    // destination one record ahead
        {64, 144, 4},    // destination two records ahead
        {64, 65, 4},     // one byte ahead: group order is observable
        {64, 68, 4},     // four bytes ahead
        {64, 72, 4},     // eight bytes ahead
        {64, 80, 4},     // sixteen bytes ahead
        {64, 84, 4},     // twenty bytes ahead
        {64, 88, 4},     // twenty-four bytes ahead
        {64, 96, 4},     // thirty-two bytes ahead
        {64, 100, 4},    // thirty-six bytes ahead
        {64, 103, 4},    // thirty-nine bytes ahead
        {64, 63, 4},     // one byte behind
        {64, 60, 4},     // four bytes behind
        {64, 56, 4},     // eight bytes behind
        {64, 48, 4},     // sixteen bytes behind
        {64, 24, 4},     // one record behind
        {65, 64, 3},     // source one byte after destination
        {127, 103, 3},   // partly overlapping views
    };
    const unsigned case_count = sizeof(cases) / sizeof(cases[0]);
    for (unsigned i = 0; i != case_count; ++i) {
        int result = trial(cases[i][0], cases[i][1], cases[i][2], head);
        if (result != 0) return 10 + (int)i * 8 + result;
    }

    // Deterministic pseudo-random unaligned offsets and lengths, including
    // differences near multiples of the 40-byte record stride.
    unsigned seed = 0x52c9b0u;
    for (unsigned i = 0; i != 96; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const unsigned src = seed % 400u;
        seed = seed * 1664525u + 1013904223u;
        const unsigned dst = seed % 400u;
        seed = seed * 1664525u + 1013904223u;
        const unsigned count = seed % 6u;
        int result = trial(src, dst, count, head);
        if (result != 0) return 300 + (int)i * 8 + result;
    }

    // Null destination skips the single record and returns address 40 without
    // writing. More than one record would write at absolute address 40 in the
    // original and is therefore not executed.
    fill(recovered_buffer);
    fill(original_buffer);
    Record40* a = record40_range_copy_52c9b0(
        reinterpret_cast<const Record40*>(recovered_buffer + 64),
        reinterpret_cast<const Record40*>(recovered_buffer + 104), 0);
    if (test_get_fs_head() != head) return 3;
    Record40* b = oracle(
        reinterpret_cast<const Record40*>(original_buffer + 64),
        reinterpret_cast<const Record40*>(original_buffer + 104), 0);
    if (test_get_fs_head() != head) return 4;
    if (reinterpret_cast<uintptr_t>(a) != 40 || reinterpret_cast<uintptr_t>(b) != 40)
        return 5;
    for (unsigned i = 0; i != 1024; ++i)
        if (recovered_buffer[i] != original_buffer[i]) return 6;

    // An empty range never dereferences either source pointer, so even null
    // pointers return the unchanged nonzero destination.
    a = record40_range_copy_52c9b0(0, 0, reinterpret_cast<Record40*>(7));
    if (test_get_fs_head() != head) return 7;
    b = oracle(0, 0, reinterpret_cast<Record40*>(7));
    if (test_get_fs_head() != head) return 8;
    if (reinterpret_cast<uintptr_t>(a) != 7 || reinterpret_cast<uintptr_t>(b) != 7)
        return 9;

    return 0;
}
