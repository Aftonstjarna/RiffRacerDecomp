#include "impl.hpp"

// regparm(3): EAX=dummy, EDX=end, ECX=begin; destination is caller-cleaned.
extern "C" uintptr_t original_graphics_slot16_copy_range(uintptr_t, const void*, const void*, void*) __attribute__((regparm(3)));
static uintptr_t oracle(const void* first, const void* last, void* destination) {
    return original_graphics_slot16_copy_range(0, last, first, destination);
}

static unsigned char original_data[256];
static unsigned char recovered_data[256];
static unsigned char source_data[128];

static void fill(unsigned char* p, unsigned n, unsigned seed) {
    for (unsigned i = 0; i != n; ++i) p[i] = static_cast<unsigned char>(i * 37u + seed);
}
static bool equal(const unsigned char* a, const unsigned char* b, unsigned n) {
    for (unsigned i = 0; i != n; ++i) if (a[i] != b[i]) return false;
    return true;
}
static bool separate(unsigned first, unsigned count, unsigned dest) {
    fill(source_data, sizeof(source_data), 19);
    fill(original_data, sizeof(original_data), 73);
    fill(recovered_data, sizeof(recovered_data), 73);
    uintptr_t x = oracle(source_data + first, source_data + first + count * 16, original_data + dest);
    uintptr_t y = graphics_slot16_copy_range(source_data + first, source_data + first + count * 16, recovered_data + dest);
    if (x != reinterpret_cast<uintptr_t>(original_data + dest + count * 16) ||
        y != reinterpret_cast<uintptr_t>(recovered_data + dest + count * 16)) return false;
    if (!equal(original_data, recovered_data, sizeof(original_data))) return false;
    for (unsigned i = 0; i != sizeof(source_data); ++i)
        if (source_data[i] != static_cast<unsigned char>(i * 37u + 19u)) return false;
    return true;
}
static bool overlap(unsigned first, unsigned count, unsigned dest) {
    fill(original_data, sizeof(original_data), 41);
    fill(recovered_data, sizeof(recovered_data), 41);
    uintptr_t x = oracle(original_data + first, original_data + first + count * 16, original_data + dest);
    uintptr_t y = graphics_slot16_copy_range(recovered_data + first, recovered_data + first + count * 16, recovered_data + dest);
    return x == reinterpret_cast<uintptr_t>(original_data + dest + count * 16) &&
           y == reinterpret_cast<uintptr_t>(recovered_data + dest + count * 16) &&
           equal(original_data, recovered_data, sizeof(original_data));
}
extern "C" int test_main() {
    if (!separate(1, 0, 3) || !separate(1, 1, 3) || !separate(7, 5, 11)) return 1;
    if (!overlap(32, 4, 32) || !overlap(32, 4, 33) ||
        !overlap(32, 4, 48) || !overlap(48, 4, 32) || !overlap(48, 4, 45)) return 2;
    for (unsigned n = 0; n <= 7; ++n) {
        if (!separate(3, n, 5)) return 5;
        for (unsigned delta = 1; delta <= 25; ++delta) {
            if (!overlap(48, n, 48 + delta) || !overlap(48, n, 48 - delta)) return 6;
        }
    }
    // A null output skips even an inaccessible source on its first iteration.
    const void* invalid = reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1000));
    const void* invalid_end = reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1010));
    if (oracle(invalid, invalid_end, 0) != 16 ||
        graphics_slot16_copy_range(invalid, invalid_end, 0) != 16) return 7;
    // Empty range with null addresses performs no accesses and returns null.
    if (oracle(0, 0, 0) != graphics_slot16_copy_range(0, 0, 0)) return 3;
    // One null destination is skipped; stop before the next destination (16).
    if (oracle(source_data, source_data + 16, 0) != 16 ||
        graphics_slot16_copy_range(source_data, source_data + 16, 0) != 16) return 4;
    return 0;
}
