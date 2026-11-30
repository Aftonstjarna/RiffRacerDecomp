#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_worker_pair_vector_reallocate(WorkerPairVector*, uint32_t);
extern "C" void __attribute__((thiscall)) original_pool_string_allocate(uint32_t*, const char*);
extern "C" void __attribute__((thiscall)) original_pool_slot_release(uint32_t*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
}
extern "C" void* memset(void* p, int c, size_t n) { unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;++i)d[i]=(unsigned char)c; return p; }
extern "C" void* memcpy(void* p, const void* q, size_t n) { unsigned char* d=(unsigned char*)p; const unsigned char* s=(const unsigned char*)q; for(size_t i=0;i<n;++i)d[i]=s[i]; return p; }
static bool equal(const void* a,const void* b,size_t n) { const unsigned char* p=(const unsigned char*)a; const unsigned char* q=(const unsigned char*)b; for(size_t i=0;i<n;++i)if(p[i]!=q[i])return false; return true; }
static uint32_t fs[8];
static const uint32_t head=0x13572468u;
struct Fixture {
    uint32_t before;
    WorkerPair old[8];
    uint32_t between;
    WorkerPair replacement[8];
    uint32_t after;
    unsigned char arena[0x20000];
    uint32_t arena_guard;
};
static Fixture a,b;
static unsigned char globals_snapshot[sizeof(shared_globals)], iat_snapshot[sizeof(shared_iat)];
static Fixture* active;
static unsigned allocs, frees, failures, size_seen, creates, releases, invalid, event_count;
static unsigned events[32];
static void* freed;
unsigned char* worker_pair_pool_base;
void* worker_pair_allocate(size_t n) { ++allocs; size_seen=(unsigned)n; events[event_count++]=1; return active->replacement; }
void worker_pair_deallocate(void* p) { ++frees; freed=p; events[event_count++]=2; }
void worker_pair_allocation_failure() { ++failures; }
void worker_pair_construct_name(uint32_t* slot, const char* text) {
    ++creates; events[event_count++]=3;
    if (text < (const char*)active->arena || text >= (const char*)active->arena+sizeof(active->arena)) invalid=1;
    original_pool_string_allocate(slot,text);
    if(test_get_fs_head()!=head) invalid=1;
}
void worker_pair_release_name(uint32_t* slot) {
    ++releases; events[event_count++]=4;
    original_pool_slot_release(slot);
    if(test_get_fs_head()!=head) invalid=1;
}
static void bind(Fixture& f) { active=&f; worker_pair_pool_base=f.arena; *reinterpret_cast<uint32_t*>(shared_globals+0xcb38)=(uint32_t)(uintptr_t)f.arena; }
static void reset_log() { allocs=frees=failures=size_seen=creates=releases=invalid=event_count=0; freed=0; memset(events,0,sizeof(events)); }
static void init(Fixture& f,unsigned count) {
    memset(&f,0xa5,sizeof(f));
    f.before=0x12345678; f.between=0x56789abc; f.after=0xabcdef12; f.arena_guard=0x4321fedc;
    memset(f.arena,0,sizeof(f.arena));
    *reinterpret_cast<uint32_t*>(f.arena)=0x80000001u;
    *reinterpret_cast<uint32_t*>(f.arena+8)=0x4000bfffu;
    bind(f);
    const char* names[]={"alpha", "", "0123456789abcdef", "alpha", "x", "12345678"};
    for(unsigned i=0;i<count;++i) {
        f.old[i].name_offset=0;
        original_pool_string_allocate(&f.old[i].name_offset,names[i]);
        f.old[i].value=0x84000000u+i*0x10101u;
        if(test_get_fs_head()!=head) invalid=1;
    }
}
struct Guarded { uint32_t before; WorkerPairVector vector; uint32_t after; };
static int run(unsigned count,unsigned capacity,bool has_old) {
    invalid=0; init(a,count); init(b,count); if(invalid)return 1;
    Guarded x={0x33333333u,{has_old?a.old:0,has_old?a.old+count:0,has_old?a.old+8:0},0x77777777u};
    Guarded y={0x33333333u,{has_old?b.old:0,has_old?b.old+count:0,has_old?b.old+8:0},0x77777777u};
    bind(a); reset_log();
    memcpy(globals_snapshot,shared_globals,sizeof(shared_globals)); memcpy(iat_snapshot,shared_iat,sizeof(shared_iat));
    x.vector.reallocate(capacity);
    unsigned ca=allocs,cf=frees,cs=size_seen,cc=creates,cr=releases,ce=event_count;
    unsigned ev[32]; memcpy(ev,events,sizeof(ev));
    if(invalid || failures || test_get_fs_head()!=head || (has_old && freed!=a.old) || !equal(globals_snapshot,shared_globals,sizeof(shared_globals)) || !equal(iat_snapshot,shared_iat,sizeof(shared_iat)) || shared_cookie!=0x1234abcdu)return 2;
    bind(b); reset_log();
    memcpy(globals_snapshot,shared_globals,sizeof(shared_globals)); memcpy(iat_snapshot,shared_iat,sizeof(shared_iat));
    original_worker_pair_vector_reallocate(&y.vector,capacity);
    if(invalid || failures || test_get_fs_head()!=head || (has_old && freed!=b.old) || !equal(globals_snapshot,shared_globals,sizeof(shared_globals)) || !equal(iat_snapshot,shared_iat,sizeof(shared_iat)) || shared_cookie!=0x1234abcdu)return 3;
    if(ca!=allocs || cf!=frees || cs!=size_seen || ca!=(capacity?1u:0u) || cf!=(has_old?1u:0u) || (capacity && cs!=capacity*8))return 4;
    // Original helper calls occur internally, while the recovered hooks log them.
    if(cc!=count || cr!=count || ce!=(capacity?1u:0u)+2*count+(has_old?1u:0u))return 5;
    unsigned k=0; if(capacity && ev[k++]!=1)return 6;
    for(unsigned i=0;i<count;++i)if(ev[k++]!=3)return 7;
    for(unsigned i=0;i<count;++i)if(ev[k++]!=4)return 8;
    if(has_old && ev[k++]!=2)return 9;
    if(x.before!=y.before || x.after!=y.after || x.before!=0x33333333u || x.after!=0x77777777u)return 10;
    if(x.vector.begin!=(capacity?a.replacement:0) || y.vector.begin!=(capacity?b.replacement:0))return 11;
    if(x.vector.end!=(capacity?a.replacement+count:0) || y.vector.end!=(capacity?b.replacement+count:0))return 12;
    if(x.vector.capacity_end!=(capacity?a.replacement+capacity:0) || y.vector.capacity_end!=(capacity?b.replacement+capacity:0))return 13;
    if(!equal(a.old,b.old,sizeof(a.old)) || !equal(a.replacement,b.replacement,sizeof(a.replacement)) || !equal(a.arena,b.arena,sizeof(a.arena)))return 14;
    if(a.before!=b.before || a.between!=b.between || a.after!=b.after || a.arena_guard!=b.arena_guard || a.before!=0x12345678 || a.between!=0x56789abc || a.after!=0xabcdef12 || a.arena_guard!=0x4321fedc)return 15;
    for(unsigned i=0;i<count;++i) if(a.old[i].name_offset || a.old[i].value!=0x84000000u+i*0x10101u || a.replacement[i].value!=a.old[i].value)return 16;
    return 0;
}
extern "C" int test_main() {
    fs[0]=head; if(test_install_fs(fs)!=0 || test_get_fs_head()!=head)return 90;
    *reinterpret_cast<void**>(shared_iat+0x4b4)=reinterpret_cast<void*>(&worker_pair_allocate);
    *reinterpret_cast<void**>(shared_iat+0x4b0)=reinterpret_cast<void*>(&worker_pair_deallocate);
    *reinterpret_cast<void**>(shared_iat+0x164)=reinterpret_cast<void*>(&worker_pair_allocation_failure);
    *reinterpret_cast<void**>(shared_iat+0x484)=reinterpret_cast<void*>(&memset);
    shared_cookie=0x1234abcdu;
    const unsigned cases[][3]={{0,0,0},{0,5,0},{0,0,1},{0,3,1},{1,1,1},{2,5,1},{4,4,1},{6,8,1}};
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i) { int r=run(cases[i][0],cases[i][1],cases[i][2]!=0); if(r)return 100+i*16+r; }
    return 0;
}
