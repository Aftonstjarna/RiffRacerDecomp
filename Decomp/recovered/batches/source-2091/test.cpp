#include "impl.hpp"
#include <stdint.h>

extern "C" void __attribute__((thiscall)) original_resource_index_assign(ResourceIndexObject*, const int32_t*, uint32_t);
extern "C" ResourceSingleton* original_worker_animation_resource_singleton_get();
extern "C" void __attribute__((thiscall)) original_resource_handle_remove(ResourcePool*, int32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));

static ResourceSingleton* active_pool;
static unsigned get_calls, remove_calls;
static int32_t removed_handle;
static bool fs_corrupt;
ResourceSingleton* animation_resource_singleton_get() { ++get_calls; return active_pool; }
void ResourcePool::remove(int32_t handle) {
    ++remove_calls;
    removed_handle = handle;
    original_resource_handle_remove(this, handle);
    if (test_get_fs_head() != 0x13572468u) fs_corrupt = true;
}

struct Fixture {
    ResourceSingleton singleton;
    int16_t map[6];
    int16_t reverse[6];
    int16_t free_list[8];
    ResourceRecord records[6];
    uint32_t arena[4];
    ResourceIndexObject target;
    int32_t source;
    uint32_t guard;
};
static void* global_at(unsigned offset) { return shared_globals + offset; }
static void init(Fixture& f, int old_value, int new_value, uint32_t count0, uint32_t count1) {
    for (unsigned i = 0; i < sizeof(f); ++i) reinterpret_cast<unsigned char*>(&f)[i] = 0xa5;
    f.singleton.pool.handle_to_dense = f.map;
    f.singleton.pool.handle_to_dense_end = f.map + 6;
    f.singleton.pool.handle_to_dense_capacity = f.map + 6;
    f.singleton.pool.dense_to_handle = f.reverse;
    f.singleton.pool.dense_to_handle_end = f.reverse + 6;
    f.singleton.pool.dense_to_handle_capacity = f.reverse + 6;
    f.singleton.pool.free_handles = f.free_list;
    f.singleton.pool.free_handles_end = f.free_list + 1;
    f.singleton.pool.free_handles_capacity = f.free_list + 8;
    f.singleton.pool.records = f.records;
    f.singleton.pool.records_end = f.records + 6;
    f.singleton.pool.records_capacity = f.records + 6;
    f.singleton.pool.live_count = 2;
    for (int i = 0; i != 6; ++i) { f.map[i] = static_cast<int16_t>(i); f.reverse[i] = static_cast<int16_t>(i); f.records[i].name_offset = 0; f.records[i].references = 0x12340000u + i; }
    for (int i = 0; i != 8; ++i) f.free_list[i] = static_cast<int16_t>(100 + i);
    f.records[0].references = count0;
    f.records[1].references = count1;
    for (int i = 0; i != 4; ++i) f.arena[i] = 0;
    f.target.index = old_value;
    f.source = new_value;
    f.guard = 0x5748392a;
}
static void globals(Fixture& f) {
    *reinterpret_cast<ResourceSingleton**>(global_at(0x1d3dc)) = &f.singleton;
    *reinterpret_cast<uint32_t**>(global_at(0xcb38)) = f.arena;
}
static bool same(const Fixture& a, const Fixture& b) {
    for (unsigned i = 0; i < sizeof(a.target); ++i)
        if (reinterpret_cast<const unsigned char*>(&a.target)[i] != reinterpret_cast<const unsigned char*>(&b.target)[i]) return false;
    // Compare all non-pointer storage and pointer offsets in the modified pool.
    if (a.target.index != b.target.index || a.target.dirty != b.target.dirty || a.source != b.source || a.guard != b.guard) return false;
    if (a.singleton.pool.live_count != b.singleton.pool.live_count) return false;
    if (a.singleton.pool.handle_to_dense != a.map || b.singleton.pool.handle_to_dense != b.map ||
        a.singleton.pool.handle_to_dense_end != a.map + 6 || b.singleton.pool.handle_to_dense_end != b.map + 6 ||
        a.singleton.pool.handle_to_dense_capacity != a.map + 6 || b.singleton.pool.handle_to_dense_capacity != b.map + 6 ||
        a.singleton.pool.dense_to_handle != a.reverse || b.singleton.pool.dense_to_handle != b.reverse ||
        a.singleton.pool.dense_to_handle_end != a.reverse + 6 || b.singleton.pool.dense_to_handle_end != b.reverse + 6 ||
        a.singleton.pool.dense_to_handle_capacity != a.reverse + 6 || b.singleton.pool.dense_to_handle_capacity != b.reverse + 6 ||
        a.singleton.pool.free_handles != a.free_list || b.singleton.pool.free_handles != b.free_list ||
        a.singleton.pool.free_handles_capacity != a.free_list + 8 || b.singleton.pool.free_handles_capacity != b.free_list + 8 ||
        a.singleton.pool.records != a.records || b.singleton.pool.records != b.records ||
        a.singleton.pool.records_end != a.records + 6 || b.singleton.pool.records_end != b.records + 6 ||
        a.singleton.pool.records_capacity != a.records + 6 || b.singleton.pool.records_capacity != b.records + 6) return false;
    const unsigned char* pa = reinterpret_cast<const unsigned char*>(&a.singleton.pool);
    const unsigned char* pb = reinterpret_cast<const unsigned char*>(&b.singleton.pool);
    for (unsigned i = 50; i < sizeof(ResourcePool); ++i) if (pa[i] != pb[i]) return false;
    if (a.singleton.pool.free_handles_end - a.free_list != b.singleton.pool.free_handles_end - b.free_list) return false;
    for (unsigned i = 0; i != 4; ++i) if (a.singleton.prefix[i] != b.singleton.prefix[i]) return false;
    for (unsigned i = 0; i != 6; ++i) {
        if (a.map[i] != b.map[i] || a.reverse[i] != b.reverse[i]) return false;
        if (a.records[i].name_offset != b.records[i].name_offset || a.records[i].references != b.records[i].references) return false;
    }
    for (unsigned i = 0; i != 8; ++i) if (a.free_list[i] != b.free_list[i]) return false;
    for (unsigned i = 0; i != 4; ++i) if (a.arena[i] != b.arena[i]) return false;
    return true;
}
static bool run_case(int old_value, int new_value, uint32_t count0, uint32_t count1, bool self) {
    Fixture a, b;
    init(a, old_value, new_value, count0, count1);
    init(b, old_value, new_value, count0, count1);
    globals(a);
    active_pool = &a.singleton;
    get_calls = remove_calls = 0;
    removed_handle = -999;
    fs_corrupt = false;
    a.target.assign_index(self ? &a.target.index : &a.source, 0x789abcdeu);
    unsigned expected_gets = old_value == (self ? old_value : new_value) ? 0u : (old_value >= 0 ? (count0 == 1 && old_value == 0 ? 2u : count1 == 1 && old_value == 1 ? 2u : 1u) : 0u) + (new_value >= 0 ? 1u : 0u);
    unsigned expected_removes = old_value != (self ? old_value : new_value) && old_value >= 0 && (old_value == 0 ? count0 : count1) == 1 ? 1u : 0u;
    if (fs_corrupt || get_calls != expected_gets || remove_calls != expected_removes || (remove_calls && removed_handle != old_value)) return false;
    if (a.target.dirty != 1 || a.target.index != (self ? old_value : new_value)) return false;
    globals(b);
    original_resource_index_assign(&b.target, self ? &b.target.index : &b.source, 0x789abcdeu);
    if (test_get_fs_head() != 0x13572468u) return false;
    if (*reinterpret_cast<ResourceSingleton**>(global_at(0x1d3dc)) != &b.singleton ||
        *reinterpret_cast<uint32_t**>(global_at(0xcb38)) != b.arena || shared_cookie != 0x31415926u) return false;
    return same(a,b);
}
extern "C" int test_main() {
    uint32_t fs[8] = {0x13572468u};
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 1;
    shared_cookie = 0x31415926u;
    const int cases[][2] = {{-1,-2},{-2147483647-1,-1},{-1,0},{-1,1},{0,-1},{1,-1},{0,1},{1,0},{0,0},{1,1}};
    const uint32_t counts[] = {0,1,2,0xffffffffu};
    for (unsigned c = 0; c != sizeof(cases)/sizeof(cases[0]); ++c)
        for (unsigned i = 0; i != 4; ++i)
            for (unsigned j = 0; j != 4; ++j)
                if (!run_case(cases[c][0], cases[c][1], counts[i], counts[j], false)) return 2;
    if (!run_case(0, 1, 1, 2, true) || !run_case(-1, 0, 1, 2, true)) return 3;
    test_write("resource-index-assign: direct comparisons passed\n", 49);
    return 0;
}
