#include "impl.hpp"
#include <stddef.h>

extern "C" void test_write(const char*, unsigned);

// Original ABI adapter: GCC regparm(3) supplies the first three arguments in
// EAX, EDX and ECX; the destination is the fourth, caller-cleaned stack
// argument. The original routine returns with a plain `ret`, so the caller
// removes the stack argument and the advanced destination is left in EAX.
// The first slot is an unused dummy so that last lands in EDX and first in ECX.
extern "C" void* original_archive_member_copy_range_48a350(
    uintptr_t dummy, const void* last, const void* first, void* destination)
    __attribute__((regparm(3)));

static void* oracle(const void* first, const void* last, void* destination) {
    return original_archive_member_copy_range_48a350(0, last, first, destination);
}

static unsigned char source_bytes[256];
static unsigned char ref_bytes[256];
static unsigned char got_bytes[256];
static unsigned char saved_bytes[256];
static unsigned fails;

static void check(bool condition) {
    if (!condition) ++fails;
}
static void fill(unsigned char* p, unsigned n, unsigned seed) {
    for (unsigned i = 0; i != n; ++i)
        p[i] = static_cast<unsigned char>(i * 29u + seed * 7u + 3u);
}
static bool equal(const unsigned char* a, const unsigned char* b, unsigned n) {
    for (unsigned i = 0; i != n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Copies from a separate source buffer into two identically initialized
// destination buffers and compares return values, destination bytes, untouched
// guard bytes and source preservation.
static void separate(unsigned src_off, unsigned count, unsigned dst_off) {
    fill(source_bytes, sizeof source_bytes, 11);
    for (unsigned i = 0; i != sizeof source_bytes; ++i)
        saved_bytes[i] = source_bytes[i];
    fill(ref_bytes, sizeof ref_bytes, 91);
    fill(got_bytes, sizeof got_bytes, 91);
    const unsigned n = count * 8u;
    void* r = oracle(source_bytes + src_off, source_bytes + src_off + n,
                     ref_bytes + dst_off);
    void* g = archive_member_copy_range_48a350(
        reinterpret_cast<const WordPair8*>(source_bytes + src_off),
        reinterpret_cast<const WordPair8*>(source_bytes + src_off + n),
        reinterpret_cast<WordPair8*>(got_bytes + dst_off));
    check(r == ref_bytes + dst_off + n);
    check(g == got_bytes + dst_off + n);
    check(equal(ref_bytes, got_bytes, sizeof ref_bytes));
    // The oracle really copied the source bytes into the destination.
    check(equal(ref_bytes + dst_off, source_bytes + src_off, n));
    // Nothing outside the destination range changed and the source is intact.
    check(equal(source_bytes, saved_bytes, sizeof source_bytes));
}

// Runs an in-place/overlapping copy on two identically filled buffers.
static void overlap(unsigned src_off, unsigned count, unsigned dst_off) {
    fill(ref_bytes, sizeof ref_bytes, 41);
    fill(got_bytes, sizeof got_bytes, 41);
    const unsigned n = count * 8u;
    void* r = oracle(ref_bytes + src_off, ref_bytes + src_off + n,
                     ref_bytes + dst_off);
    void* g = archive_member_copy_range_48a350(
        reinterpret_cast<const WordPair8*>(got_bytes + src_off),
        reinterpret_cast<const WordPair8*>(got_bytes + src_off + n),
        reinterpret_cast<WordPair8*>(got_bytes + dst_off));
    check(r == ref_bytes + dst_off + n);
    check(g == got_bytes + dst_off + n);
    check(equal(ref_bytes, got_bytes, sizeof ref_bytes));
}

extern "C" int test_main() {
    // Empty ranges, including fully unreadable bounds, must not access memory.
    separate(0, 0, 0);
    separate(17, 0, 5);
    overlap(64, 0, 64);
    check(oracle(reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1000)),
                 reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1000)), 0) == 0);
    check(archive_member_copy_range_48a350(
              reinterpret_cast<const WordPair8*>(static_cast<uintptr_t>(0x1000)),
              reinterpret_cast<const WordPair8*>(static_cast<uintptr_t>(0x1000)),
              0) == 0);

    // Disjoint ranges, unaligned offsets, counts up to sixteen elements.
    for (unsigned count = 1; count <= 16; ++count) {
        separate(0, count, 0);
        separate(8, count, 7);
        separate(3, count, 19);
    }
    separate(3, 1, 0);
    separate(255 - 8, 1, 255 - 8);
    separate(100, 9, 1);
    separate(1, 9, 100);

    // In-place identity, forward/backward overlap by whole elements, and
    // partial-element overlap (destination == source + 4 bytes) which observes
    // the original interleaved 32-bit load/store order.
    for (unsigned count = 1; count <= 12; ++count) {
        overlap(64, count, 64);
        overlap(64, count, 64 + 8);
        overlap(64, count, 64 - 8);
        overlap(64, count, 64 + 24);
        overlap(64, count, 64 - 24);
        overlap(64, count, 68);
        overlap(68, count, 64);
    }

    // A null destination suppresses only the current element's access; with one
    // element nothing is written and the advanced destination 8 is returned.
    fill(source_bytes, sizeof source_bytes, 13);
    fill(ref_bytes, sizeof ref_bytes, 77);
    fill(got_bytes, sizeof got_bytes, 77);
    check(oracle(source_bytes, source_bytes + 8, 0) ==
          reinterpret_cast<void*>(static_cast<uintptr_t>(8)));
    check(archive_member_copy_range_48a350(
              reinterpret_cast<const WordPair8*>(source_bytes),
              reinterpret_cast<const WordPair8*>(source_bytes + 8), 0) ==
          reinterpret_cast<WordPair8*>(static_cast<uintptr_t>(8)));
    check(equal(ref_bytes, got_bytes, sizeof ref_bytes));

    // The null-destination skip does not read the source: an unreadable source
    // address still returns the advanced destination without faulting.
    check(oracle(reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1000)),
                 reinterpret_cast<const void*>(static_cast<uintptr_t>(0x1008)), 0) ==
          reinterpret_cast<void*>(static_cast<uintptr_t>(8)));
    check(archive_member_copy_range_48a350(
              reinterpret_cast<const WordPair8*>(static_cast<uintptr_t>(0x1000)),
              reinterpret_cast<const WordPair8*>(static_cast<uintptr_t>(0x1008)), 0) ==
          reinterpret_cast<WordPair8*>(static_cast<uintptr_t>(8)));

    if (fails) {
        test_write("archive member copy range failed\n", 33);
        return 1;
    }
    test_write("archive member copy range passed\n", 33);
    return 0;
}
