#include "impl.hpp"
#include <stddef.h>
extern "C" int32_t __attribute__((thiscall)) original_resource_name_find_41a9a0(const char*);
extern "C" void __attribute__((thiscall)) original_pool_string_allocate(ResourceNameDescriptor*, const char*);
extern "C" void __attribute__((thiscall)) original_pool_slot_release(ResourceNameDescriptor*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
}
extern "C" void* memset(void* p,int c,size_t n) { unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;++i)d[i]=(unsigned char)c; return p; }
extern "C" void* memcpy(void* p,const void* q,size_t n) { unsigned char* d=(unsigned char*)p; const unsigned char* s=(const unsigned char*)q; for(size_t i=0;i<n;++i)d[i]=s[i]; return p; }
struct Fixture {
    ResourceNameManager manager;
    unsigned char tail[0x22];
    ResourceNameEntry entries[8];
    int16_t values[8];
    unsigned char arena[0x20000];
    uint32_t guard;
};
static Fixture a,b;
static unsigned char saved_globals[sizeof(shared_globals)], saved_iat[sizeof(shared_iat)];
static Fixture* active;
static unsigned make_calls, release_calls, get_calls, arena_calls, invalid;
static const uint32_t fs_head=0x13572468u;
static uint32_t& global(unsigned off) { return *reinterpret_cast<uint32_t*>(shared_globals+off); }
static bool same(const void* p,const void* q,size_t n) { const unsigned char* x=(const unsigned char*)p; const unsigned char* y=(const unsigned char*)q; for(size_t i=0;i<n;++i)if(x[i]!=y[i])return false; return true; }
void resource_name_temporary_make(ResourceNameDescriptor* d,const char* s) {
    ++make_calls; original_pool_string_allocate(d,s);
    if(test_get_fs_head()!=fs_head) invalid=1;
}
void resource_name_temporary_release(ResourceNameDescriptor* d) {
    ++release_calls; if(d->unused!=0) invalid=1;
    original_pool_slot_release(d); if(d->offset || test_get_fs_head()!=fs_head) invalid=1;
}
ResourceNameManager* resource_name_get_manager() { ++get_calls; return &active->manager; }
const unsigned char* resource_name_get_arena() { ++arena_calls; return active->arena; }
void resource_name_bounds_failure() { invalid=1; for (;;) {} }
static void set_active(Fixture& f) { active=&f; global(0xcb38)=reinterpret_cast<uintptr_t>(f.arena); global(0x1d3dc)=reinterpret_cast<uintptr_t>(&f.manager); }
static void init(Fixture& f, int count, int capacity) {
    memset(&f,0xa5,sizeof(f)); memset(f.arena,0,sizeof(f.arena));
    *reinterpret_cast<uint32_t*>(f.arena)=0x80000001u;
    *reinterpret_cast<uint32_t*>(f.arena+8)=0x4000bfffu;
    f.manager.entries=f.entries; f.manager.entries_end=f.entries+capacity;
    f.manager.values=f.values; f.manager.count=(int16_t)count;
    f.guard=0xdeadbeefu;
    set_active(f);
    const char* names[]={"", "alpha", "beta", "alpha", "alphabet", "aBc", "longer name with punctuation /\\", "z"};
    for(int i=0;i<8;++i) {
        ResourceNameDescriptor d={0,0}; original_pool_string_allocate(&d,names[i]);
        if(test_get_fs_head()!=fs_head) invalid=1;
        f.entries[i].offset=d.offset; f.entries[i].value=0x11223300u+i;
        f.values[i]=(int16_t)(i==1 ? -32768 : i==2 ? 32767 : i==3 ? -19 : i*37);
    }
}
static bool equal_fixture(const Fixture& x,const Fixture& y) {
    if(x.manager.entries!=x.entries || y.manager.entries!=y.entries ||
       x.manager.entries_end-x.entries!=y.manager.entries_end-y.entries ||
       x.manager.values!=x.values || y.manager.values!=y.values ||
       x.manager.count!=y.manager.count) return false;
    return same(x.manager.unknown00,y.manager.unknown00,sizeof(x.manager.unknown00)) &&
        same(x.manager.unknown14,y.manager.unknown14,sizeof(x.manager.unknown14)) &&
        same(x.manager.unknown30,y.manager.unknown30,sizeof(x.manager.unknown30)) &&
        same(x.tail,y.tail,sizeof(x.tail)) && same(x.entries,y.entries,sizeof(x.entries)) &&
        same(x.values,y.values,sizeof(x.values)) && same(x.arena,y.arena,sizeof(x.arena)) && x.guard==y.guard;
}
static bool run(const char* name,int count,int capacity,int expected) {
    invalid=0; init(a,count,capacity); init(b,count,capacity);
    set_active(a); make_calls=release_calls=get_calls=arena_calls=0;
    int32_t x=reinterpret_cast<ResourceName*>(const_cast<char*>(name))->find();
    if(invalid || make_calls!=1 || release_calls!=1 || get_calls!=1 || arena_calls!=(unsigned)(count!=0) || test_get_fs_head()!=fs_head) return false;
    set_active(b); memcpy(saved_globals,shared_globals,sizeof(shared_globals)); memcpy(saved_iat,shared_iat,sizeof(shared_iat));
    int32_t y=original_resource_name_find_41a9a0(name);
    if(test_get_fs_head()!=fs_head || shared_cookie!=0x31415926u || !same(saved_globals,shared_globals,sizeof(shared_globals)) || !same(saved_iat,shared_iat,sizeof(shared_iat))) return false;
    return x==y && y==expected && equal_fixture(a,b);
}
extern "C" int test_main() {
    uint32_t fs[8]={fs_head};
    if(test_install_fs(fs)!=0 || test_get_fs_head()!=fs_head) return 1;
    shared_cookie=0x31415926u;
    if(!run("alpha",0,8,-1) || !run("",1,1,0) || !run("alpha",8,8,-32768) ||
       !run("beta",8,8,32767) || !run("alphabet",8,8,148) || !run("aBc",8,8,185) ||
       !run("longer name with punctuation /\\",8,8,222) || !run("z",8,8,259) ||
       !run("ALPHA",8,8,-1) || !run("alph",8,8,-1) || !run("alpha!",8,8,-1) ||
       !run("beta",2,8,-1) || !run("beta",3,3,32767)) return 2;
    const char msg[]="resource name find original comparisons passed\n"; test_write(msg,sizeof(msg)-1); return 0;
}
