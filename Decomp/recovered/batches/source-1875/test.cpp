#include "impl.hpp"
#include <stdint.h>

extern "C" const char* __attribute__((thiscall)) original_resource_name_handle_text(const ResourceNameHandle*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The original getter at 0x417420 reads the singleton and security cookie.
// 0xbfcb38 and 0xc0d3e0 are inside the audited shared global region.
extern "C" {
__attribute__((section(".shared_globals"), used, aligned(4))) unsigned char shared_globals[0x1f000] = {};
__attribute__((section(".shared_cookie"), used, aligned(4))) uint32_t shared_cookie = 0;
}
static unsigned char fs_storage[32];
static unsigned char manager_storage[0x58];
static int16_t mapping[20];
static ResourceNameEntry entries[16];
static unsigned char arena[512];
static unsigned getter_calls;
static ResourceNameManager manager;
const unsigned char* resource_name_arena;
const char* resource_name_empty_text = reinterpret_cast<const char*>(0x9998bcU);
ResourceNameManager* resource_name_manager_get() { ++getter_calls; return &manager; }

static void put32(unsigned char* p, uint32_t v) {
    p[0] = static_cast<unsigned char>(v); p[1] = static_cast<unsigned char>(v >> 8);
    p[2] = static_cast<unsigned char>(v >> 16); p[3] = static_cast<unsigned char>(v >> 24);
}
static bool same(const unsigned char* a, const unsigned char* b, unsigned n) {
    for (unsigned i=0; i<n; ++i) if (a[i] != b[i]) return false;
    return true;
}
static unsigned char globals_before[0x1f000], manager_before[0x58], map_before[sizeof(mapping)];
static unsigned char entries_before[sizeof(entries)], arena_before[sizeof(arena)];
static void copy(unsigned char* d, const unsigned char* s, unsigned n) {
    for (unsigned i=0; i<n; ++i) d[i]=s[i];
}
static bool pristine() {
    return same(shared_globals,globals_before,sizeof(shared_globals)) &&
        same(manager_storage,manager_before,sizeof(manager_storage)) &&
        same(reinterpret_cast<unsigned char*>(mapping),map_before,sizeof(mapping)) &&
        same(reinterpret_cast<unsigned char*>(entries),entries_before,sizeof(entries)) &&
        same(arena,arena_before,sizeof(arena)) && shared_cookie == 0x12345678U;
}
static bool check(int32_t handle, const char* expected, unsigned expected_calls) {
    struct Guarded { uint32_t before; ResourceNameHandle handle; uint32_t after; } object = {0x1234abcdU, {handle}, 0xfedcba98U};
    getter_calls = 0;
    const char* actual = object.handle.text();
    if (actual != expected || getter_calls != expected_calls || !pristine()) return false;
    const char* original = original_resource_name_handle_text(&object.handle);
    if (test_get_fs_head() != 0x87654321U || original != actual || !pristine()) return false;
    return object.before == 0x1234abcdU && object.after == 0xfedcba98U && object.handle.value == handle;
}
extern "C" int test_main() {
    put32(fs_storage,0x87654321U);
    if (test_install_fs(fs_storage) != 0) return 1;
    shared_cookie = 0x12345678U;
    for (unsigned i=0; i<sizeof(shared_globals); ++i) shared_globals[i] = static_cast<unsigned char>(i * 37U + 13U);
    for (unsigned i=0; i<sizeof(manager_storage); ++i) manager_storage[i] = static_cast<unsigned char>(i * 11U + 5U);
    for (unsigned i=0; i<20; ++i) mapping[i] = static_cast<int16_t>(i % 9 - 4);
    for (unsigned i=0; i<16; ++i) { entries[i].arena_offset = (i*29U) % 400U; entries[i].reference_count = 0xdead0000U + i; }
    for (unsigned i=0; i<sizeof(arena); ++i) arena[i] = static_cast<unsigned char>(i*17U+3U);
    manager.handle_to_entry = mapping;
    manager.entries = entries + 4; // Exercise signed negative as well as positive remaps.
    resource_name_arena = arena;
    put32(manager_storage+4, reinterpret_cast<uintptr_t>(mapping));
    put32(manager_storage+0x28, reinterpret_cast<uintptr_t>(entries+4));
    put32(shared_globals+0x1d3e0, reinterpret_cast<uintptr_t>(manager_storage));
    put32(shared_globals+0xcb38, reinterpret_cast<uintptr_t>(arena));
    copy(globals_before, shared_globals, sizeof(shared_globals));
    copy(manager_before, manager_storage, sizeof(manager_storage));
    copy(map_before, reinterpret_cast<unsigned char*>(mapping), sizeof(mapping));
    copy(entries_before, reinterpret_cast<unsigned char*>(entries), sizeof(entries));
    copy(arena_before, arena, sizeof(arena));
    const int32_t negatives[] = {-1, -2, (-2147483647-1)};
    for (unsigned i=0; i<sizeof(negatives)/sizeof(negatives[0]); ++i)
        if (!check(negatives[i], reinterpret_cast<const char*>(0x9998bcU), 0)) return 2;
    for (unsigned i=0; i<20; ++i) {
        const char* expected = reinterpret_cast<const char*>(arena + 4 + entries[4+mapping[i]].arena_offset);
        if (!check(static_cast<int32_t>(i), expected, 1)) return 3;
    }
    // A zero arena offset returns arena+4, even if the bytes there are not text.
    mapping[0] = -4; entries[0].arena_offset = 0;
    copy(map_before, reinterpret_cast<unsigned char*>(mapping), sizeof(mapping));
    copy(entries_before, reinterpret_cast<unsigned char*>(entries), sizeof(entries));
    if (!check(0, reinterpret_cast<const char*>(arena+4), 1)) return 4;
    const char message[] = "resource-name-handle-text: comparisons passed\n";
    test_write(message, sizeof(message)-1);
    return 0;
}
