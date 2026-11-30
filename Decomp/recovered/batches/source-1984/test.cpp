#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_worker_record12_reallocate(WorkerRecord12Vector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

__attribute__((section(".shared_iat"),used,aligned(4))) static uint32_t iat[1024];
__attribute__((section(".shared_cookie"),used,aligned(4))) static uint32_t cookie;
__attribute__((section(".shared_globals"),used,aligned(4))) static uint8_t globals[0x1f000];
static uint32_t fs_storage[8];
static WorkerRecord12 allocation[16];
static unsigned alloc_calls, free_calls, failure_calls, requested;
static void* freed;
static WorkerRecord12Vector* observed;
static WorkerRecord12* expected_old;
static bool free_saw_old_fields;
static bool return_null;
static void* alloc_callback(uint32_t size) {
    ++alloc_calls; requested=size;
    return return_null ? 0 : allocation;
}
static void free_callback(void* ptr) {
    ++free_calls; freed=ptr;
    free_saw_old_fields = observed->begin == expected_old;
}
static void failure_callback() { ++failure_calls; }
void* worker_record12_allocate(uint32_t n) { return alloc_callback(n); }
void worker_record12_allocation_failure() { failure_callback(); }
void worker_record12_deallocate(void* p) { free_callback(p); }

struct PoolEntry { uint32_t value, references; };
struct Pool { uint32_t unknown; int16_t* map; uint8_t padding[32]; PoolEntry* entries; };
static Pool pool;
static int16_t map_data[4];
static PoolEntry entries[4];
struct Ref { uint32_t marker; const int32_t* offsets; uint32_t pad[5]; uint32_t vt; uint32_t count; uint32_t tail; };
static const int32_t offsets[2]={0,24};
static Ref refs[4];
static void reset_pool() {
    for(int i=0;i<4;++i) {
        map_data[i]=static_cast<int16_t>(i);
        entries[i].value=0x34560000u+i; entries[i].references=10+i;
        refs[i].marker=0x10000u+i; refs[i].offsets=offsets;
        for(int j=0;j<5;++j) refs[i].pad[j]=0x20000u+i*8+j;
        refs[i].vt=0x12345678; refs[i].count=10+i; refs[i].tail=0x67890000u+i;
    }
    pool.unknown=0x11111111; pool.map=map_data; pool.entries=entries;
    *reinterpret_cast<Pool**>(globals+0x1d3d8)=&pool;
}
// Test adapters for the two engine dependencies. These model only the valid,
// already-initialized pool and nonzero post-copy counts exercised below.
void worker_record12_copy_construct(WorkerRecord12* first, WorkerRecord12* last, WorkerRecord12* destination, uint32_t) {
    while(first != last) {
        if(destination) {
            destination->word=first->word; destination->handle=first->handle;
            if(first->handle>=0) ++pool.entries[pool.map[first->handle]].references;
            destination->reference=first->reference;
            if(first->reference) {
                char* p=static_cast<char*>(first->reference);
                int32_t* offsets_ptr=*reinterpret_cast<int32_t**>(p+4);
                ++*reinterpret_cast<uint32_t*>(p+8+offsets_ptr[1]);
            }
        }
        ++first;
        destination=reinterpret_cast<WorkerRecord12*>(reinterpret_cast<uintptr_t>(destination)+12);
    }
}
void worker_record12_destroy_range(WorkerRecord12* first, WorkerRecord12* last, int32_t) {
    while(first != last) {
        if(first->reference) {
            char* p=static_cast<char*>(first->reference);
            int32_t* offsets_ptr=*reinterpret_cast<int32_t**>(p+4);
            --*reinterpret_cast<uint32_t*>(p+8+offsets_ptr[1]);
        }
        if(first->handle>=0) { --pool.entries[pool.map[first->handle]].references; first->handle=-1; }
        ++first;
    }
}
static void install_imports() {
    *reinterpret_cast<void* (**)(uint32_t)>(&iat[0x4b4/4])=alloc_callback;
    *reinterpret_cast<void (**)(void*)>(&iat[0x4b0/4])=free_callback;
    *reinterpret_cast<void (**)()>(&iat[0x164/4])=failure_callback;
}
struct Snapshot {
    WorkerRecord12 old[4], copied[16];
    uint32_t refcounts[4], poolcounts[4];
    uintptr_t begin, end, cap;
    unsigned allocs, frees, failures, size;
    bool freed_old, free_order;
    uint32_t guards[2];
};
struct Guarded { uint32_t before; WorkerRecord12Vector vector; uint32_t after; };
static void run(bool original, unsigned count, unsigned capacity, bool old_exists, bool null_alloc, Snapshot& s) {
    reset_pool();
    WorkerRecord12 old[4];
    for(unsigned i=0;i<4;++i) {
        old[i].word=0xa0b00000u+i; old[i].handle=(i&1)?-2:static_cast<int32_t>(i);
        old[i].reference=(i==1 || i==2)?&refs[i]:0;
    }
    for(unsigned i=0;i<16;++i) { allocation[i].word=0xcccccccc; allocation[i].handle=static_cast<int32_t>(0xccccccccu); allocation[i].reference=reinterpret_cast<void*>(0xccccccccu); }
    Guarded g={0x12481248,{old_exists?old:0,old_exists?old+count:0,old_exists?old+4:0},0x87654321};
    observed=&g.vector; expected_old=g.vector.begin;
    alloc_calls=free_calls=failure_calls=requested=0; freed=0; free_saw_old_fields=false; return_null=null_alloc;
    if(original) original_worker_record12_reallocate(&g.vector,capacity);
    else g.vector.reallocate(capacity);
    for(unsigned i=0;i<4;++i) { s.old[i]=old[i]; s.refcounts[i]=refs[i].count; s.poolcounts[i]=entries[i].references; }
    for(unsigned i=0;i<16;++i) s.copied[i]=allocation[i];
    s.begin=reinterpret_cast<uintptr_t>(g.vector.begin);
    s.end=reinterpret_cast<uintptr_t>(g.vector.end);
    s.cap=reinterpret_cast<uintptr_t>(g.vector.capacity_end);
    s.allocs=alloc_calls; s.frees=free_calls; s.failures=failure_calls; s.size=requested;
    s.freed_old=(freed==old); s.free_order=free_saw_old_fields;
    s.guards[0]=g.before; s.guards[1]=g.after;
}
static bool equal_record(const WorkerRecord12& a,const WorkerRecord12& b) {
    return a.word==b.word && a.handle==b.handle && a.reference==b.reference;
}
static int check(unsigned count, unsigned capacity, bool old_exists, bool null_alloc) {
    Snapshot a,b;
    run(true,count,capacity,old_exists,null_alloc,a);
    if(test_get_fs_head()!=fs_storage[0]) return 1;
    run(false,count,capacity,old_exists,null_alloc,b);
    if(a.begin!=b.begin || a.end!=b.end || a.cap!=b.cap || a.allocs!=b.allocs || a.frees!=b.frees ||
       a.failures!=b.failures || a.size!=b.size || a.freed_old!=b.freed_old || a.free_order!=b.free_order ||
       a.guards[0]!=b.guards[0] || a.guards[1]!=b.guards[1]) return 2;
    for(int i=0;i<4;++i) {
        if(!equal_record(a.old[i],b.old[i]) || a.refcounts[i]!=b.refcounts[i] || a.poolcounts[i]!=b.poolcounts[i]) return 3;
        if(a.old[i].word!=0xa0b00000u+static_cast<unsigned>(i) ||
           a.old[i].reference!=((i==1 || i==2)?&refs[i]:0)) return 11;
        int expected_handle=(i&1)?-2:i;
        if(old_exists && static_cast<unsigned>(i)<count && expected_handle>=0) expected_handle=-1;
        if(a.old[i].handle!=expected_handle) return 12;
    }
    for(int i=0;i<16;++i) if(!equal_record(a.copied[i],b.copied[i])) return 4;
    if(a.guards[0]!=0x12481248 || a.guards[1]!=0x87654321 || a.allocs!=(capacity && capacity<=0x15555555u?1u:0u) ||
       a.frees!=(old_exists?1u:0u) || (old_exists && (!a.freed_old || !a.free_order))) return 5;
    if(a.failures != ((capacity > 0x15555555u || (capacity && null_alloc)) ? 1u : 0u)) return 9;
    if(a.allocs && a.size != capacity*12u) return 10;
    if(a.begin != (capacity && capacity<=0x15555555u && !null_alloc ? reinterpret_cast<uintptr_t>(allocation) : 0u) ||
       a.end != a.begin+count*12u || a.cap != a.begin+capacity*12u) return 13;
    for(unsigned i=count;i<16;++i)
        if(a.copied[i].word!=0xccccccccu || static_cast<uint32_t>(a.copied[i].handle)!=0xccccccccu ||
           reinterpret_cast<uintptr_t>(a.copied[i].reference)!=0xccccccccu) return 14;
    if(!null_alloc && capacity<=16 && capacity>=count && capacity) {
        if(a.begin!=reinterpret_cast<uintptr_t>(allocation) || a.end!=a.begin+count*12 || a.cap!=a.begin+capacity*12) return 6;
        for(unsigned i=0;i<count;++i) if(a.copied[i].word!=0xa0b00000u+i || a.copied[i].handle!=((i&1)?-2:static_cast<int>(i))) return 7;
        for(unsigned i=0;i<4;++i) if(a.refcounts[i]!=10+i || a.poolcounts[i]!=10+i) return 8;
    }
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdf; if(test_install_fs(fs_storage)!=0) return 1;
    cookie=0xbb40e64e; install_imports();
    int e;
    e=check(0,0,false,false); if(e) return 10+e;
    e=check(0,0,true,false); if(e) return 20+e;
    e=check(0,4,false,false); if(e) return 30+e;
    e=check(0,4,true,false); if(e) return 40+e;
    e=check(1,1,true,false); if(e) return 50+e;
    e=check(4,4,true,false); if(e) return 60+e;
    e=check(4,9,true,false); if(e) return 70+e;
    // The controlled bad-allocation callback returns, unlike the real CRT;
    // empty input permits observation of the subsequent arithmetic safely.
    e=check(0,0x15555555u,false,true); if(e) return 80+e;
    e=check(0,7,false,true); if(e) return 90+e;
    e=check(0,0x15555556u,false,false); if(e) return 100+e;
    e=check(0,0xffffffffu,false,false); if(e) return 110+e;
    return 0;
}
