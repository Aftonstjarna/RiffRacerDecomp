#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>
extern "C" int32_t __attribute__((thiscall)) original_resource_name_pool_insert(const char*);
extern "C" void __attribute__((thiscall)) original_pool_string_allocate(PoolDescriptor*, const char*);
extern "C" void __attribute__((thiscall)) original_pool_slot_release(PoolDescriptor*);
extern "C" int32_t __attribute__((thiscall)) original_resource_manager_insert(ResourceManager*, PoolDescriptor*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
}
extern "C" void* memset(void* p,int c,size_t n) { unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;++i) d[i]=(unsigned char)c; return p; }
extern "C" void* memcpy(void* p,const void* q,size_t n) { unsigned char* d=(unsigned char*)p; const unsigned char* s=(const unsigned char*)q; for(size_t i=0;i<n;++i)d[i]=s[i]; return p; }

struct Record { uint32_t offset, refs; };
struct Manager {
    int16_t *map, *map_end, *map_cap;
    int16_t *reverse, *reverse_end, *reverse_cap;
    int16_t *free, *free_end, *free_cap;
    Record *records, *records_end, *records_cap;
    uint16_t live, maximum, fresh, padding;
    unsigned char tail[0x18];
};
struct Fixture {
    unsigned char prefix[4]; Manager manager; unsigned char suffix[4];
    int16_t map[16], reverse[16], free[8];
    Record records[16];
    unsigned char arena[0x20000];
    uint32_t guard;
};
static Fixture a,b;
static unsigned char globals_before[sizeof(shared_globals)];
static unsigned char iat_before[sizeof(shared_iat)];
static uint32_t fs[8];
unsigned char* resource_name_arena;
static Fixture* active;
static int invalid;
static unsigned oracle_allocs, oracle_zeros, sequence;
extern "C" void* oracle_allocate(size_t n) { ++oracle_allocs; if(n!=0x20000) invalid=1; return active->arena; }
extern "C" void* oracle_zero(void* p, int c, size_t n) { ++oracle_zeros; if(p!=active->arena || c!=0 || n!=0x20000) invalid=1; return memset(p,c,n); }
static int alloc_calls, zero_calls, make_calls, get_calls, insert_calls, release_calls;
static const uint32_t fs_head=0x13572468u;
static uint32_t& global(unsigned offset) { return *reinterpret_cast<uint32_t*>(shared_globals+offset); }
static bool same(const void* p,const void* q,size_t n) { const unsigned char* x=(const unsigned char*)p; const unsigned char* y=(const unsigned char*)q; for(size_t i=0;i<n;++i)if(x[i]!=y[i])return false; return true; }
static void set_active(Fixture& f) { active=&f; resource_name_arena=f.arena; global(0xcb38)=reinterpret_cast<uintptr_t>(f.arena); global(0x1d3e0)=reinterpret_cast<uintptr_t>(&f.prefix); }
void* resource_name_allocate(size_t n) { ++alloc_calls; if(sequence++!=0) invalid=1; if(n!=0x20000) invalid=1; return active->arena; }
void resource_name_zero(void* p,size_t n) { ++zero_calls; if(sequence++!=1) invalid=1; if(p!=active->arena || n!=0x20000) invalid=1; memset(p,0,n); }
void resource_name_make(PoolDescriptor* d,const char* s) { ++make_calls; if(sequence++!=(unsigned)(alloc_calls?2:0)) invalid=1; if(d->offset || d->references || test_get_fs_head()!=fs_head) invalid=1; global(0xcb38)=reinterpret_cast<uintptr_t>(resource_name_arena); original_pool_string_allocate(d,s); if(test_get_fs_head()!=fs_head) invalid=1; }
ResourceManager* resource_name_manager() { ++get_calls; if(sequence++!=(unsigned)(alloc_calls?3:1)) invalid=1; return reinterpret_cast<ResourceManager*>(&active->manager); }
int32_t resource_name_manager_insert(ResourceManager* p,PoolDescriptor* d) { ++insert_calls; if(sequence++!=(unsigned)(alloc_calls?4:2)) invalid=1; if(d->references || p!=reinterpret_cast<ResourceManager*>(&active->manager)) invalid=1; int32_t result=original_resource_manager_insert(p,d); if(test_get_fs_head()!=fs_head) invalid=1; return result; }
void resource_name_release(PoolDescriptor* d) { ++release_calls; if(sequence++!=(unsigned)(alloc_calls?5:3)) invalid=1; original_pool_slot_release(d); if(d->offset || test_get_fs_head()!=fs_head) invalid=1; }
static void init(Fixture& f,unsigned live,unsigned fresh,int free_count,bool old) {
    memset(&f,0xa5,sizeof(f));
    Manager& m=f.manager;
    m.map=f.map; m.map_end=m.map_cap=f.map+16;
    m.reverse=f.reverse; m.reverse_end=m.reverse_cap=f.reverse+16;
    m.free=f.free; m.free_end=f.free+free_count; m.free_cap=f.free+8;
    m.records=f.records; m.records_end=m.records_cap=f.records+16;
    m.live=(uint16_t)live; m.maximum=(uint16_t)(live?live-1:0); m.fresh=(uint16_t)fresh;
    for(int i=0;i<16;++i){f.map[i]=(int16_t)(100+i);f.reverse[i]=(int16_t)(200+i);f.records[i].offset=0;f.records[i].refs=0x87650000u+i;}
    for(int i=0;i<8;++i)f.free[i]=(int16_t)(7-i);
    memset(f.arena,0,sizeof(f.arena));
    *reinterpret_cast<uint32_t*>(f.arena)=0x80000001u;
    *reinterpret_cast<uint32_t*>(f.arena+8)=0x4000bfffu;
    if(old) {
        PoolDescriptor d={0,0}; set_active(f);
        original_pool_string_allocate(&d,"old name");
        if(test_get_fs_head()!=fs_head || !d.offset)invalid=1;
        f.records[live].offset=d.offset;
    }
    f.guard=0x1234abcdu;
}
static bool equal(const Fixture& x,const Fixture& y) {
    const Manager& p=x.manager; const Manager& q=y.manager;
    if(p.map!=x.map || q.map!=y.map || p.map_end!=x.map+16 || q.map_end!=y.map+16 || p.map_cap!=x.map+16 || q.map_cap!=y.map+16 ||
       p.reverse!=x.reverse || q.reverse!=y.reverse || p.reverse_end!=x.reverse+16 || q.reverse_end!=y.reverse+16 || p.reverse_cap!=x.reverse+16 || q.reverse_cap!=y.reverse+16 ||
       p.free!=x.free || q.free!=y.free || p.free_end-x.free!=q.free_end-y.free || p.free_cap!=x.free+8 || q.free_cap!=y.free+8 ||
       p.records!=x.records || q.records!=y.records || p.records_end!=x.records+16 || q.records_end!=y.records+16 || p.records_cap!=x.records+16 || q.records_cap!=y.records+16) return false;
    return same(x.prefix,y.prefix,4) && same(&p.live,&q.live,sizeof(Manager)-offsetof(Manager,live)) && same(x.suffix,y.suffix,4) && same(x.map,y.map,sizeof(x.map)) && same(x.reverse,y.reverse,sizeof(x.reverse)) && same(x.free,y.free,sizeof(x.free)) && same(x.records,y.records,sizeof(x.records)) && same(x.arena,y.arena,sizeof(x.arena)) && x.guard==y.guard;
}
static bool run(const char* s,unsigned live,unsigned fresh,int free_count,bool old,bool lazy=false) {
    invalid=0; init(a,live,fresh,free_count,old); init(b,live,fresh,free_count,old);
    set_active(a); if(lazy) { memset(a.arena,0x69,sizeof(a.arena)); resource_name_arena=0; global(0xcb38)=0; } alloc_calls=zero_calls=make_calls=get_calls=insert_calls=release_calls=0; sequence=0;
    int32_t x=reinterpret_cast<ResourceName*>(const_cast<char*>(s))->insert();
    if(invalid || alloc_calls!=(int)lazy || zero_calls!=(int)lazy || make_calls!=1 || get_calls!=1 || insert_calls!=1 || release_calls!=1 || test_get_fs_head()!=fs_head) return false;
    set_active(b); if(lazy) { memset(b.arena,0x69,sizeof(b.arena)); global(0xcb38)=0; } oracle_allocs=oracle_zeros=0; memcpy(globals_before,shared_globals,sizeof(shared_globals)); memcpy(iat_before,shared_iat,sizeof(shared_iat));
    int32_t y=original_resource_name_pool_insert(s);
    if(lazy) *reinterpret_cast<uint32_t*>(globals_before+0xcb38)=reinterpret_cast<uintptr_t>(b.arena);
    if(invalid || oracle_allocs!=(unsigned)lazy || oracle_zeros!=(unsigned)lazy || test_get_fs_head()!=fs_head || !same(globals_before,shared_globals,sizeof(shared_globals)) || !same(iat_before,shared_iat,sizeof(shared_iat)) || shared_cookie!=0x31415926u) return false;
    int expected=free_count?7-(free_count-1):(int)fresh;
    return x==y && y==expected && b.manager.live==live+1 && b.records[live].refs==0 && equal(a,b);
}
extern "C" int test_main() {
    fs[0]=fs_head; if(test_install_fs(fs)!=0 || test_get_fs_head()!=fs_head)return 1;
    shared_cookie=0x31415926u;
    *reinterpret_cast<uintptr_t*>(shared_iat+0x4b4)=reinterpret_cast<uintptr_t>(&oracle_allocate);
    *reinterpret_cast<uintptr_t*>(shared_iat+0x484)=reinterpret_cast<uintptr_t>(&oracle_zero);
    const char* names[]={"", "a", "abc", "abcd", "abcdefg", "abcdefgh", "a longer resource name with punctuation: /_-."};
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i) for(unsigned old=0;old<2;++old) for(int free_count=0;free_count<3;++free_count) if(!run(names[i],3,5,free_count,old!=0))return 2;
    if(!run("name",0,0,0,false) || !run("name",15,15,0,false) || !run("",0,0,0,false,true) || !run("lazy allocation",3,5,2,false,true))return 3;
    const char msg[]="resource-name-pool-insert: original comparisons passed\n"; test_write(msg,sizeof(msg)-1); return 0;
}
