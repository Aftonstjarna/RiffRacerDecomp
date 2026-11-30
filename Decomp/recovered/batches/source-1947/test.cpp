#include "impl.hpp"
#include <stdint.h>
extern "C" void __attribute__((thiscall)) original_worker_record84_reallocate(WorkerRecord84Array*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned fs_storage[8];
static const unsigned fs_head = 0x19572468;
static unsigned char old_buffer[512], new_buffer[512];
struct GuardedArray { uint32_t before; WorkerRecord84Array value; uint32_t after; };
static GuardedArray guarded;
#define array guarded.value
static uint32_t events[16], event_count;
static uint32_t allocate_size, allocate_calls, delete_calls, failure_calls;
static void* delete_arg;
static int return_null;
static unsigned callback_error;
static uintptr_t expected_begin, expected_end, expected_capacity;
static unsigned expected_records;
static void event(unsigned x) { if (event_count < 16) events[event_count++] = x; else ++callback_error; }
static void* allocate_callback(uint32_t n) {
    event(1); ++allocate_calls; allocate_size=n;
    if ((uintptr_t)array.begin != expected_begin || (uintptr_t)array.end != expected_end || (uintptr_t)array.capacity_end != expected_capacity) ++callback_error;
    return return_null ? 0 : new_buffer;
}
static void delete_callback(void* p) {
    event(3); ++delete_calls; delete_arg=p;
    if ((uintptr_t)array.begin != expected_begin || (uintptr_t)array.end != expected_end || (uintptr_t)array.capacity_end != expected_capacity) ++callback_error;
    if (allocate_calls && !return_null && !failure_calls)
        for (unsigned i=0; i<expected_records*84; ++i)
            if (new_buffer[i] != old_buffer[i]) ++callback_error;
}
static void failure_callback() {
    event(2); ++failure_calls;
    if ((uintptr_t)array.begin != expected_begin || (uintptr_t)array.end != expected_end || (uintptr_t)array.capacity_end != expected_capacity) ++callback_error;
}
extern "C" void* worker_record84_allocate(uint32_t n) { return allocate_callback(n); }
extern "C" void worker_record84_deallocate(void* p) { delete_callback(p); }
extern "C" void worker_record84_bad_alloc() { failure_callback(); }
struct Result {
    uintptr_t begin, end, capacity_end, delete_arg;
    uint32_t event_count, events[16], allocate_size, allocate_calls, delete_calls, failure_calls, callback_error;
    unsigned char old_copy[512], new_copy[512];
};
static void reset(unsigned records, bool has_old, int null_result) {
    for (unsigned i=0; i<512; ++i) { old_buffer[i]=(unsigned char)(i*37u+19u); new_buffer[i]=(unsigned char)(i*11u+0x53u); }
    guarded.before=0x1234abcdu; guarded.after=0x9876fedcu;
    array.begin=has_old ? old_buffer : 0;
    array.end=has_old ? old_buffer+84*records : 0;
    array.capacity_end=has_old ? old_buffer+420 : 0;
    expected_begin=(uintptr_t)array.begin; expected_end=(uintptr_t)array.end; expected_capacity=(uintptr_t)array.capacity_end; expected_records=records;
    event_count=allocate_size=allocate_calls=delete_calls=failure_calls=callback_error=0;
    delete_arg=0; return_null=null_result;
    for (unsigned i=0; i<16; ++i) events[i]=0;
}
static void capture(Result& r) {
    r.begin=(uintptr_t)array.begin; r.end=(uintptr_t)array.end; r.capacity_end=(uintptr_t)array.capacity_end;
    r.delete_arg=(uintptr_t)delete_arg; r.event_count=event_count; r.allocate_size=allocate_size;
    r.allocate_calls=allocate_calls; r.delete_calls=delete_calls; r.failure_calls=failure_calls; r.callback_error=callback_error;
    for(unsigned i=0;i<16;++i) r.events[i]=events[i];
    for(unsigned i=0;i<512;++i) { r.old_copy[i]=old_buffer[i]; r.new_copy[i]=new_buffer[i]; }
}
static bool same(const Result& a,const Result& b) {
    if(a.begin!=b.begin || a.end!=b.end || a.capacity_end!=b.capacity_end || a.delete_arg!=b.delete_arg ||
       a.event_count!=b.event_count || a.allocate_size!=b.allocate_size || a.allocate_calls!=b.allocate_calls ||
       a.delete_calls!=b.delete_calls || a.failure_calls!=b.failure_calls || a.callback_error!=b.callback_error) return false;
    for(unsigned i=0;i<16;++i) if(a.events[i]!=b.events[i]) return false;
    for(unsigned i=0;i<512;++i) if(a.old_copy[i]!=b.old_copy[i] || a.new_copy[i]!=b.new_copy[i]) return false;
    return true;
}
static int run(unsigned records, bool has_old, uint32_t capacity, int null_result) {
    Result original, recovered;
    reset(records,has_old,null_result);
    original_worker_record84_reallocate(&array,capacity);
    if(test_get_fs_head()!=fs_head) return 1;
    if (guarded.before != 0x1234abcdu || guarded.after != 0x9876fedcu) return 15;
    capture(original);
    reset(records,has_old,null_result);
    array.reallocate(capacity);
    capture(recovered);
    if(!same(original,recovered) || original.callback_error || guarded.before != 0x1234abcdu || guarded.after != 0x9876fedcu) return 2;
    if(test_get_fs_head()!=fs_head) return 3;
    if(original.allocate_calls != (capacity && capacity<=0x030c30c3u ? 1u : 0u)) return 4;
    if(original.allocate_calls && original.allocate_size!=capacity*84u) return 5;
    if(original.failure_calls != ((capacity>0x030c30c3u || (capacity && null_result)) ? 1u : 0u)) return 6;
    if(original.delete_calls != (has_old ? 1u : 0u)) return 7;
    unsigned event_index=0;
    if(original.allocate_calls && original.events[event_index++]!=1) return 11;
    if(original.failure_calls && original.events[event_index++]!=2) return 12;
    if(has_old && original.events[event_index++]!=3) return 13;
    if(original.event_count!=event_index) return 14;
    if(has_old && original.delete_arg!=(uintptr_t)old_buffer) return 8;
    uintptr_t base=capacity && capacity<=0x030c30c3u && !null_result ? (uintptr_t)new_buffer : 0;
    if(original.begin!=base || original.end!=base+records*84u || original.capacity_end!=base+capacity*84u) return 9;
    for(unsigned i=0;i<512;++i) {
        unsigned char expected=(unsigned char)(i*11u+0x53u);
        if(base && i<records*84u) expected=(unsigned char)(i*37u+19u);
        if(original.new_copy[i]!=expected || original.old_copy[i]!=(unsigned char)(i*37u+19u)) return 10;
    }
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=fs_head;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head) return 1;
    *(void**)(shared_iat+0x4b4)=(void*)&allocate_callback;
    *(void**)(shared_iat+0x4b0)=(void*)&delete_callback;
    *(void**)(shared_iat+0x164)=(void*)&failure_callback;
    if(run(0,false,0,0)) return 2;
    if(run(0,true,0,0)) return 3;
    if(run(0,false,4,0)) return 4;
    if(run(1,true,1,0)) return 12;
    if(run(2,true,2,0)) return 5;
    if(run(2,true,4,0)) return 6;
    if(run(4,true,4,0)) return 7;
    // Returned failure callback is an artificial test of the machine-code path;
    // real std::_Xbad_alloc throws. Empty ranges avoid invalid null writes.
    if(run(1,true,1,1)) return 13;
    if(run(1,true,0,0)) return 14;
    if(run(0,false,1,1)) return 8;
    if(run(0,true,0x030c30c4u,0)) return 9;
    if(run(0,false,0xffffffffu,0)) return 10;
    if(run(0,false,0x030c30c3u,1)) return 11;
    test_write("worker record84 reallocate comparisons passed\n",46);
    return 0;
}
