#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>

extern "C" void __attribute__((thiscall)) original_narrow_move_storage(NarrowStorage*, NarrowStorage*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned calls, copied_count;
static void* copied_dest;
static const void* copied_source;
extern "C" void* test_memmove(void* dst, const void* src, size_t count) {
    ++calls; copied_count = count; copied_dest = dst; copied_source = src;
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    if (d < s) { for (size_t i = 0; i < count; ++i) d[i] = s[i]; }
    else if (d > s) { for (size_t i = count; i != 0; --i) d[i-1] = s[i-1]; }
    return dst;
}
// Implementation's normal library dependency is provided by the harness.
extern "C" void* memmove(void* dst, const void* src, size_t count) {
    return test_memmove(dst, src, count);
}
static void fill(unsigned char* p, unsigned n, unsigned seed) {
    for (unsigned i = 0; i < n; ++i) p[i] = static_cast<unsigned char>(seed + i * 17u);
}
static bool equal(const void* a, const void* b, unsigned n) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < n; ++i) if (x[i] != y[i]) return false;
    return true;
}
static void copy_bytes(void* d, const void* s, unsigned n) {
    unsigned char* x = static_cast<unsigned char*>(d);
    const unsigned char* y = static_cast<const unsigned char*>(s);
    for (unsigned i = 0; i < n; ++i) x[i] = y[i];
}
struct Guarded { unsigned before; NarrowStorage value; unsigned after; };
static unsigned fs_storage[4];
static bool run_case(uint32_t capacity, uint32_t length, bool self) {
    Guarded orig_src, orig_dst, cpp_src, cpp_dst;
    fill(reinterpret_cast<unsigned char*>(&orig_src), sizeof orig_src, 11);
    fill(reinterpret_cast<unsigned char*>(&orig_dst), sizeof orig_dst, 83);
    orig_src.value.capacity = capacity;
    orig_src.value.length = length;
    copy_bytes(&cpp_src, &orig_src, sizeof orig_src);
    copy_bytes(&cpp_dst, &orig_dst, sizeof orig_dst);
    NarrowStorage* od = self ? &orig_src.value : &orig_dst.value;
    NarrowStorage* cd = self ? &cpp_src.value : &cpp_dst.value;
    calls = 0; copied_count = 0; copied_dest = 0; copied_source = 0;
    original_narrow_move_storage(od, &orig_src.value);
    if (test_get_fs_head() != fs_storage[0]) return false;
    unsigned oracle_calls = calls, oracle_count = copied_count;
    bool oracle_args = calls == 0 || (copied_dest == od && copied_source == &orig_src.value);
    calls = 0; copied_count = 0; copied_dest = 0; copied_source = 0;
    cd->move_storage_from(&cpp_src.value);
    bool cpp_args = calls == 0 || (copied_dest == cd && copied_source == &cpp_src.value);
    unsigned expected_calls = capacity < 16 && length != 0xffffffffu ? 1 : 0;
    if (!oracle_args || !cpp_args || oracle_calls != expected_calls || calls != expected_calls) return false;
    if (expected_calls && (oracle_count != length + 1u || copied_count != length + 1u)) return false;
    return equal(&orig_src, &cpp_src, sizeof orig_src) && equal(&orig_dst, &cpp_dst, sizeof orig_dst);
}
extern "C" int test_main() {
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 1;
    *reinterpret_cast<void**>(shared_iat + 0x4a4) = reinterpret_cast<void*>(&test_memmove);
    if (sizeof(NarrowStorage) != 24 || offsetof(NarrowStorage, length) != 16 || offsetof(NarrowStorage, capacity) != 20) return 2;
    const uint32_t capacities[] = {0, 1, 14, 15, 16, 17, 0xffffffffu};
    const uint32_t lengths[] = {0, 1, 7, 14, 15, 0xffffffffu};
    for (unsigned c = 0; c < sizeof capacities / sizeof capacities[0]; ++c)
        for (unsigned l = 0; l < sizeof lengths / sizeof lengths[0]; ++l)
            for (unsigned self = 0; self != 2; ++self)
                if (!run_case(capacities[c], lengths[l], self != 0)) return 3;
    return 0;
}
