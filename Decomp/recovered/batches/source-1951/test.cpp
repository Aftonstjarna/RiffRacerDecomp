#include "impl.hpp"
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void __attribute__((thiscall)) original_worker_record40_reallocate(WorkerRecord40Vector*, uint32_t);

__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned char oldbuf[256], newbuf[320];
static unsigned char old_snapshot[256], oracle_new[320];
static unsigned allocations, deletes, failures, requested;
static void* deleted_pointer;
static unsigned event_count, events[4];
static bool delete_saw_copy;
static unsigned expected_copy_bytes;
static bool fail_new;
static unsigned fs_storage[4] = {0x12345678,0,0,0};

extern "C" void* worker_record40_allocate(size_t n) {
    ++allocations; requested = (unsigned)n; events[event_count++] = 1;
    return fail_new ? 0 : newbuf + 8;
}
extern "C" void worker_record40_deallocate(void* p) {
    ++deletes; deleted_pointer=p; events[event_count++] = 2;
    delete_saw_copy = true;
    for (unsigned i=0;i<expected_copy_bytes;++i)
        if (newbuf[8+i]!=oldbuf[8+i]) delete_saw_copy=false;
}
extern "C" void worker_record40_bad_alloc() {
    ++failures; events[event_count++] = 3;
}
static void set_import(unsigned off, void (*p)()) {
    *reinterpret_cast<void (**)()>(shared_iat+off) = p;
}
static void reset() {
    allocations=deletes=failures=requested=event_count=0; deleted_pointer=0; fail_new=false; delete_saw_copy=false; expected_copy_bytes=0;
    for(unsigned i=0;i<256;++i) oldbuf[i]=(unsigned char)(i*37+11);
    for(unsigned i=0;i<320;++i) newbuf[i]=(unsigned char)(i*19+7);
}
struct Guarded { uint32_t before; WorkerRecord40Vector v; uint32_t after; };
static int trial(unsigned count, uint32_t capacity, bool have_old, bool alloc_fails) {
    reset(); fail_new=alloc_fails; expected_copy_bytes=(!alloc_fails && capacity && capacity<=0x06666666u) ? count*40 : 0;
    Guarded v={0x12345678, {have_old?oldbuf+8:0, have_old?oldbuf+8+40*count:0, have_old?oldbuf+248:0}, 0x87654321};
    original_worker_record40_reallocate(&v.v,capacity);
    if(test_get_fs_head()!=fs_storage[0]) return 1;
    unsigned a=allocations,d=deletes,f=failures,req=requested, ec=event_count;
    void* del=deleted_pointer; bool copied_before_delete=delete_saw_copy; unsigned ev[4]; for(unsigned i=0;i<4;++i) ev[i]=events[i];
    uintptr_t first=(uintptr_t)v.v.first,last=(uintptr_t)v.v.last,limit=(uintptr_t)v.v.limit;
    if(v.before!=0x12345678 || v.after!=0x87654321) return 2;
    for(unsigned i=0;i<256;++i) old_snapshot[i]=oldbuf[i];
    for(unsigned i=0;i<320;++i) oracle_new[i]=newbuf[i];
    reset(); fail_new=alloc_fails; expected_copy_bytes=(!alloc_fails && capacity && capacity<=0x06666666u) ? count*40 : 0;
    Guarded w={0x12345678, {have_old?oldbuf+8:0, have_old?oldbuf+8+40*count:0, have_old?oldbuf+248:0}, 0x87654321};
    w.v.reallocate(capacity);
    if(w.before!=v.before || w.after!=v.after || (uintptr_t)w.v.first!=first || (uintptr_t)w.v.last!=last || (uintptr_t)w.v.limit!=limit) return 3;
    if(a!=allocations || d!=deletes || f!=failures || req!=requested || ec!=event_count || del!=deleted_pointer || copied_before_delete!=delete_saw_copy) return 4;
    for(unsigned i=0;i<ec;++i) if(ev[i]!=events[i]) return 5;
    for(unsigned i=0;i<256;++i) if(old_snapshot[i]!=oldbuf[i]) return 6;
    for(unsigned i=0;i<320;++i) if(oracle_new[i]!=newbuf[i]) return 7;
    if(a!=(capacity!=0 && capacity<=0x06666666u) || d!=have_old || f!=(capacity>0x06666666u || (capacity && alloc_fails))) return 8;
    if(a && req!=capacity*40u) return 9;
    if(d && (del!=oldbuf+8 || !delete_saw_copy)) return 10;
    if(!alloc_fails && capacity && capacity<=0x06666666u) {
        if(first!=(uintptr_t)(newbuf+8) || last!=first+count*40 || limit!=first+capacity*40) return 11;
        for(unsigned i=0;i<count*40;++i) if(newbuf[8+i]!=oldbuf[8+i]) return 12;
        for(unsigned i=0;i<8;++i) if(newbuf[i]!=(unsigned char)(i*19+7)) return 13;
        for(unsigned i=8+count*40;i<320;++i) if(newbuf[i]!=(unsigned char)(i*19+7)) return 14;
    }
    return 0;
}
extern "C" int test_main() {
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    set_import(0x4b4,reinterpret_cast<void(*)()>(worker_record40_allocate));
    set_import(0x4b0,reinterpret_cast<void(*)()>(worker_record40_deallocate));
    set_import(0x164,worker_record40_bad_alloc);
    const struct Case { unsigned count; uint32_t cap; bool old; bool fail; } cases[]={
        {0,0,false,false}, {0,0,true,false}, {0,1,false,false}, {0,3,true,false},
        {1,1,true,false}, {3,5,true,false}, {4,4,true,false}, {1,0,true,false},
        {0,1,false,true}, {0,1,true,true}, {1,1,true,true},
        {0,0x06666666u,false,true}, {0,0x06666667u,false,false}, {0,0xffffffffu,true,false}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        int result=trial(cases[i].count,cases[i].cap,cases[i].old,cases[i].fail);
        if(result) return 10+i*16+result;
    }
    return 0;
}
