#include "impl.hpp"
#include <stdint.h>
extern "C" int __attribute__((thiscall)) original_resource_name_lookup(const ResourceNameInput*);
extern "C" void __attribute__((thiscall)) original_pool_string_allocate(uint32_t*, const char*);
extern "C" void __attribute__((thiscall)) original_pool_slot_release(uint32_t*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
static const uint32_t head = 0x13572468u;
static unsigned failures, constructs, destructs, gets;
static ResourceNameSingleton* manager;
static char* arena_base;
ResourceNameTemporary::ResourceNameTemporary(const char* name) {
    ++constructs; original_pool_string_allocate(&offset,name);
    if (test_get_fs_head()!=head) ++failures;
}
ResourceNameTemporary::~ResourceNameTemporary() {
    ++destructs; original_pool_slot_release(&offset);
    if (test_get_fs_head()!=head) ++failures;
}
ResourceNameSingleton* resource_name_singleton_get() { ++gets; return manager; }
ResourceNameSingleton* resource_name_singleton_current() { return manager; }
const char* resource_name_arena_base() { return arena_base; }
void resource_name_index_out_of_range() { ++failures; for (;;) {} }
static void fill(void* dst, unsigned char v, unsigned n) { unsigned char* p=(unsigned char*)dst; while(n--) *p++=v; }
static bool equal(const void* a, const void* b, unsigned n) {
    const unsigned char* x=(const unsigned char*)a; const unsigned char* y=(const unsigned char*)b;
    while(n--) { if (*x++!=*y++) return false; } return true;
}
struct Fixture {
    ResourceNameSingleton m;
    int16_t handles[8];
    ResourceNameRecord records[8];
    uint32_t arena[128];
    uint32_t guard;
};
static void init(Fixture& f, int count) {
    fill(&f,0xa5,sizeof(f));
    f.m.dense_to_handle=f.handles; f.m.records=f.records; f.m.records_end=f.records+8;
    f.m.records_capacity=f.records+8; f.m.count=(int16_t)count;
    for (int i=0;i<8;i++) { f.handles[i]=(int16_t)(i==0 ? -32768 : i==1 ? -1 : i==2 ? 32767 : 100+i); f.records[i].unknown=0x72340000u+i; }
    fill(f.arena,0,sizeof(f.arena));
    // Allocated sentinel and named blocks; the final free block supplies the temporary.
    f.arena[0]=0x80000001u;
    const char* names[8]={"", "A", "alpha", "alpha", "alphab", "ALPHA", "xy", "longer-name"};
    for (int i=0;i<8;i++) {
        unsigned off=8u+i*24u; f.records[i].arena_offset=off;
        f.arena[off/4]=0x80000003u | (3u<<15);
        char* p=(char*)f.arena+off+4; const char* s=names[i]; do { *p++=*s; } while(*s++);
    }
    f.arena[2]=0x80000003u | (1u<<15);
    f.arena[50]=0x40000027u | (3u<<15);
    f.guard=0x8745acdeu;
}
static void globals(Fixture& f) {
    manager=&f.m; arena_base=(char*)f.arena;
    *reinterpret_cast<ResourceNameSingleton**>(shared_globals+0x1d3f8)=manager;
    *reinterpret_cast<char**>(shared_globals+0xcb38)=arena_base;
}
static bool check(int count, const char* name, int expected) {
    Fixture f; init(f,count); globals(f);
    ResourceNameSingleton before=f.m; int16_t handles[8]; ResourceNameRecord records[8];
    for (int i=0;i<8;i++) { handles[i]=f.handles[i]; records[i]=f.records[i]; }
    uint32_t before_arena[128]; for(int i=0;i<128;i++) before_arena[i]=f.arena[i];
    gets=constructs=destructs=failures=0;
    int a=reinterpret_cast<const ResourceNameInput*>(name)->lookup();
    if (a!=expected || constructs!=1 || destructs!=1 || gets!=1u || failures) return false;
    if (!equal(&f.m,&before,sizeof(before)) || !equal(handles,f.handles,sizeof(handles)) || !equal(records,f.records,sizeof(records)) || f.guard!=0x8745acdeu) return false;
    uint32_t result_arena[128]; for(int i=0;i<128;i++) result_arena[i]=f.arena[i];
    for(int i=0;i<128;i++) f.arena[i]=before_arena[i];
    int b=original_resource_name_lookup(reinterpret_cast<const ResourceNameInput*>(name));
    if(test_get_fs_head()!=head || b!=a || shared_cookie!=0x31415926u) return false;
    if(!equal(result_arena,f.arena,sizeof(result_arena)) || !equal(&f.m,&before,sizeof(before)) || !equal(handles,f.handles,sizeof(handles)) || !equal(records,f.records,sizeof(records)) || f.guard!=0x8745acdeu) return false;
    return *reinterpret_cast<ResourceNameSingleton**>(shared_globals+0x1d3f8)==manager && *reinterpret_cast<char**>(shared_globals+0xcb38)==arena_base;
}
extern "C" int test_main() {
    uint32_t fs[8]={head}; if(test_install_fs(fs)!=0 || test_get_fs_head()!=head) return 1;
    shared_cookie=0x31415926u;
    if(!check(0,"alpha",-1) || !check(0,"",-1)) return 2;
    if(!check(8,"",-32768) || !check(8,"A",-1) || !check(8,"alpha",32767) || !check(8,"alphab",104) || !check(8,"ALPHA",105) || !check(8,"xy",106) || !check(8,"longer-name",107)) return 3;
    if(!check(3,"xy",-1) || !check(3,"alpha",32767) || !check(1,"A",-1)) return 5;
    if(!check(8,"a",-1) || !check(8,"Alpha",-1) || !check(8,"alphac",-1) || !check(8,"longer-nam",-1) || !check(2,"alpha",-1)) return 4;
    const char msg[]="resource name lookup comparisons passed\n"; test_write(msg,sizeof(msg)-1); return 0;
}
