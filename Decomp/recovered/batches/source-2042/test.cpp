#include "impl.hpp"
#include <stdint.h>
extern "C" void __attribute__((thiscall)) original_ui_sprite_set_handle_13c(UiSprite*, const UiHandle*);
extern "C" void __attribute__((thiscall)) original_ui_handle_assign(UiHandle*, const UiHandle*);
extern "C" void __attribute__((thiscall)) original_resource_handle_remove(UiResourcePool*, int32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
static UiPoolSingleton* active_pool;
static const char* active_arena;
static unsigned gets, assignments, removals;
UiPoolSingleton* ui_resource_singleton_get() { ++gets; return active_pool; }
const char* ui_resource_arena_base() { return active_arena; }
void UiHandle::assign(const UiHandle& source) { ++assignments; original_ui_handle_assign(this, &source); if (test_get_fs_head() != 0x13572468u) assignments = 0xffffffffu; }
void UiResourcePool::remove(int32_t handle) { ++removals; original_resource_handle_remove(this, handle); if (test_get_fs_head() != 0x13572468u) removals = 0xffffffffu; }

struct Fixture {
    UiPoolSingleton singleton;
    int16_t map[6], reverse[6], free_list[8];
    UiPoolRecord records[6];
    uint32_t arena[32];
    UiSprite sprite;
    UiHandle source;
    uint32_t guard;
};
static void init(Fixture& f, int old, int input, unsigned c0, unsigned c1, int name_mode) {
    unsigned char* p = reinterpret_cast<unsigned char*>(&f);
    for (unsigned i = 0; i < sizeof(f); ++i) p[i] = 0xa5;
    UiResourcePool& q = f.singleton.pool;
    q.handle_to_dense = f.map; q.handle_to_dense_end = f.map + 6; q.handle_to_dense_capacity = f.map + 6;
    q.dense_to_handle = f.reverse; q.dense_to_handle_end = f.reverse + 6; q.dense_to_handle_capacity = f.reverse + 6;
    q.free_handles = f.free_list; q.free_handles_end = f.free_list + 1; q.free_handles_capacity = f.free_list + 8;
    q.records = f.records; q.records_end = f.records + 6; q.records_capacity = f.records + 6; q.live_count = 2;
    for (int i = 0; i != 6; ++i) { f.map[i] = i; f.reverse[i] = i; f.records[i].name_offset = 0; f.records[i].references = 0x12340000u + i; }
    for (int i = 0; i != 8; ++i) f.free_list[i] = 100 + i;
    f.records[0].references = c0; f.records[1].references = c1;
    for (int i = 0; i != 32; ++i) f.arena[i] = 0;
    // Offset zero denotes empty. Place nonempty names away from the two live
    // records' slots; tests do not remove a record whose name is nonempty.
    char* bytes = reinterpret_cast<char*>(f.arena);
    if (name_mode && input >= 0) { f.records[input].name_offset = 32; bytes[36] = 'x'; bytes[37] = 'y'; bytes[38] = 0; }
    f.sprite.handle_13c.value = old; f.source.value = input; f.guard = 0x5748392a;
}
static void globals(Fixture& f) {
    *reinterpret_cast<UiPoolSingleton**>(shared_globals + 0x1d3e4) = &f.singleton;
    *reinterpret_cast<uint32_t**>(shared_globals + 0xcb38) = f.arena;
    active_pool = &f.singleton; active_arena = reinterpret_cast<char*>(f.arena);
}
static bool same(const Fixture& a, const Fixture& b) {
    const unsigned char* x = reinterpret_cast<const unsigned char*>(&a.sprite);
    const unsigned char* y = reinterpret_cast<const unsigned char*>(&b.sprite);
    for (unsigned i=0; i<sizeof(a.sprite); ++i) if (x[i]!=y[i]) return false;
    if (a.source.value != b.source.value || a.guard != b.guard) return false;
    const UiResourcePool& p = a.singleton.pool; const UiResourcePool& q = b.singleton.pool;
    if (p.handle_to_dense != a.map || q.handle_to_dense != b.map || p.handle_to_dense_end != a.map+6 || q.handle_to_dense_end != b.map+6 || p.handle_to_dense_capacity != a.map+6 || q.handle_to_dense_capacity != b.map+6 ||
        p.dense_to_handle != a.reverse || q.dense_to_handle != b.reverse || p.dense_to_handle_end != a.reverse+6 || q.dense_to_handle_end != b.reverse+6 || p.dense_to_handle_capacity != a.reverse+6 || q.dense_to_handle_capacity != b.reverse+6 ||
        p.free_handles != a.free_list || q.free_handles != b.free_list || p.free_handles_capacity != a.free_list+8 || q.free_handles_capacity != b.free_list+8 || p.free_handles_end-a.free_list != q.free_handles_end-b.free_list ||
        p.records != a.records || q.records != b.records || p.records_end != a.records+6 || q.records_end != b.records+6 || p.records_capacity != a.records+6 || q.records_capacity != b.records+6 || p.live_count != q.live_count) return false;
    const unsigned char* sp = reinterpret_cast<const unsigned char*>(&a.singleton);
    const unsigned char* sq = reinterpret_cast<const unsigned char*>(&b.singleton);
    for (unsigned i=0; i<4; ++i) if (sp[i]!=sq[i]) return false;
    for (unsigned i=54; i<sizeof(a.singleton); ++i) if (sp[i]!=sq[i]) return false;
    for (int i=0; i<6; ++i) if (a.map[i]!=b.map[i] || a.reverse[i]!=b.reverse[i] || a.records[i].name_offset!=b.records[i].name_offset || a.records[i].references!=b.records[i].references) return false;
    for (int i=0; i<8; ++i) if (a.free_list[i]!=b.free_list[i]) return false;
    for (int i=0; i<32; ++i) if (a.arena[i]!=b.arena[i]) return false;
    return true;
}
static bool run(int old, int input, unsigned c0, unsigned c1, int name, bool alias) {
    Fixture a,b; init(a,old,input,c0,c1,name); init(b,old,input,c0,c1,name);
    globals(a); gets=assignments=removals=0;
    a.sprite.set_handle_13c(alias ? a.sprite.handle_13c : a.source);
    unsigned expect_assignment = name && (alias ? old : input) >= 0;
    if (assignments != expect_assignment) return false;
    unsigned expected_remove = !expect_assignment && old >= 0 && (old == 0 ? c0 : c1) == 1;
    if (removals != expected_remove) return false;
    globals(b);
    original_ui_sprite_set_handle_13c(&b.sprite, alias ? &b.sprite.handle_13c : &b.source);
    if (test_get_fs_head()!=0x13572468u || shared_cookie!=0x31415926u) return false;
    if (*reinterpret_cast<UiPoolSingleton**>(shared_globals+0x1d3e4)!=&b.singleton || *reinterpret_cast<uint32_t**>(shared_globals+0xcb38)!=b.arena) return false;
    return same(a,b);
}
extern "C" int test_main() {
    uint32_t fs[8] = {0x13572468u};
    if (test_install_fs(fs)!=0 || test_get_fs_head()!=fs[0]) return 1;
    shared_cookie=0x31415926u;

    const int olds[] = {-2147483647-1,-2,-1,0,1};
    const int inputs[] = {-2147483647-1,-2,-1,0,1};
    const unsigned counts[] = {0,1,2,0xffffffffu};
    // Negative source handles read the original literal at 0x9998bc, outside
    // the audited shared fixtures for this target. Exercise the same empty-name
    // branch with valid handles; never dereference that unavailable literal.
    for (unsigned i=0;i<5;++i) for (unsigned j=3;j<5;++j) for (unsigned k=0;k<4;++k) for (unsigned l=0;l<4;++l) {
        if (!run(olds[i],inputs[j],counts[k],counts[l],0,false)) return 2;
        // Removing an old record with a nonempty name needs full arena allocator state.
        if (inputs[j]>=0 && !(olds[i]>=0 && olds[i]!=inputs[j] && (olds[i]==0 ? counts[k] : counts[l])==1))
            if (!run(olds[i],inputs[j],counts[k],counts[l],1,false)) return 3;
    }
    for (unsigned i=3;i<5;++i) for (unsigned k=0;k<4;++k) {
        if (!run(olds[i],olds[i],counts[k],2,0,true)) return 4;
        if (olds[i]>=0 && !run(olds[i],olds[i],counts[k],2,1,true)) return 5;
    }
    const char msg[]="ui sprite handle 13c comparisons passed\n"; test_write(msg,sizeof(msg)-1);
    return 0;
}
