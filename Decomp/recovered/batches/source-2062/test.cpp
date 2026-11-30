#include "impl.hpp"
#include <stddef.h>
extern "C" void __attribute__((thiscall)) original_pointer_vector_ensure_spare_4428f0(PointerVector*, WorkerView**);
extern "C" void __attribute__((thiscall)) original_worker_view_pointer_vector_reallocate(PointerVector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
static uint32_t fs_storage[8];
static WorkerView* new_storage[64];
static unsigned allocated, freed, requested, error_calls, realloc_calls;
static void* freed_pointer;
static uint32_t observed_count;
static uint32_t* watched_count;
extern "C" void* allocate_test(size_t n) {
    ++allocated; requested = (unsigned)n;
    if (watched_count) observed_count = *watched_count;
    for (unsigned i=0;i<64;++i) new_storage[i]=reinterpret_cast<WorkerView*>(0x55555555u);
    return new_storage;
}
extern "C" void free_test(void* p) { ++freed; freed_pointer=p; }
void pointer_vector_length_error() { ++error_calls; }
void pointer_vector_reallocate(PointerVector& vector, uint32_t capacity) {
    ++realloc_calls;
    original_worker_view_pointer_vector_reallocate(&vector, capacity);
}
struct OffsetTable { int32_t zero, offset; };
struct RefTable { void (__attribute__((thiscall)) *destroy)(void*, unsigned); };
struct View { OffsetTable* offsets; uint32_t marker; RefTable* table; uint32_t refs; uint32_t tail; };
static unsigned destroys;
static void __attribute__((thiscall)) destroy(void*, unsigned) { ++destroys; }
static OffsetTable offsets = {0,8};
static RefTable table = {destroy};
static int run_case(bool oracle, unsigned count, unsigned capacity, bool allocated_empty) {
    View a={&offsets,0x12345678u,&table,100,0xabcdef12u};
    View b={&offsets,0x87654321u,&table,7,0xabcdef34u};
    WorkerView* old[32];
    for (unsigned i=0;i<32;++i) old[i]=reinterpret_cast<WorkerView*>(0x77777777u);
    for (unsigned i=0;i<count;++i) old[i]=(i%3==0) ? reinterpret_cast<WorkerView*>(&a) : (i%3==1 ? 0 : reinterpret_cast<WorkerView*>(&b));
    bool has_old = capacity || allocated_empty;
    struct Guarded { uint32_t before; PointerVector v; uint32_t after; };
    Guarded g={0xdeadbeefu,{0,0,0},0x1234abcdu};
    if (has_old) { g.v.begin=old; g.v.end=old+count; g.v.capacity_end=old+capacity; }
    allocated=freed=requested=error_calls=realloc_calls=destroys=observed_count=0;
    freed_pointer=0; watched_count=&a.refs;
    unsigned head=test_get_fs_head();
    if (oracle) original_pointer_vector_ensure_spare_4428f0(&g.v, reinterpret_cast<WorkerView**>(0x76543210u));
    else g.v.ensure_spare(reinterpret_cast<WorkerView**>(0x76543210u));
    if (test_get_fs_head()!=head) return 1;
    bool grows=count==capacity;
    unsigned expected_capacity=capacity+capacity/2;
    if (expected_capacity<count+1) expected_capacity=count+1;
    if (g.before!=0xdeadbeefu || g.after!=0x1234abcdu) return 2;
    if (error_calls) return 3;
    if (destroys) return 14;
    if (allocated!=(grows?1u:0u) || freed!=(grows && has_old?1u:0u)) return 4;
    if (grows && (requested!=expected_capacity*4 || (has_old && freed_pointer!=old) || observed_count!=100)) return 5;
    if (!oracle && realloc_calls!=(grows?1u:0u)) return 6;
    if (g.v.begin!=(grows?new_storage:(has_old?old:0))) return 7;
    if (g.v.end!=(grows?new_storage+count:(has_old?old+count:0))) return 8;
    if (g.v.capacity_end!=(grows?new_storage+expected_capacity:(has_old?old+capacity:0))) return 9;
    for (unsigned i=0;i<32;++i) {
        WorkerView* expected=i<count ? ((i%3==0)?reinterpret_cast<WorkerView*>(&a):(i%3==1?0:reinterpret_cast<WorkerView*>(&b))) : reinterpret_cast<WorkerView*>(0x77777777u);
        if (old[i]!=expected) return 10;
        if (grows && i<count && new_storage[i]!=expected) return 11;
        if (grows && i>=count && new_storage[i]!=reinterpret_cast<WorkerView*>(0x55555555u)) return 12;
    }
    if (a.refs!=100 || b.refs!=7 || a.marker!=0x12345678u || b.marker!=0x87654321u || a.tail!=0xabcdef12u || b.tail!=0xabcdef34u || a.offsets!=&offsets || b.offsets!=&offsets || a.table!=&table || b.table!=&table) return 13;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu;
    if (test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 90;
    *reinterpret_cast<void**>(shared_iat+0x4b4)=reinterpret_cast<void*>(&allocate_test);
    *reinterpret_cast<void**>(shared_iat+0x4b0)=reinterpret_cast<void*>(&free_test);
    *reinterpret_cast<uint32_t*>(shared_cookie)=0x1234abcdu;
    for (unsigned cap=0;cap<=24;++cap) for (unsigned count=0;count<=cap;++count) {
        int r=run_case(true,count,cap,false); if (r) return 10+r;
        r=run_case(false,count,cap,false); if (r) return 30+r;
    }
    int r=run_case(true,0,0,true); if(r) return 50+r;
    r=run_case(false,0,0,true); if(r) return 70+r;
    return 0;
}
