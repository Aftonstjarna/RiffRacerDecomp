#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
extern "C" riff::WorkerEmbedded* __attribute__((thiscall)) original_worker_embedded_construct(riff::WorkerEmbedded*);
extern "C" void __attribute__((thiscall)) original_worker_pointer_vector_append(riff::PointerVector*, const uint32_t*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
static uint32_t fs_storage[8];
static riff::WorkerManager manager;
static uint32_t slots[32];
static unsigned char arena[1024];
static uint32_t top, event_count;
struct Event { uint32_t kind, a, b, c; };
static Event events[16];
static uint32_t addr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
static void fill(void* p, unsigned n, unsigned char value) { unsigned char* q=static_cast<unsigned char*>(p); for(unsigned i=0;i<n;++i) q[i]=value; }
static void copy(void* p,const void* q,unsigned n) { unsigned char* d=static_cast<unsigned char*>(p); const unsigned char* s=static_cast<const unsigned char*>(q); for(unsigned i=0;i<n;++i)d[i]=s[i]; }
static bool equal(const void* p,const void* q,unsigned n) { const unsigned char* a=static_cast<const unsigned char*>(p); const unsigned char* b=static_cast<const unsigned char*>(q); for(unsigned i=0;i<n;++i)if(a[i]!=b[i])return false; return true; }
extern "C" void* memcpy(void* d,const void* s,size_t n) { copy(d,s,static_cast<unsigned>(n));return d; }
extern "C" void* memset(void* d,int c,size_t n) { fill(d,static_cast<unsigned>(n),static_cast<unsigned char>(c));return d; }
static void event(uint32_t k,uint32_t a,uint32_t b,uint32_t c) { if(event_count<16) { events[event_count].kind=k; events[event_count].a=a; events[event_count].b=b; events[event_count].c=c; ++event_count; } }
extern "C" void* test_new(uint32_t n) { uint32_t start=(top+15u)&~15u; if(start>sizeof(arena) || n>sizeof(arena)-start) return 0; top=start+n; void* p=arena+start; fill(p,n,0xcc); event(1,n,addr(p),0); return p; }
extern "C" void test_delete(void* p) { event(2,addr(p),0,0); }
extern "C" void* test_move(void* d,const void* s,uint32_t n) { event(3,addr(d),addr(s),n); unsigned char* a=static_cast<unsigned char*>(d); const unsigned char* b=static_cast<const unsigned char*>(s); if(addr(a)<addr(b)) for(uint32_t i=0;i<n;++i)a[i]=b[i]; else for(uint32_t i=n;i!=0;--i)a[i-1]=b[i-1];return d; }
extern "C" void test_failure() { event(4,0,0,0); }
namespace riff { WorkerManager* worker_manager() { return &manager; } void RIFF_THISCALL PointerVector::append(const uint32_t* p) { original_worker_pointer_vector_append(this,p); } }
struct Guarded { uint32_t before; riff::WorkerEmbedded value; uint32_t after; };
static Guarded object;
struct Snapshot { Guarded object; riff::WorkerManager manager; uint32_t slots[32]; unsigned char arena[1024]; Event events[16]; uint32_t top, count; };
static Snapshot snapshot;
static void bind(unsigned offset,uintptr_t p) { *reinterpret_cast<uint32_t*>(shared_iat+offset)=static_cast<uint32_t>(p); }
static void reset(unsigned seed,unsigned count,unsigned capacity,bool empty) {
    fill(&object,sizeof(object),static_cast<unsigned char>(seed));
    fill(&manager,sizeof(manager),0x93); fill(slots,sizeof(slots),0x67); fill(arena,sizeof(arena),0x4b); fill(events,sizeof(events),0); top=event_count=0;
    for(unsigned i=0;i<count;++i) slots[i]=0x13570000u+i;
    manager.workers.begin=empty?0:addr(slots);
    manager.workers.end=empty?0:addr(slots)+count*4;
    manager.workers.capacity_end=empty?0:addr(slots)+capacity*4;
    *reinterpret_cast<uint32_t*>(shared_globals+0x1d424)=addr(&manager);
}
static int run(unsigned seed,unsigned count,unsigned capacity,bool empty) {
    reset(seed,count,capacity,empty);
    if(object.value.construct()!=&object.value || test_get_fs_head()!=fs_storage[0])return 1;
    copy(&snapshot.object,&object,sizeof(object)); copy(&snapshot.manager,&manager,sizeof(manager)); copy(snapshot.slots,slots,sizeof(slots)); copy(snapshot.arena,arena,sizeof(arena)); copy(snapshot.events,events,sizeof(events)); snapshot.top=top;snapshot.count=event_count;
    reset(seed,count,capacity,empty);
    if(original_worker_embedded_construct(&object.value)!=&object.value || test_get_fs_head()!=fs_storage[0])return 2;
    if(!equal(&snapshot.object,&object,sizeof(object)) || !equal(&snapshot.manager,&manager,sizeof(manager)))return 3;
    if(!equal(snapshot.slots,slots,sizeof(slots)) || !equal(snapshot.arena,arena,sizeof(arena)))return 4;
    if(!equal(snapshot.events,events,sizeof(events)) || snapshot.top!=top || snapshot.count!=event_count)return 5;
    if(object.before!=snapshot.object.before || object.after!=snapshot.object.after || object.value.untouched_62 != static_cast<uint16_t>(seed*0x101u))return 6;
    uint32_t* stored=reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(manager.workers.end-4));
    if(*stored!=addr(&object.value) || manager.unknown_00!=0x93939393u)return 7;
    return 0;
}
extern "C" int test_main() {
    if(sizeof(riff::WorkerEmbedded)!=0x70 || offsetof(riff::WorkerEmbedded,flags_60)!=0x60 || offsetof(riff::WorkerManager,workers)!=4)return 10;
    fs_storage[0]=0x13579bdfu; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0])return 11;
    *reinterpret_cast<uint32_t*>(shared_cookie)=0xabcdef12u;
    bind(0x4b4,reinterpret_cast<uintptr_t>(&test_new)); bind(0x4b0,reinterpret_cast<uintptr_t>(&test_delete)); bind(0x4a4,reinterpret_cast<uintptr_t>(&test_move)); bind(0x164,reinterpret_cast<uintptr_t>(&test_failure)); bind(0x168,reinterpret_cast<uintptr_t>(&test_failure));
    for(unsigned seed=0;seed<256;seed+=17) {
        int e=run(seed,0,0,true); if(e)return 20+e;
        for(unsigned count=0;count<=8;++count) for(unsigned spare=0;spare<=3;++spare) { e=run(seed,count,count+spare,false); if(e)return 30+e; }
    }
    return 0;
}
