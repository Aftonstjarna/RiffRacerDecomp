#include "impl.hpp"
#include <stddef.h>
extern "C" int32_t __attribute__((thiscall)) original_resource_name_find_worker(const char*);
extern "C" void __attribute__((thiscall)) original_pool_string_allocate(PooledName*,const char*);
extern "C" void __attribute__((thiscall)) original_pool_slot_release(PooledName*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
}
extern "C" void* memset(void* p,int c,size_t n) { unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;++i)d[i]=(unsigned char)c; return p; }
extern "C" void* memcpy(void* p,const void* q,size_t n) { unsigned char* d=(unsigned char*)p; const unsigned char* s=(const unsigned char*)q; for(size_t i=0;i<n;++i)d[i]=s[i]; return p; }
static bool same(const void* p,const void* q,size_t n) { const unsigned char* a=(const unsigned char*)p; const unsigned char* b=(const unsigned char*)q; for(size_t i=0;i<n;++i)if(a[i]!=b[i])return false; return true; }
static const uint32_t head=0x13572468;
static uint32_t fs[8];
struct Fixture { WorkerResourceManager manager; ResourceNamePair records[8]; int16_t reverse[8]; unsigned char arena[0x20000]; uint32_t guard; };
static Fixture a,b;
static unsigned char globals_before[sizeof(shared_globals)], iat_before[sizeof(shared_iat)];
static Fixture* active;
static int invalid, makes, releases, gets, allocation_calls, zero_calls;
extern "C" void* test_alloc(size_t n) { ++allocation_calls; if(n!=0x20000) invalid=1; return active->arena; }
extern "C" void* test_zero(void* p,int c,size_t n) { ++zero_calls; if(p!=active->arena || c!=0 || n!=0x20000)invalid=1; return memset(p,c,n); }
unsigned char* find_name_arena;
WorkerResourceManager* find_name_singleton;
static uint32_t& global(unsigned offset) { return *reinterpret_cast<uint32_t*>(shared_globals+offset); }
static void bind(Fixture& f) { active=&f; find_name_arena=f.arena; find_name_singleton=&f.manager; global(0xcb38)=(uint32_t)(uintptr_t)f.arena; global(0x1d3e0)=(uint32_t)(uintptr_t)&f.manager; }
void find_name_make(PooledName* p,const char* s) { ++makes; original_pool_string_allocate(p,s); find_name_arena=(unsigned char*)(uintptr_t)global(0xcb38); if(test_get_fs_head()!=head) invalid=1; }
void find_name_release(PooledName* p) { ++releases; if(p->value!=0)invalid=1; original_pool_slot_release(p); if(p->offset || test_get_fs_head()!=head)invalid=1; }
WorkerResourceManager* find_name_get_manager() { ++gets; return find_name_singleton; }
WorkerResourceManager* find_name_ensure_singleton() { invalid=1; return find_name_singleton; }
void find_name_bounds_failure() { invalid=1; }
static void init(Fixture& f,unsigned count) {
    memset(&f,0xa5,sizeof(f));
    f.manager.records=f.records; f.manager.records_end=f.records+count; f.manager.reverse=f.reverse; f.manager.count=(int16_t)count;
    memset(f.arena,0,sizeof(f.arena));
    *reinterpret_cast<uint32_t*>(f.arena)=0x80000001u;
    *reinterpret_cast<uint32_t*>(f.arena+8)=0x4000bfffu;
    bind(f);
    const char* names[]={"alpha","", "abcdefg", "alpha", "Alpha", "long name / x", "\x80\xff", "z"};
    for(unsigned i=0;i<count;++i) {
        PooledName p={0,0}; original_pool_string_allocate(&p,names[i]);
        if(test_get_fs_head()!=head)invalid=1;
        f.records[i].offset=p.offset; f.records[i].value=0x12340000u+i;
        f.reverse[i]=(int16_t)(i==0?-32768:(i==3?32767:(int)i*13-9));
    }
    f.guard=0xfeedbeefu;
}
static bool run(const char* name,unsigned count,int expected,bool lazy=false) {
    invalid=0; init(a,count); init(b,count); if(invalid)return false;
    bind(a); if(lazy) { memset(a.arena,0x69,sizeof(a.arena)); find_name_arena=0; global(0xcb38)=0; }
    makes=releases=gets=allocation_calls=zero_calls=0;
    int32_t x=reinterpret_cast<ResourceName*>(const_cast<char*>(name))->find_worker();
    if(invalid || makes!=1 || releases!=1 || gets!=1 || allocation_calls!=(int)lazy || zero_calls!=(int)lazy || test_get_fs_head()!=head)return false;
    bind(b); if(lazy) { memset(b.arena,0x69,sizeof(b.arena)); global(0xcb38)=0; }
    allocation_calls=zero_calls=0; memcpy(globals_before,shared_globals,sizeof(shared_globals)); memcpy(iat_before,shared_iat,sizeof(shared_iat));
    int32_t y=original_resource_name_find_worker(name);
    if(lazy) *reinterpret_cast<uint32_t*>(globals_before+0xcb38)=(uint32_t)(uintptr_t)b.arena;
    if(invalid || allocation_calls!=(int)lazy || zero_calls!=(int)lazy || test_get_fs_head()!=head || !same(globals_before,shared_globals,sizeof(shared_globals)) || !same(iat_before,shared_iat,sizeof(shared_iat)) || shared_cookie!=0x31415926u)return false;
    if(x!=y || y!=expected || a.guard!=b.guard || a.guard!=0xfeedbeefu || !same(a.arena,b.arena,sizeof(a.arena)) || !same(a.records,b.records,sizeof(a.records)) || !same(a.reverse,b.reverse,sizeof(a.reverse)))return false;
    // Manager pointer fields differ only because the fixtures have separate storage.
    if(a.manager.records!=a.records || b.manager.records!=b.records || a.manager.records_end!=a.records+count || b.manager.records_end!=b.records+count || a.manager.reverse!=a.reverse || b.manager.reverse!=b.reverse || !same(a.manager.prefix,b.manager.prefix,4) || !same(a.manager.unknown08,b.manager.unknown08,8) || !same(a.manager.unknown14,b.manager.unknown14,20) || !same(a.manager.unknown30,b.manager.unknown30,4) || a.manager.count!=b.manager.count)return false;
    return true;
}
extern "C" int test_main() {
    fs[0]=head; if(test_install_fs(fs)!=0 || test_get_fs_head()!=head)return 1;
    shared_cookie=0x31415926u;
    *reinterpret_cast<uintptr_t*>(shared_iat+0x4b4)=(uintptr_t)&test_alloc;
    *reinterpret_cast<uintptr_t*>(shared_iat+0x484)=(uintptr_t)&test_zero;
    if(!run("alpha",0,-1) || !run("missing",8,-1) || !run("alpha",8,-32768) || !run("",8,4) || !run("abcdefg",8,17) || !run("Alpha",8,43) || !run("long name / x",8,56) || !run("\x80\xff",8,69) || !run("z",8,82) || !run("alph",8,-1) || !run("alphaa",8,-1) || !run("alpha",1,-32768) || !run("lazy",0,-1,true) || !run("",0,-1,true) )return 2;
    return 0;
}
