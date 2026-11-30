#include "impl.hpp"
#include <stddef.h>
extern "C" void __attribute__((thiscall)) original_resource_record_append(ResourceRecordVector*, ResourceRecord* const*);
extern "C" void __attribute__((thiscall)) original_pointer_vector_ensure_spare_4428f0(ResourceRecordVector*, ResourceRecord**);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
static uint32_t fs_storage[8];
static ResourceRecord* new_storage[64];
static unsigned allocated, freed, requested, growth_calls, destroys;
static void* freed_pointer;
extern "C" void* allocate_test(size_t n) {
    ++allocated; requested = (unsigned)n;
    for (unsigned i=0; i<64; ++i) new_storage[i]=reinterpret_cast<ResourceRecord*>(0x55555555u);
    return new_storage;
}
extern "C" void free_test(void* p) { ++freed; freed_pointer=p; }
void resource_record_ensure_spare(ResourceRecordVector& v) {
    ++growth_calls;
    original_pointer_vector_ensure_spare_4428f0(&v, 0);
}
struct OffsetTable { int32_t zero, offset; };
struct RefTable { void (__attribute__((thiscall)) *destroy)(void*, unsigned); };
struct View { OffsetTable* offsets; uint32_t marker; RefTable* table; uint32_t refs; uint32_t tail; };
static void __attribute__((thiscall)) destroy(void*, unsigned) { ++destroys; }
static OffsetTable offsets={0,8};
static RefTable table={destroy};

// mode: external value, external null, internal slot, or end slot (external).
static int run_case(bool oracle, unsigned count, unsigned capacity, unsigned mode, unsigned slot, bool allocated_empty) {
    View a={&offsets,0x12345678u,&table,100,0xabcdef12u};
    View b={&offsets,0x87654321u,&table,7,0xabcdef34u};
    ResourceRecord* old[32];
    for (unsigned i=0; i<32; ++i) old[i]=reinterpret_cast<ResourceRecord*>(0x77777777u);
    for (unsigned i=0; i<count; ++i) old[i]=(i%3==0) ? reinterpret_cast<ResourceRecord*>(&a) : (i%3==1 ? 0 : reinterpret_cast<ResourceRecord*>(&b));
    ResourceRecord* external = mode==1 ? 0 : reinterpret_cast<ResourceRecord*>(&b);
    if (mode==3) old[count]=reinterpret_cast<ResourceRecord*>(&b);
    ResourceRecord* const* source = mode==2 ? old+slot : (mode==3 ? old+count : &external);
    ResourceRecord* selected = *source;
    bool has_old=capacity || allocated_empty;
    struct Guard { uint32_t before; ResourceRecordVector v; uint32_t after; };
    Guard g={0xdeadbeefu,{0,0,0},0x1234abcdu};
    if (has_old) { g.v.begin=old; g.v.end=old+count; g.v.capacity_end=old+capacity; }
    allocated=freed=requested=growth_calls=destroys=0; freed_pointer=0;
    unsigned head=test_get_fs_head();
    if (oracle) original_resource_record_append(&g.v,source); else g.v.append(source);
    if (test_get_fs_head()!=head) return 1;
    bool grows=count==capacity;
    unsigned expected_capacity=capacity+capacity/2;
    if (expected_capacity<count+1) expected_capacity=count+1;
    if (g.before!=0xdeadbeefu || g.after!=0x1234abcdu) return 2;
    if (allocated!=(grows?1u:0u) || freed!=(grows && has_old?1u:0u) || destroys) return 3;
    if (grows && (requested!=expected_capacity*4 || (has_old && freed_pointer!=old))) return 4;
    if (!oracle && growth_calls!=(grows?1u:0u)) return 5;
    ResourceRecord** base=grows?new_storage:old;
    if (g.v.begin!=base || g.v.end!=base+count+1 || g.v.capacity_end!=base+(grows?expected_capacity:capacity)) return 6;
    for (unsigned i=0; i<32; ++i) {
        ResourceRecord* initial=i<count ? ((i%3==0)?reinterpret_cast<ResourceRecord*>(&a):(i%3==1?0:reinterpret_cast<ResourceRecord*>(&b))) : ((mode==3 && i==count)?reinterpret_cast<ResourceRecord*>(&b):reinterpret_cast<ResourceRecord*>(0x77777777u));
        ResourceRecord* expected_old=(!grows && i==count)?selected:initial;
        if (old[i]!=expected_old) return 7;
        if (grows && i<count && new_storage[i]!=initial) return 8;
        if (grows && i==count && new_storage[i]!=selected) return 9;
        if (grows && i>count && new_storage[i]!=reinterpret_cast<ResourceRecord*>(0x55555555u)) return 10;
    }
    if (a.refs!=100u+(selected==reinterpret_cast<ResourceRecord*>(&a)) || b.refs!=7u+(selected==reinterpret_cast<ResourceRecord*>(&b))) return 11;
    if (a.marker!=0x12345678u || b.marker!=0x87654321u || a.tail!=0xabcdef12u || b.tail!=0xabcdef34u || a.offsets!=&offsets || b.offsets!=&offsets || a.table!=&table || b.table!=&table || external!=(mode==1?0:reinterpret_cast<ResourceRecord*>(&b))) return 12;
    return 0;
}
static int null_destination(bool oracle) {
    ResourceRecordVector v={0,0,reinterpret_cast<ResourceRecord**>(4)};
    ResourceRecord* value=reinterpret_cast<ResourceRecord*>(0x12345678u);
    unsigned head=test_get_fs_head();
    growth_calls=0;
    if (oracle) original_resource_record_append(&v,&value); else v.append(&value);
    if (test_get_fs_head()!=head || v.begin!=0 || v.end!=reinterpret_cast<ResourceRecord**>(4) || v.capacity_end!=reinterpret_cast<ResourceRecord**>(4) || value!=reinterpret_cast<ResourceRecord*>(0x12345678u) || growth_calls) return 1;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu;
    if (test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 90;
    *reinterpret_cast<void**>(shared_iat+0x4b4)=reinterpret_cast<void*>(&allocate_test);
    *reinterpret_cast<void**>(shared_iat+0x4b0)=reinterpret_cast<void*>(&free_test);
    *reinterpret_cast<uint32_t*>(shared_cookie)=0x1234abcdu;
    for (unsigned cap=0; cap<=24; ++cap) for (unsigned count=0; count<=cap; ++count) {
        for (unsigned mode=0; mode<4; ++mode) {
            if (mode==2 && !count) continue;
            for (unsigned slot=0; slot<(mode==2?count:1); ++slot) {
                int r=run_case(true,count,cap,mode,slot,false); if (r) return 10+r;
                r=run_case(false,count,cap,mode,slot,false); if (r) return 30+r;
            }
        }
    }
    if (null_destination(true) || null_destination(false)) return 91;
    for (unsigned mode=0; mode<2; ++mode) {
        int r=run_case(true,0,0,mode,0,true); if (r) return 50+r;
        r=run_case(false,0,0,mode,0,true); if (r) return 70+r;
    }
    return 0;
}
