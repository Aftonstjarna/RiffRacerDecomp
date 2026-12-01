#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_graphics_pointer_vector_allocate(GraphicsSlot16Vector*, uint32_t);
// The accepted target contains the second entry at offset 0x80.
typedef void (__attribute__((thiscall)) *OriginalRecordAllocate)(GraphicsRecord68Vector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
static unsigned char arena[2048];
static unsigned char snapshot[2048];
static unsigned char* allocation;
static unsigned calls_new, calls_delete, calls_failure, requested;
static void* deleted;
static unsigned fs_storage[8];

extern "C" void* graphics_vector_new(uint32_t n) { ++calls_new; requested=n; return allocation; }
extern "C" void graphics_vector_delete(void* p) { ++calls_delete; deleted=p; }
extern "C" void graphics_vector_allocation_failure() { ++calls_failure; }
static void setup() {
    calls_new=calls_delete=calls_failure=requested=0; deleted=0;
    for (unsigned i=0;i<sizeof(arena);++i) arena[i]=static_cast<unsigned char>((i*37u+91u)^(i>>3));
}
static void install() {
    *reinterpret_cast<void**>(shared_iat+0x4b4)=reinterpret_cast<void*>(&graphics_vector_new);
    *reinterpret_cast<void**>(shared_iat+0x4b0)=reinterpret_cast<void*>(&graphics_vector_delete);
    *reinterpret_cast<void**>(shared_iat+0x164)=reinterpret_cast<void*>(&graphics_vector_allocation_failure);
}
static unsigned offset(const unsigned char* p) { return static_cast<unsigned>(reinterpret_cast<uintptr_t>(p)); }
static int run(unsigned stride, unsigned count, int old_offset, unsigned used, int destination_offset, bool return_null) {
    setup();
    unsigned char* old = old_offset < 0 ? 0 : arena + old_offset;
    allocation = return_null ? 0 : (destination_offset < 0 ? 0 : arena + destination_offset);
    struct State { unsigned guard1; unsigned char* begin; unsigned char* end; unsigned char* capacity; unsigned guard2; } a;
    a.guard1=0x13ab9876; a.begin=old; a.end=old ? old+used*stride : 0; a.capacity=old ? old+900 : 0; a.guard2=0xfedc5432;
    if (stride==16) original_graphics_pointer_vector_allocate(reinterpret_cast<GraphicsSlot16Vector*>(&a.begin),count);
    else reinterpret_cast<OriginalRecordAllocate>(reinterpret_cast<uintptr_t>(&original_graphics_pointer_vector_allocate) + 0x80)(reinterpret_cast<GraphicsRecord68Vector*>(&a.begin),count);
    if (test_get_fs_head()!=fs_storage[0]) return 1;
    for(unsigned i=0;i<sizeof(arena);++i) snapshot[i]=arena[i];
    const unsigned a_begin=offset(a.begin), a_end=offset(a.end), a_capacity=offset(a.capacity);
    const unsigned a_new=calls_new, a_delete=calls_delete, a_failure=calls_failure, a_req=requested;
    void* a_deleted=deleted;
    if (a.guard1!=0x13ab9876 || a.guard2!=0xfedc5432) return 2;
    setup();
    struct State b;
    b.guard1=0x13ab9876; b.begin=old; b.end=old ? old+used*stride : 0; b.capacity=old ? old+900 : 0; b.guard2=0xfedc5432;
    if (stride==16) reinterpret_cast<GraphicsSlot16Vector*>(&b.begin)->allocate(count);
    else reinterpret_cast<GraphicsRecord68Vector*>(&b.begin)->allocate(count);
    if (a_begin!=offset(b.begin)||a_end!=offset(b.end)||a_capacity!=offset(b.capacity)||b.guard1!=0x13ab9876||b.guard2!=0xfedc5432) return 3;
    if (a_new!=calls_new||a_delete!=calls_delete||a_failure!=calls_failure||a_req!=requested||a_deleted!=deleted) return 4;
    for(unsigned i=0;i<sizeof(arena);++i) if(snapshot[i]!=arena[i]) return 5;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x12345678;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 10;
    install();
    const unsigned strides[2]={16,68};
    for(unsigned s=0;s<2;++s) {
        unsigned stride=strides[s];
        for(unsigned used=0;used<=3;++used) for(unsigned count=1;count<=5;++count) {
            int r=run(stride,count,256,used,1100,false); if(r) return 20+r;
            // Positive/negative, byte-unaligned, equal and inter-record overlap.
            for(int delta=-72;delta<=72;++delta) { r=run(stride,count,512,used,512+delta,false); if(r) return 30+r; }
        }
        int r=run(stride,0,-1,0,-1,true); if(r) return 40+r;
        r=run(stride,3,-1,0,1100,false); if(r) return 50+r;
        // No records avoids invalid dereferences when a controlled failure returns.
        r=run(stride,1,-1,0,-1,true); if(r) return 60+r;
        r=run(stride,s?0x03c3c3c4u:0x10000000u,-1,0,-1,true); if(r) return 70+r;
        r=run(stride,s?0x03c3c3c3u:0x0fffffffu,-1,0,1100,false); if(r) return 80+r;
        r=run(stride,0,256,1,-1,true); if(r) return 90+r;
    }
    return 0;
}
