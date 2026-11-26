#include "impl.hpp"
#include <stddef.h>

// Accepted original reference routines linked at their original addresses.
extern "C" NarrowString* original_narrow_string_assign_cstr(NarrowString*, NarrowString*, const char*);
extern "C" NarrowString* __attribute__((thiscall)) original_narrow_append_range(NarrowString*, const char*, uint32_t);
extern "C" NarrowString* __attribute__((thiscall)) original_narrow_move_construct(NarrowString*, NarrowString*);

// Trusted freestanding test runtime.
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// No 32-bit C/C++ runtime is linked. The original range helper reaches the
// memcpy import at 0x8f8d66, whose six-byte thunk jumps through 0x92d494.
extern "C" void* memcpy(void* dst, const void* src, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return dst;
}
extern "C" void* memset(void* dst, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return dst;
}

typedef void* (*CopyCallback)(void*, const void*, size_t);
CopyCallback test_memcpy_import
    __attribute__((section(".test_iat"), used, aligned(4))) = memcpy;

// Test-only adapters preserve the original thiscall ABI. The recovered wrapper
// and the original reference routine therefore call the same accepted helpers.
NarrowString* RIFF_THISCALL NarrowString::append_range(const char* text, uint32_t count) {
    return original_narrow_append_range(this, text, count);
}
NarrowString* RIFF_THISCALL NarrowString::move_construct(NarrowString* source) {
    return original_narrow_move_construct(this, source);
}

struct Fixture {
    uint32_t guard_before[4];
    NarrowString out;
    NarrowString src;
    char heap[256];
    uint32_t guard_after[4];
};

static unsigned g_fs_head;

static void fill_bytes(void* dst, unsigned count, unsigned seed) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    for (unsigned i = 0; i < count; ++i)
        d[i] = static_cast<unsigned char>(seed + i * 37u + (i >> 3) * 11u);
}

static void copy_bytes(void* dst, const void* src, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool bytes_equal(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i)
        if (x[i] != y[i]) return false;
    return true;
}

static unsigned char prefix_byte(unsigned index, unsigned seed) {
    return static_cast<unsigned char>(1u + ((seed + index * 13u) % 255u));
}

// Heap-backed source with a distinctive prefix. Bytes beyond the string are
// left as fixture filler so accidental writes are observable.
static void init_fixture(Fixture& f, unsigned length, unsigned capacity, unsigned seed) {
    fill_bytes(&f, sizeof(f), seed ^ 0xa5u);
    f.src.storage.heap = f.heap;
    f.src.length = length;
    f.src.capacity = capacity;
    for (unsigned i = 0; i < length; ++i)
        f.heap[i] = static_cast<char>(prefix_byte(i, seed));
    f.heap[length] = 0;
}

// Independent checks of the documented wrapper contract. The source must be
// consumed, the output must own the former heap block, and the appended bytes
// must end at the first NUL of the input text.
static int check_expected(Fixture& f, const Fixture& before,
                          unsigned length, unsigned count, unsigned capacity,
                          const char* text, unsigned seed) {
    if (f.out.storage.heap != f.heap) return 1;
    if (f.out.length != length + count) return 2;
    if (f.out.capacity != capacity) return 3;

    for (unsigned i = 0; i < length; ++i)
        if (static_cast<unsigned char>(f.heap[i]) != prefix_byte(i, seed)) return 4;
    for (unsigned i = 0; i < count; ++i)
        if (static_cast<unsigned char>(f.heap[length + i]) !=
            static_cast<unsigned char>(text[i])) return 5;
    if (f.heap[length + count] != 0) return 6;

    // Untouched bytes: output and source inline tails, heap bytes after the
    // terminator, and both external guard regions.
    if (!bytes_equal(f.out.storage.local + 4, before.out.storage.local + 4, 12)) return 7;
    if (!bytes_equal(f.src.storage.local + 4, before.src.storage.local + 4, 12)) return 8;
    if (!bytes_equal(f.heap + length + count + 1,
                     before.heap + length + count + 1,
                     255u - (length + count))) return 9;
    if (!bytes_equal(f.guard_before, before.guard_before, sizeof(f.guard_before))) return 10;
    if (!bytes_equal(f.guard_after, before.guard_after, sizeof(f.guard_after))) return 11;

    if (f.src.length != 0 || f.src.capacity != 15) return 12;
    for (unsigned i = 0; i < 4; ++i)
        if (f.src.storage.local[i] != 0) return 13;
    return 0;
}

static int run_case(unsigned length, unsigned count, unsigned capacity, unsigned seed) {
    char text[258];
    for (unsigned i = 0; i < sizeof(text); ++i)
        text[i] = static_cast<char>(1u + ((seed * 7u + i * 29u) % 255u));
    text[count] = 0;  // First NUL; the bytes after it stay nonzero.

    char text_before[258];
    copy_bytes(text_before, text, sizeof(text));

    Fixture f;
    Fixture before;
    Fixture saved;

    init_fixture(f, length, capacity, seed);
    copy_bytes(&before, &f, sizeof(f));

    NarrowString* result = narrow_string_assign_cstr(&f.out, &f.src, text);
    if (result != &f.out) return 1;
    if (test_get_fs_head() != g_fs_head) return 2;
    if (!bytes_equal(text, text_before, sizeof(text))) return 3;
    int expected = check_expected(f, before, length, count, capacity, text, seed);
    if (expected != 0) return 10 + expected;
    copy_bytes(&saved, &f, sizeof(f));

    init_fixture(f, length, capacity, seed);
    NarrowString* original_result =
        original_narrow_string_assign_cstr(&f.out, &f.src, text);
    if (original_result != &f.out) return 4;
    if (test_get_fs_head() != g_fs_head) return 5;
    if (!bytes_equal(text, text_before, sizeof(text))) return 6;
    if (!bytes_equal(&saved, &f, sizeof(f))) return 7;
    expected = check_expected(f, before, length, count, capacity, text, seed);
    if (expected != 0) return 30 + expected;
    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(NarrowString) == 24, "original i386 narrow string layout");
    static_assert(sizeof(Fixture) == 16 + 24 + 24 + 256 + 16, "fixture layout");

    unsigned fs[16];
    memset(fs, 0, sizeof(fs));
    fs[0] = 0x12345678u;
    if (test_install_fs(fs) != 0) return 1;
    g_fs_head = fs[0];
    if (test_get_fs_head() != g_fs_head) return 2;

    static const unsigned lengths[] = { 0, 1, 2, 7, 15, 16, 31, 32 };
    static const unsigned counts[] = {
        0, 1, 2, 3, 15, 16, 17, 31, 32, 63, 127, 200, 255
    };
    static const unsigned capacities[] = { 16, 17, 31, 255 };

    unsigned cases = 0;
    for (unsigned li = 0; li < sizeof(lengths) / sizeof(lengths[0]); ++li) {
        for (unsigned ci = 0; ci < sizeof(counts) / sizeof(counts[0]); ++ci) {
            for (unsigned pi = 0; pi < sizeof(capacities) / sizeof(capacities[0]); ++pi) {
                const unsigned length = lengths[li];
                const unsigned count = counts[ci];
                const unsigned capacity = capacities[pi];
                if (length > capacity || length + count > capacity) continue;
                const unsigned seed = 1u + cases * 17u;
                int error = run_case(length, count, capacity, seed);
                if (error != 0) return 1000 + static_cast<int>(cases) * 16 + error;
                ++cases;
            }
        }
    }

    const char message[] =
        "narrow_string_assign_cstr: differential heap-string cases passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
