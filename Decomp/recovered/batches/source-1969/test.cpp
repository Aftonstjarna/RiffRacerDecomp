#include "impl.hpp"
#include <stdint.h>
extern "C" void __attribute__((thiscall)) original_worker_record56_reallocate(WorkerRecord56Vector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned fs_storage[16];
static unsigned char source[56*4+16], allocation[56*5+32];
static unsigned alloc_calls, free_calls, failure_calls, requested;
static void* freed;
static bool return_null;
static WorkerRecord56Vector* current;
static unsigned char *seen_first, *seen_last, *seen_limit;
static void* alloc_callback(uint32_t bytes) {
    ++alloc_calls; requested=bytes;
    return return_null ? 0 : allocation;
}
static void free_callback(void* p) {
    ++free_calls; freed=p;
    seen_first=current->first; seen_last=current->last; seen_limit=current->limit;
}
static void failure_callback() { ++failure_calls; }
extern "C" void* worker_record56_allocate(uint32_t n) { return alloc_callback(n); }
extern "C" void worker_record56_deallocate(void* p) { free_callback(p); }
extern "C" void worker_record56_allocation_failure() { failure_callback(); }
static unsigned fails;
static void check(bool v) { if (!v) ++fails; }
static void reset() {
    for (unsigned i=0;i<sizeof source;++i) source[i]=(unsigned char)(i*37u+9u);
    for (unsigned i=0;i<sizeof allocation;++i) allocation[i]=(unsigned char)(i*19u+0x63u);
    alloc_calls=free_calls=failure_calls=requested=0; freed=0;
    seen_first=seen_last=seen_limit=0; return_null=false;
}
static bool equal(const unsigned char* a,const unsigned char* b,unsigned n) {
    for (unsigned i=0;i<n;++i) if(a[i]!=b[i]) return false;
    return true;
}
struct Wrapped { uint32_t before; WorkerRecord56Vector v; uint32_t after; };
static void run(unsigned count, unsigned capacity, bool old_present, bool null_alloc) {
    reset();
    Wrapped w; w.before=0x1234abcd; w.after=0xfedc9876;
    w.v.first=old_present ? source : 0;
    w.v.last=old_present ? source+count*56 : 0;
    w.v.limit=old_present ? source+4*56 : 0;
    WorkerRecord56Vector before=w.v;
    return_null=null_alloc;
    current=&w.v;
    original_worker_record56_reallocate(&w.v,capacity);
    check(test_get_fs_head()==fs_storage[0]);
    Wrapped expected=w;
    unsigned char expected_alloc[sizeof allocation], expected_source[sizeof source];
    for(unsigned i=0;i<sizeof allocation;++i) expected_alloc[i]=allocation[i];
    for(unsigned i=0;i<sizeof source;++i) expected_source[i]=source[i];
    unsigned ea=alloc_calls, ef=free_calls, ex=failure_calls, er=requested;
    void* ep=freed;
    unsigned char *e1=seen_first,*e2=seen_last,*e3=seen_limit;
    check(w.before==0x1234abcd && w.after==0xfedc9876);
    check(ea == (capacity!=0 && capacity<=0x04924924u));
    check(ex == (capacity>0x04924924u || (capacity!=0 && null_alloc)));
    check(ef == old_present && (!ef || (ep==before.first && e1==before.first && e2==before.last && e3==before.limit)));
    check(w.v.first==(capacity && !null_alloc && capacity<=0x04924924u ? allocation : 0));
    check((uintptr_t)w.v.last==(uintptr_t)w.v.first+count*56u);
    check((uintptr_t)w.v.limit==(uint32_t)((uintptr_t)w.v.first+capacity*56u));
    if(ea) check(er==capacity*56u);
    if(w.v.first) for(unsigned r=0;r<count;++r) {
        for(unsigned i=0;i<54;++i) check(allocation[r*56+i]==source[r*56+i]);
        for(unsigned i=54;i<56;++i) check(allocation[r*56+i]==(unsigned char)((r*56+i)*19u+0x63u));
    }
    reset(); return_null=null_alloc; w.before=0x1234abcd; w.after=0xfedc9876; w.v=before; current=&w.v;
    w.v.reallocate(capacity);
    check(equal((const unsigned char*)&w,(const unsigned char*)&expected,sizeof w));
    check(equal(allocation,expected_alloc,sizeof allocation) && equal(source,expected_source,sizeof source));
    check(alloc_calls==ea && free_calls==ef && failure_calls==ex && requested==er && freed==ep);
    check(seen_first==e1 && seen_last==e2 && seen_limit==e3);
}
extern "C" int test_main() {
    fs_storage[0]=0x12345678;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    *(void**)(shared_iat+0x4b4)=(void*)&alloc_callback;
    *(void**)(shared_iat+0x4b0)=(void*)&free_callback;
    *(void**)(shared_iat+0x164)=(void*)&failure_callback;
    run(0,0,false,false); run(0,0,true,false);
    run(0,1,false,false); run(0,32,true,false);
    run(1,1,true,false); run(3,4,true,false); run(3,2,true,false);
    run(1,0,true,false);
    run(0,1,false,true); run(1,1,true,true);
    run(0,0x04924924u,false,true); run(0,0x04924925u,false,false);
    run(0,0xffffffffu,false,false);
    if(fails) { test_write("record56 comparison failed\n",27); return 2; }
    return 0;
}
