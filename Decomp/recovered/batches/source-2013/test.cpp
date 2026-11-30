#include "impl.hpp"
#include <stddef.h>
#if defined(__i386__)
#define STDCALL __attribute__((stdcall))
#else
#define STDCALL
#endif
extern "C" void RIFF_THISCALL original_worker_stop_cleanup(CleanupWorker*);
extern "C" void RIFF_THISCALL original_worker_prepare_cleanup(CleanupWorker*);
extern "C" ResourceRegistry* RIFF_THISCALL original_worker_pair_vector_construct(ResourceRegistry*);
extern "C" void original_pool32_chain_set_bitmap(Resource*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
WorkerStopServices worker_stop_services;
struct Clock;
struct ClockVtable { void* pad[17]; void (RIFF_THISCALL *advance)(Clock*); };
struct Clock { ClockVtable* vtable; unsigned char pad[0x244]; uint32_t index; };
struct Mark { unsigned char pad[0x2b]; unsigned char mark; };
struct MarkList { Mark** begin; Mark** end; };
struct Pair { ResourceReference ref; Owner owner; };
struct PoolEntry { Resource resource; unsigned char padding[12]; };
struct Fixture {
    unsigned char worker[0x2d20]; unsigned char events[0xba4];
    Clock clock; ClockVtable clock_vtable; MarkList marks; Mark mark; Mark* mark_pointer[1];
    ResourceRegistry registry; ResourceGroup groups[3]; ResourceGroup* groups_ptr[3];
    Resource* resources[5]; PoolEntry pool[4]; Pair pair[3]; VirtualBaseTable vb; OwnerVtable owner_vtable;
    uint32_t bitmap[4]; unsigned char alloc[3][64];
};
static Fixture f, snapshot;
static unsigned fs_storage[8], log_values[128], snapshot_log[128], log_count, snapshot_log_count, bad, alloc_count, snapshot_alloc_count;
static unsigned char snapshot_globals[0x1f000];
static CleanupWorker* w;
static uint32_t& word(void* p,unsigned n) { return *reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(p)+n); }
static void fill(void* p,unsigned n,unsigned char v) { unsigned char* q=(unsigned char*)p; while(n--) *q++=v; }
static void copy(void* d,const void* s,unsigned n) { unsigned char* a=(unsigned char*)d; const unsigned char* b=(const unsigned char*)s; while(n--) *a++=*b++; }
static bool same(const void* d,const void* s,unsigned n) { const unsigned char* a=(const unsigned char*)d; const unsigned char* b=(const unsigned char*)s; while(n--) if(*a++!=*b++) return false; return true; }
static void log(unsigned x) { if(log_count<128) log_values[log_count++]=x; else bad=1; }
static uint32_t STDCALL wait_cb(void* h,uint32_t timeout) { if(timeout!=0xffffffffu || w->cleaning!=0x7e) bad=1; log(0x10000000u|(uint32_t)(uintptr_t)h); return 0; }
static int STDCALL set_cb(void* h) { if(w->cleaning!=0x7e) bad=1; log(0x20000000u|(uint32_t)(uintptr_t)h); return 0; }
static int STDCALL reset_cb(void* h) { if(w->cleaning!=0x7e) bad=1; log(0x30000000u|(uint32_t)(uintptr_t)h); return 0; }
static void RIFF_THISCALL advance(Clock* c) { if(w->cleaning!=0x7e) bad=1; log(0x40000000u|c->index); }
static void RIFF_THISCALL release(Owner* owner,int flag) { if(flag!=1 || owner->references || w->cleaning!=1) bad=1; unsigned index=0; while(index<3 && owner!=&f.pair[index].owner) ++index; if(index==3) bad=1; log(0x50000000u+index); }
static void* allocate(unsigned size) { if(alloc_count>=3 || (size!=24 && size!=64) || w->cleaning!=1) { bad=1; return 0; } log(0x60000000u|size); return f.alloc[alloc_count++]; }
static void* move_cb(void* dst,const void* src,unsigned n) { if(n) copy(dst,src,n); return dst; }
static void delete_cb(void*) { bad=1; }
static void prepare(CleanupWorker* p) { original_worker_prepare_cleanup(p); }
static ResourceRegistry* create_registry() { void* p=allocate(24); return p ? original_worker_pair_vector_construct((ResourceRegistry*)p) : 0; }
static void mark_chain(Resource* p) { if(w->cleaning!=1) bad=1; original_pool32_chain_set_bitmap(p); }
static void setup(unsigned scenario) {
    fill(&f,sizeof(f),0x5a); fill(shared_globals,sizeof(shared_globals),0); fill(shared_iat,sizeof(shared_iat),0);
    w=(CleanupWorker*)f.worker; w->cleaning=0x7e;
    word(f.worker,0x30)=0x1234; word(f.worker,0x34)=0x3456; word(f.worker,0x60)=0; word(f.worker,0x64)=0;
    word(f.worker,0x78)=0x10; word(f.worker,0x7c)=0x20; word(f.worker,0x84)=0x30; word(f.worker,0x88)=0x40;
    word(f.worker,0xc0)=0x10; word(f.worker,0xc4)=0x20; word(f.worker,0xc8)=0x30; word(f.worker,0xcc)=0x1357;
    f.worker[0xd1]=(scenario==3); word(f.worker,0x2cd0)=0; word(f.worker,0x2cd8)=0; word(f.worker,0x28)=0;
    f.worker[0x2d11]=0x34; f.worker[0x2d12]=0x56;
    for(unsigned i=0;i<2;++i) { unsigned base=0x2944+i*0x1ac; for(unsigned j=0;j<8;++j) { word(f.worker,base+j*12)=0; word(f.worker,base+j*12+4)=0; } }
    word(f.events,0x458)=0x40; word(f.events,0x45c)=0x41; word(f.events,0x460)=0x50; word(f.events,0x464)=0x51; f.events[0xba0]=1;
    f.clock.vtable=&f.clock_vtable; f.clock.index=0; f.clock_vtable.advance=advance;
    f.marks.begin=f.mark_pointer; f.marks.end=f.mark_pointer+1; f.mark_pointer[0]=&f.mark; f.mark.mark=0x55;
    *(void**)(shared_globals+0xcc44)=f.events; *(Clock**)(shared_globals+0xcc74)=&f.clock; *(MarkList**)(shared_globals+0xcc70)=&f.marks;
    *(void**)(shared_globals+0xcc0c)=f.pool; *(uint32_t**)(shared_globals+0x107b0)=f.bitmap; *(uint32_t*)(shared_globals+0x107b4)=128;
    *(void**)(shared_iat+0x124)=(void*)wait_cb; *(void**)(shared_iat+0x120)=(void*)set_cb; *(void**)(shared_iat+0x104)=(void*)reset_cb;
    *(void**)(shared_iat+0x4b4)=(void*)allocate; *(void**)(shared_iat+0x4a4)=(void*)move_cb; *(void**)(shared_iat+0x4b0)=(void*)delete_cb;
    f.registry.begin=f.groups_ptr; f.registry.end=f.groups_ptr+(scenario==1?0:3); f.registry.capacity=f.groups_ptr+3;
    for(unsigned i=0;i<3;++i) { f.groups_ptr[i]=&f.groups[i]; f.groups[i].retain=0; f.groups[i].begin=f.resources; f.groups[i].end=f.resources; }
    f.groups[0].begin=f.resources; f.groups[0].end=f.resources+3; f.groups[1].retain=1; f.groups[1].begin=f.resources+3; f.groups[1].end=f.resources+4; f.groups[2].begin=f.resources+4; f.groups[2].end=f.resources+5;
    f.resources[0]=&f.pool[0].resource; f.resources[1]=0; f.resources[2]=&f.pool[1].resource; f.resources[3]=&f.pool[2].resource; f.resources[4]=&f.pool[3].resource;
    f.vb.offset=4; f.owner_vtable.release=release;
    for(unsigned i=0;i<4;++i) { word(&f.pool[i].resource,0xc)=0; f.pool[i].resource.reference=0; }
    for(unsigned i=0;i<3;++i) { f.pair[i].ref.virtual_bases=&f.vb; f.pair[i].owner.vtable=&f.owner_vtable; f.pair[i].owner.references=i==1?2:1; f.pool[i].resource.reference=&f.pair[i].ref; }
    for(unsigned i=0;i<4;++i) f.bitmap[i]=0;
    *(ResourceRegistry**)(shared_globals+0xcb48)=scenario==0?0:&f.registry;
    worker_stop_services.prepare=prepare; worker_stop_services.registry=(ResourceRegistry**)(shared_globals+0xcb48); worker_stop_services.create_registry=create_registry; worker_stop_services.mark_pool_chain=mark_chain;
    log_count=bad=alloc_count=0;
}
static int run(unsigned scenario) {
    setup(scenario); original_worker_stop_cleanup(w);
    if(test_get_fs_head()!=0x1234abcd || bad || w->cleaning || f.mark.mark!=1) return 1;
    if(scenario==0) { if(alloc_count!=3 || *(void**)(shared_globals+0xcb48)!=f.alloc[0]) return 2; }
    else if(alloc_count || *(void**)(shared_globals+0xcb48)!=&f.registry) return 3;
    if(scenario>1) { if(f.pool[0].resource.reference || f.pool[1].resource.reference || f.pool[2].resource.reference!=&f.pair[2].ref || f.pair[0].owner.references || f.pair[1].owner.references!=1 || f.pair[2].owner.references!=1 || f.bitmap[0]!=0x45 || f.bitmap[1] || f.bitmap[2] || f.bitmap[3]) return 4; }
    copy(&snapshot,&f,sizeof(f)); copy(snapshot_globals,shared_globals,sizeof(shared_globals)); snapshot_alloc_count=alloc_count; snapshot_log_count=log_count; copy(snapshot_log,log_values,log_count*4);
    setup(scenario); w->stop_cleanup();
    if(test_get_fs_head()!=0x1234abcd || bad || snapshot_alloc_count!=alloc_count || snapshot_log_count!=log_count || !same(snapshot_log,log_values,log_count*4) || !same(&snapshot,&f,sizeof(f)) || !same(snapshot_globals,shared_globals,sizeof(shared_globals))) return 5;
    return 0;
}
extern "C" int test_main() {
    if(sizeof(void*)!=4 || sizeof(Resource)!=20 || offsetof(CleanupWorker,cleaning)!=0x2d10 || offsetof(ResourceGroup,retain)!=0x1c0) return 100;
    fs_storage[0]=0x1234abcd; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 101;
    for(unsigned i=0;i<4;++i) { int r=run(i); if(r) return 10*i+r; } return 0;
}
