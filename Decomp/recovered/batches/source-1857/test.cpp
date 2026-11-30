#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>

extern "C" void __attribute__((thiscall)) original_input_deactivate(InputState *);
extern "C" int test_install_fs(void *);
extern "C" unsigned test_get_fs_head();

// The accepted references use XInput1_3 ordinal 5 and CRT memset.
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
}
static unsigned char *observed;
static unsigned char snapshot[0x150], fill_snapshot[0x150];
static int calls, argument, fills, fill_value;
static unsigned fill_count;
static void *fill_destination;

extern "C" void INPUT_STDCALL input_xinput_enable(int32_t enabled) {
    ++calls;
    argument = enabled;
    for (unsigned i = 0; i < sizeof(snapshot); ++i) snapshot[i] = observed[i];
}
extern "C" void *memset(void *p, int value, size_t count) {
    unsigned char *d = static_cast<unsigned char *>(p);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return p;
}
extern "C" void *oracle_fill(void *p, int value, size_t count) {
    ++fills;
    fill_destination = p;
    fill_value = value;
    fill_count = count;
    for (unsigned i = 0; i < sizeof(fill_snapshot); ++i) fill_snapshot[i] = observed[i];
    return memset(p, value, count);
}
static void put_pointer(unsigned offset, uintptr_t value) {
    for (unsigned i = 0; i < 4; ++i) shared_iat[offset + i] = static_cast<unsigned char>(value >> (i * 8));
}
static void reset_log(unsigned char *p) {
    observed = p;
    calls = 0; argument = -1; fills = 0; fill_destination = 0;
    fill_value = -1; fill_count = 0;
}
static int run_case(unsigned seed, bool twice, unsigned fs_head) {
    // Four bytes on both sides detect writes outside the known extent.
    struct Buffer { uint32_t before; InputState state; uint8_t tail[15]; uint32_t after; } original, recovered;
    unsigned char *a = reinterpret_cast<unsigned char *>(&original);
    unsigned char *b = reinterpret_cast<unsigned char *>(&recovered);
    for (unsigned i = 0; i < sizeof(original); ++i) a[i] = b[i] = static_cast<unsigned char>((i * 37u + seed) & 255u);
    unsigned char initial[sizeof(original)];
    for (unsigned i = 0; i < sizeof(original); ++i) initial[i] = a[i];
    unsigned char first_snapshot[sizeof(snapshot)];
    for (unsigned pass = 0; pass < (twice ? 2u : 1u); ++pass) {
        reset_log(reinterpret_cast<unsigned char *>(&original.state));
        original_input_deactivate(&original.state);
        if (test_get_fs_head() != fs_head || calls != 1 || argument != 0 || fills != 1 ||
            fill_destination != original.state.input_bytes || fill_value != 0 || fill_count != 0x100) return 1;
        for (unsigned i = 0; i < sizeof(snapshot); ++i) {
            first_snapshot[i] = snapshot[i];
            unsigned char expected = ((i >= 0x18 && i < 0x3c) || i == 0x140) ? 0 : snapshot[i];
            if (fill_snapshot[i] != expected) return 6;
        }
        reset_log(reinterpret_cast<unsigned char *>(&recovered.state));
        recovered.state.deactivate();
        if (calls != 1 || argument != 0) return 2;
        for (unsigned i = 0; i < sizeof(snapshot); ++i) if (snapshot[i] != first_snapshot[i]) return 3;
        for (unsigned i = 0; i < sizeof(original); ++i) if (a[i] != b[i]) return 4;
    }
    const unsigned base = offsetof(Buffer, state);
    for (unsigned i = 0; i < sizeof(original); ++i) {
        bool cleared = (i >= base + 0x18 && i < base + 0x3c) ||
                       (i >= base + 0x40 && i <= base + 0x140);
        if (a[i] != (cleared ? 0 : initial[i])) return 5;
    }
    return 0;
}
extern "C" int test_main() {
    static_assert(offsetof(InputState, fields_18_38) == 0x18, "fields offset");
    static_assert(offsetof(InputState, input_bytes) == 0x40, "input offset");
    static_assert(offsetof(InputState, active) == 0x140, "active offset");
    uint32_t fs_storage[16] = {};
    fs_storage[0] = 0xffffffffu;
    if (test_install_fs(fs_storage) != 0) return 10;
    unsigned fs_head = test_get_fs_head();
    if (fs_head != 0xffffffffu) return 11;
    put_pointer(0x61c, reinterpret_cast<uintptr_t>(&input_xinput_enable));
    put_pointer(0x484, reinterpret_cast<uintptr_t>(&oracle_fill));
    for (unsigned i = 0; i < 8; ++i) {
        int result = run_case(i * 31u, (i & 1u) != 0, fs_head);
        if (result) return 20 + result;
    }
    return 0;
}
