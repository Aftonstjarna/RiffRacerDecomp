#include "impl.hpp"
extern "C" void original_record20_reallocate(Record20Array*, uint32_t) __attribute__((thiscall));
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
static unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
static unsigned fs_storage[8];
static unsigned char oldbuf[160], newbuf[256], saved[160];
static unsigned alloc_count, delete_count, fail_count, alloc_size, sequence, delete_sequence;
static unsigned char* allocation_result;
static void* freed;
static Record20Array* observed;
static unsigned char* observed_begin;
static unsigned char* observed_end;
static unsigned char* observed_capacity;
static bool callback_fields_ok, callback_copy_ok;
static unsigned expected_copy;
extern "C" void* record20_allocate(uint32_t size) {
    ++alloc_count; ++sequence; alloc_size = size;
    if (observed && (observed->begin!=observed_begin || observed->end!=observed_end || observed->capacity_end!=observed_capacity)) callback_fields_ok=false;
    return allocation_result;
}
extern "C" void record20_deallocate(void* p) {
    ++delete_count; delete_sequence = ++sequence; freed = p;
    if (observed && (observed->begin!=observed_begin || observed->end!=observed_end || observed->capacity_end!=observed_capacity)) callback_fields_ok=false;
    for (unsigned i=0;i<expected_copy*20;++i) if(newbuf[i]!=saved[i]) callback_copy_ok=false;
}
extern "C" void record20_bad_alloc() { ++fail_count; ++sequence; }
static void set_import(unsigned offset, void (*fn)()) {
    *reinterpret_cast<void (**)()>(shared_iat + offset) = fn;
}
static void reset() {
    alloc_count=delete_count=fail_count=alloc_size=sequence=delete_sequence=0;
    freed=0; allocation_result=newbuf; observed=0; expected_copy=0; callback_fields_ok=callback_copy_ok=true;
    for (unsigned i=0;i<160;++i) oldbuf[i]=saved[i]=static_cast<unsigned char>((i*37u)^0x96u);
    for (unsigned i=0;i<256;++i) newbuf[i]=0xa7;
}
static bool unchanged_old() {
    for(unsigned i=0;i<160;++i) if(oldbuf[i]!=saved[i]) return false;
    return true;
}
static bool copied(unsigned count) {
    for(unsigned i=0;i<256;++i) {
        unsigned char wanted = i<count*20 ? saved[i] : 0xa7;
        if(newbuf[i]!=wanted) return false;
    }
    return true;
}
struct Guarded { uint32_t before; Record20Array array; uint32_t after; };
static bool check_case(unsigned count, uint32_t capacity, bool has_old, bool original) {
    reset();
    Guarded g; g.before=0x12345678u; g.after=0x87654321u;
    g.array.begin=has_old ? oldbuf : 0;
    g.array.end=has_old ? oldbuf+20*count : 0;
    g.array.capacity_end=has_old ? oldbuf+140 : 0;
    observed=&g.array; observed_begin=g.array.begin; observed_end=g.array.end; observed_capacity=g.array.capacity_end; expected_copy=capacity ? count : 0;
    if(original) original_record20_reallocate(&g.array,capacity);
    else g.array.reallocate(capacity);
    if(original && test_get_fs_head()!=fs_storage[0]) return false;
    if(g.before!=0x12345678u || g.after!=0x87654321u || !unchanged_old() || !callback_fields_ok || !callback_copy_ok) return false;
    unsigned char* base=capacity ? newbuf : 0;
    if(g.array.begin!=base || reinterpret_cast<uintptr_t>(g.array.end)!=reinterpret_cast<uintptr_t>(base)+20*count ||
       reinterpret_cast<uintptr_t>(g.array.capacity_end)!=reinterpret_cast<uintptr_t>(base)+20*capacity) return false;
    if(alloc_count!=(capacity!=0) || fail_count || delete_count!=has_old ||
       (capacity && alloc_size!=capacity*20) || (has_old && freed!=oldbuf)) return false;
    if(has_old && delete_sequence!=(capacity ? 2u : 1u)) return false;
    return copied(capacity ? count : 0);
}
// Failure callback is controlled to return, allowing observation of the exact
// fall-through; production std::_Xbad_alloc throws. Use an empty range here.
static bool failure_case(uint32_t capacity, bool original, bool has_old) {
    reset(); allocation_result=0;
    Guarded g={0x12345678u,{0,0,0},0x87654321u};
    if(has_old) g.array.begin=g.array.end=g.array.capacity_end=oldbuf;
    observed=&g.array; observed_begin=g.array.begin; observed_end=g.array.end; observed_capacity=g.array.capacity_end;
    if(original) original_record20_reallocate(&g.array,capacity);
    else g.array.reallocate(capacity);
    if(original && test_get_fs_head()!=fs_storage[0]) return false;
    return g.before==0x12345678u && g.after==0x87654321u && !g.array.begin && !g.array.end &&
        reinterpret_cast<uintptr_t>(g.array.capacity_end)==static_cast<uint32_t>(capacity*20u) &&
        alloc_count==(capacity<=0x0cccccccu) && (!alloc_count || alloc_size==capacity*20u) &&
        fail_count==1 && delete_count==has_old && (!has_old || freed==oldbuf) &&
        sequence==alloc_count+1+has_old && callback_fields_ok && unchanged_old() && copied(0);
}
static bool null_destination_case(bool original) {
    reset();
    Guarded g={0x12345678u,{reinterpret_cast<unsigned char*>(1),reinterpret_cast<unsigned char*>(21),reinterpret_cast<unsigned char*>(41)},0x87654321u};
    observed=&g.array; observed_begin=g.array.begin; observed_end=g.array.end; observed_capacity=g.array.capacity_end;
    if(original) original_record20_reallocate(&g.array,0); else g.array.reallocate(0);
    return (!original || test_get_fs_head()==fs_storage[0]) && g.before==0x12345678u && g.after==0x87654321u &&
        !g.array.begin && reinterpret_cast<uintptr_t>(g.array.end)==20 && !g.array.capacity_end &&
        alloc_count==0 && fail_count==0 && delete_count==1 && freed==reinterpret_cast<void*>(1) && callback_fields_ok && copied(0);
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    set_import(0x4b4,reinterpret_cast<void (*)()>(record20_allocate));
    set_import(0x4b0,reinterpret_cast<void (*)()>(record20_deallocate));
    set_import(0x164,reinterpret_cast<void (*)()>(record20_bad_alloc));
    for(unsigned n=0;n<=6;++n) {
        for(unsigned c=n;c<=8;++c) {
            if(!check_case(n,c,true,true)) return 2;
            if(!check_case(n,c,true,false)) return 3;
        }
    }
    for(unsigned c=0;c<=8;++c) {
        if(!check_case(0,c,false,true)) return 4;
        if(!check_case(0,c,false,false)) return 5;
    }
    if(!null_destination_case(true) || !null_destination_case(false)) return 8;
    const uint32_t failures[]={1,0x0cccccccu,0x0ccccccdu,0xffffffffu};
    for(unsigned i=0;i<4;++i) {
        for(unsigned has_old=0;has_old!=2;++has_old) {
            if(!failure_case(failures[i],true,has_old!=0)) return 6;
            if(!failure_case(failures[i],false,has_old!=0)) return 7;
        }
    }
    return 0;
}
