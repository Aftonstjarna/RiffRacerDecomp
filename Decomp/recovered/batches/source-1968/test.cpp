#include "impl.hpp"
extern "C" ApplicationService* __attribute__((thiscall)) original_application_service_construct(ApplicationService*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4))) = {};
}
static unsigned calls, fill_size, fill_value;
static void* fill_target;
static unsigned char snapshot[0x148];
static ApplicationService* observed;
extern "C" void* memset(void* destination, int value, size_t n) {
    unsigned char* p = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < n; ++i) p[i] = static_cast<unsigned char>(value);
    return destination;
}
extern "C" void* oracle_fill(void* destination, int value, size_t n) {
    ++calls; fill_target = destination; fill_value = static_cast<unsigned>(value); fill_size = static_cast<unsigned>(n);
    const unsigned char* p = reinterpret_cast<const unsigned char*>(observed);
    for (unsigned i = 0; i < sizeof(snapshot); ++i) snapshot[i] = p[i];
    return memset(destination, value, n);
}
static void put32(unsigned char* p, uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<unsigned char>(n >> (8*i));
}
static uint32_t get32(const unsigned char* p) {
    uint32_t n = 0; for (unsigned i = 0; i < 4; ++i) n |= static_cast<uint32_t>(p[i]) << (8*i); return n;
}
struct Guarded { uint8_t before[16]; ApplicationService object; uint8_t after[16]; };
static Guarded a, b;
static unsigned char initial[sizeof(Guarded)];
static unsigned fs_storage[8];
static unsigned char pattern(unsigned i, unsigned seed) {
    if (seed == 0) return 0;
    if (seed == 1) return 0xff;
    if (seed == 2) return 0x55;
    if (seed == 3) return 0xaa;
    return static_cast<unsigned char>((i * 73u + seed * 37u) ^ (i >> 2));
}
extern "C" int test_main() {
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 1;
    put32(shared_iat + 0x484, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&oracle_fill)));
    for (unsigned seed = 0; seed < 260; ++seed) {
        unsigned char* x = reinterpret_cast<unsigned char*>(&a);
        unsigned char* y = reinterpret_cast<unsigned char*>(&b);
        for (unsigned i = 0; i < sizeof(a); ++i) initial[i] = x[i] = y[i] = pattern(i, seed);
        for (unsigned pass = 0; pass < 2; ++pass) {
            put32(shared_globals + 0x1d410, 0xa5a5a5a5u);
            observed = &a.object; calls = 0; fill_target = 0; fill_value = ~0u; fill_size = 0;
            ApplicationService* result = original_application_service_construct(&a.object);
            if (test_get_fs_head() != fs_storage[0]) return 2;
            if (result != &a.object || get32(shared_globals + 0x1d410) != reinterpret_cast<uintptr_t>(&a.object)) return 3;
            if (calls != 1 || fill_target != a.object.buffer || fill_value != 0 || fill_size != 0x100) return 4;
            for (unsigned i = 0; i < sizeof(snapshot); ++i) {
                unsigned char expected;
                if (i < 0x40 || i == 0x140 || i >= 0x144) {
                    if (i < 4) expected = static_cast<unsigned char>(0x009fbdc4u >> (8*i));
                    else if (i == 0x14) expected = 1;
                    else if (i >= 0x3c && i < 0x40) expected = i == 0x3c ? 0xfe : 0xff;
                    else expected = 0;
                } else if (pass == 0) expected = initial[offsetof(Guarded, object) + i];
                else expected = i < 0x140 ? 0 : initial[offsetof(Guarded, object) + i];
                if (snapshot[i] != expected) return 5;
            }
            application_service_singleton = 0;
            if (b.object.construct() != &b.object || application_service_singleton != &b.object) return 6;
            for (unsigned i = 0; i < sizeof(a); ++i) if (x[i] != y[i]) return 7;
            for (unsigned i = 0; i < sizeof(a); ++i) {
                unsigned off = i - offsetof(Guarded, object);
                unsigned char expected = initial[i];
                if (i >= offsetof(Guarded, object) && off < 0x148) {
                    if (off < 4) expected = static_cast<unsigned char>(0x009fbdc4u >> (8*off));
                    else if (off == 0x14) expected = 1;
                    else if (off >= 0x3c && off < 0x40) expected = off == 0x3c ? 0xfe : 0xff;
                    else if (off < 0x141 || off >= 0x144) expected = 0;
                }
                if (x[i] != expected) return 8;
            }
        }
    }
    return 0;
}
