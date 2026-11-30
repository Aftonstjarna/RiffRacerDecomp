#include "impl.hpp"
#include <stdint.h>

extern "C" void* __attribute__((stdcall)) original_record24_allocate(uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"), used, aligned(4))) = {};
}

static uint32_t new_calls, bad_calls, last_size, phase;
static unsigned char storage[64];
static unsigned char saved[64];
static bool fail_new;

extern "C" void* record24_operator_new(uint32_t bytes) {
    ++new_calls;
    if (phase != 0) phase = 99; else phase = 1;
    last_size = bytes;
    return fail_new ? 0 : storage + 8;
}
extern "C" void record24_bad_alloc() {
    ++bad_calls;
    if (phase == 0 || phase == 1) phase += 2; else phase = 99;
}
static void put_pointer(unsigned offset, uintptr_t ptr) {
    for (unsigned i = 0; i != 4; ++i)
        shared_iat[offset + i] = static_cast<unsigned char>(ptr >> (8 * i));
}
static void reset_log() { new_calls = 0; bad_calls = 0; last_size = 0x76543210u; phase = 0; }
static int check(uint32_t count, bool fail, uint32_t fs_head) {
    fail_new = fail;
    for (unsigned i = 0; i < sizeof(storage); ++i)
        storage[i] = saved[i] = static_cast<unsigned char>(i * 37u + count);
    reset_log();
    void* original = original_record24_allocate(count);
    if (test_get_fs_head() != fs_head) return 1;
    uint32_t a_new = new_calls, a_bad = bad_calls, a_size = last_size, a_phase = phase;
    for (unsigned i = 0; i < sizeof(storage); ++i) if (storage[i] != saved[i]) return 2;
    reset_log();
    void* recovered = record24_allocate(count);
    if (original != recovered || a_new != new_calls || a_bad != bad_calls ||
        a_size != last_size || a_phase != phase) return 3;
    for (unsigned i = 0; i < sizeof(storage); ++i) if (storage[i] != saved[i]) return 4;
    const bool allocate = count != 0 && count <= 0x0aaaaaaau;
    const bool bad = count != 0 && (!allocate || fail);
    if (new_calls != static_cast<uint32_t>(allocate) || bad_calls != static_cast<uint32_t>(bad)) return 5;
    if (last_size != (allocate ? count * 24u : 0x76543210u)) return 6;
    if (recovered != (allocate && !fail ? storage + 8 : 0)) return 7;
    if (phase != (allocate ? (bad ? 3u : 1u) : (bad ? 2u : 0u))) return 8;
    return 0;
}
extern "C" int test_main() {
    uint32_t fs_storage[16] = {};
    fs_storage[0] = 0xffffffffu;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != 0xffffffffu) return 10;
    put_pointer(0x4b4, reinterpret_cast<uintptr_t>(&record24_operator_new));
    put_pointer(0x164, reinterpret_cast<uintptr_t>(&record24_bad_alloc));
    const uint32_t cases[] = {0, 1, 2, 3, 17, 0x10000u, 0x05555555u,
        0x0aaaaaa9u, 0x0aaaaaaau, 0x0aaaaaabu, 0x10000000u,
        0x7fffffffu, 0x80000000u, 0xffffffffu};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        for (unsigned fail = 0; fail != 2; ++fail) {
            int result = check(cases[i], fail != 0, 0xffffffffu);
            if (result) return 20 + result;
        }
    }
    uint32_t random = 0x27182818u;
    for (unsigned i = 0; i < 4096; ++i) {
        random = random * 1664525u + 1013904223u;
        int result = check(random, (i & 1) != 0, 0xffffffffu);
        if (result) return 40 + result;
    }
    return 0;
}
