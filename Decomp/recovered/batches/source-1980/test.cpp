#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" uint32_t RIFF_THISCALL original_fixed_stride_array_construct(riff::FixedStridePool*,uint32_t,uint32_t);
extern "C" void RIFF_THISCALL original_worker_pointer_vector_append(riff::PointerVector*,const uint32_t*);
extern "C" void RIFF_THISCALL original_u32_vector_reallocate(riff::PointerVector*,uint32_t);
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
static uint32_t fs_storage[8];
static unsigned char arena[32768];
static uint32_t top;
struct Event { uint32_t kind, a, b, c; };
static Event events[64];
static uint32_t event_count;
static uint32_t addr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
static void fill(void* p, unsigned n, unsigned char b) { unsigned char* q=static_cast<unsigned char*>(p); for(unsigned i=0;i<n;++i) q[i]=b; }
static void copy(void* p,const void* q,unsigned n) { unsigned char* d=static_cast<unsigned char*>(p); const unsigned char* s=static_cast<const unsigned char*>(q); for(unsigned i=0;i<n;++i)d[i]=s[i]; }
static bool equal(const void* p,const void* q,unsigned n) { const unsigned char* a=static_cast<const unsigned char*>(p); const unsigned char* b=static_cast<const unsigned char*>(q); for(unsigned i=0;i<n;++i)if(a[i]!=b[i])return false; return true; }
extern "C" void* memcpy(void* d,const void* s,size_t n) { copy(d,s,static_cast<unsigned>(n)); return d; }
extern "C" void* memset(void* d,int c,size_t n) { fill(d,static_cast<unsigned>(n),static_cast<unsigned char>(c)); return d; }
static void record(uint32_t k,uint32_t a,uint32_t b,uint32_t c) { if(event_count<64) { Event& e=events[event_count++];e.kind=k;e.a=a;e.b=b;e.c=c; } }
extern "C" void* test_new(uint32_t n) { uint32_t start=(top+15u)&~15u; if(start>sizeof(arena) || n>sizeof(arena)-start)return 0; top=start+n; void* p=arena+start; fill(p,n,0xc3); record(1,n,addr(p),0); return p; }
extern "C" void test_delete(void* p) { record(2,addr(p),0,0); }
extern "C" void* test_move(void* d,const void* s,uint32_t n) { record(3,addr(d),addr(s),n); unsigned char* a=static_cast<unsigned char*>(d); const unsigned char* b=static_cast<const unsigned char*>(s); if(addr(a)<addr(b))for(uint32_t i=0;i<n;++i)a[i]=b[i]; else for(uint32_t i=n;i!=0;--i)a[i-1]=b[i-1]; return d; }
extern "C" void test_failure() { record(4,0,0,0); }
extern "C" void* riff_pool_operator_new(uint32_t n) { return test_new(n); }
extern "C" void* riff_pool_array_new(uint32_t n) { return test_new(n); }
extern "C" void riff_pool_length_error(const char*) { test_failure(); }
void RIFF_THISCALL riff::PointerVector::append(const uint32_t* v) { original_worker_pointer_vector_append(this,v); }
void RIFF_THISCALL riff::PointerVector::reallocate(uint32_t n) { original_u32_vector_reallocate(this,n); }
static void bind(unsigned offset,uintptr_t p) { *reinterpret_cast<uint32_t*>(shared_iat+offset)=static_cast<uint32_t>(p); }
struct Snapshot { riff::FixedStridePool pool; unsigned char free_mem[256], block_mem[256], arena_mem[32768]; Event ev[64]; uint32_t count,used,result; };
static Snapshot snap;
static unsigned char free_mem[256], block_mem[256];
struct Guarded { uint32_t before; riff::FixedStridePool pool; uint32_t after; };
static Guarded state;
static void reset(unsigned mode,uint32_t count,uint32_t size,uint32_t active,unsigned spare,unsigned block_spare) {
    fill(&state,sizeof(state),0xa5); fill(free_mem,sizeof(free_mem),0x5a); fill(block_mem,sizeof(block_mem),0x6b); fill(arena,sizeof(arena),0x7c); fill(events,sizeof(events),0); top=event_count=0;
    riff::FixedStridePool& p=state.pool; p.block_count=count; p.active_requests=active; p.direct_allocations=0xfffffffeu; p.last_stride=0xabcdef01;
    p.free_slots.begin=addr(free_mem); p.free_slots.end=addr(free_mem)+(mode==1?12:0); p.free_slots.capacity_end=p.free_slots.end+spare*4;
    p.blocks.begin=addr(block_mem); p.blocks.end=addr(block_mem); p.blocks.capacity_end=addr(block_mem)+block_spare*4;
    uint32_t* slots=reinterpret_cast<uint32_t*>(free_mem); slots[0]=0x11111111;slots[1]=0x22222222;slots[2]=0x33333333;
    (void)size;
}
static int run(unsigned mode,uint32_t count,uint32_t size,uint32_t active,unsigned spare,unsigned block_spare) {
    reset(mode,count,size,active,spare,block_spare);
    uint32_t arg1=mode==0 ? size+1u : size;
    uint32_t result=state.pool.allocate(arg1,size);
    copy(&snap.pool,&state.pool,sizeof(snap.pool)); copy(snap.free_mem,free_mem,sizeof(free_mem)); copy(snap.block_mem,block_mem,sizeof(block_mem)); copy(snap.arena_mem,arena,sizeof(arena)); copy(snap.ev,events,sizeof(events)); snap.count=event_count;snap.used=top;snap.result=result;
    if(state.before!=0xa5a5a5a5u || state.after!=0xa5a5a5a5u || test_get_fs_head()!=fs_storage[0])return 1;
    reset(mode,count,size,active,spare,block_spare);
    result=original_fixed_stride_array_construct(&state.pool,arg1,size);
    if(test_get_fs_head()!=fs_storage[0])return 2;
    if(state.before!=0xa5a5a5a5u || state.after!=0xa5a5a5a5u)return 3;
    if(result!=snap.result || !equal(&state.pool,&snap.pool,sizeof(snap.pool)))return 4;
    if(!equal(free_mem,snap.free_mem,sizeof(free_mem)) || !equal(block_mem,snap.block_mem,sizeof(block_mem)))return 5;
    if(!equal(arena,snap.arena_mem,sizeof(arena)) || event_count!=snap.count || top!=snap.used || !equal(events,snap.ev,sizeof(events)))return 6;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0])return 10;
    bind(0x4b4,reinterpret_cast<uintptr_t>(&test_new)); bind(0x4b0,reinterpret_cast<uintptr_t>(&test_delete)); bind(0x4a4,reinterpret_cast<uintptr_t>(&test_move)); bind(0x164,reinterpret_cast<uintptr_t>(&test_failure)); bind(0x168,reinterpret_cast<uintptr_t>(&test_failure));
    for(unsigned mode=0;mode<4;++mode) for(unsigned n=1;n<=9;++n) for(unsigned s=1;s<=17;s+=4) for(unsigned spare=0;spare<=12;spare+=4) for(unsigned b=0;b<=2;++b) {
        uint32_t active=mode==3?4:0; if(mode==3 && n==9)active=0xffffffffu;
        int e=run(mode,n,s,active,spare,b); if(e)return 20+e;
    }
    if(run(0,1,0,0,0,0) || run(1,1,0,0xffffffffu,0,0) || run(3,1,0,2,0,0))return 30;
    return 0;
}
