#include "impl.hpp"
#include <stdint.h>

extern "C" ResourceBase* __attribute__((thiscall)) original_resource_base_construct(ResourceBase*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

extern "C" {
__attribute__((section(".shared_cookie"),used,aligned(4))) uint32_t cookie = 0xbb40e64e;
__attribute__((section(".shared_globals"),used,aligned(4))) uint8_t globals[0x1f000];
}
static uint32_t fs_storage[8];
static uint32_t table[2];
static uint32_t bitmap[8];
static uint8_t original_object[96] __attribute__((aligned(32)));
static uint8_t recovered_object[96] __attribute__((aligned(32)));
static uint32_t original_bits[8];
static uint32_t recovered_bits[8];
static unsigned failures;

static void fill(uint8_t* p, unsigned n, uint8_t c) { for (unsigned i=0; i<n; ++i) p[i]=c; }
static bool equal(const uint8_t* a, const uint8_t* b, unsigned n) { for (unsigned i=0; i<n; ++i) if (a[i]!=b[i]) return false; return true; }
static uint32_t& global_at(unsigned address) { return *reinterpret_cast<uint32_t*>(globals + address - 0xbf0000u); }
static void run_case(uint32_t delta, uint32_t count, uint32_t displacement, uint32_t seed, uint32_t argument) {
    fill(original_object, sizeof original_object, 0xa5);
    fill(recovered_object, sizeof recovered_object, 0xa5);
    table[0]=0x12345678u;
    table[1]=displacement;
    ResourceBase* a=reinterpret_cast<ResourceBase*>(original_object);
    ResourceBase* b=reinterpret_cast<ResourceBase*>(recovered_object);
    a->vbtable=b->vbtable=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(table));
    for (unsigned i=0; i<8; ++i) bitmap[i]=seed ^ (0x10204081u*i);
    uint32_t addr=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a));
    global_at(0xbfcc0c)=addr-delta;
    global_at(0xc007b0)=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(bitmap));
    global_at(0xc007b4)=count;
    ResourceBase* result=original_resource_base_construct(a,argument);
    if (result!=a || test_get_fs_head()!=fs_storage[0]) ++failures;
    for (unsigned i=0; i<8; ++i) original_bits[i]=bitmap[i];
    for (unsigned i=0; i<8; ++i) bitmap[i]=seed ^ (0x10204081u*i);
    ResourceBitmap context={static_cast<uint32_t>(reinterpret_cast<uintptr_t>(b))-delta, bitmap, count};
    if (resource_base_construct(b,argument,context)!=b) ++failures;
    for (unsigned i=0; i<8; ++i) recovered_bits[i]=bitmap[i];
    if (!equal(original_object,recovered_object,sizeof original_object) ||
        !equal(reinterpret_cast<uint8_t*>(original_bits),reinterpret_cast<uint8_t*>(recovered_bits),sizeof original_bits)) ++failures;
    // Exercise the thiscall member against the same original, using its globals.
    fill(recovered_object, sizeof recovered_object, 0xa5);
    b->vbtable=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(table));
    for (unsigned i=0; i<8; ++i) bitmap[i]=seed ^ (0x10204081u*i);
    global_at(0xbfcc0c)=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(b))-delta;
    if (b->construct(argument)!=b ||
        !equal(original_object,recovered_object,sizeof original_object) ||
        !equal(reinterpret_cast<uint8_t*>(original_bits),reinterpret_cast<uint8_t*>(bitmap),sizeof original_bits)) ++failures;
}
extern "C" int test_main() {
    fs_storage[0]=0xffffffffu;
    if (test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    const uint32_t deltas[]={0,1,31,32, 15*32,16*32,31*32,32*32,0xffffffffu};
    const uint32_t counts[]={0,1,2,3,30,31,32,33,34,62,63,64,65,66,128};
    const uint32_t offsets[]={24,28,36,48,64};
    for (unsigned i=0;i<sizeof deltas/sizeof deltas[0];++i)
        for (unsigned j=0;j<sizeof counts/sizeof counts[0];++j)
            for (unsigned k=0;k<sizeof offsets/sizeof offsets[0];++k)
                run_case(deltas[i],counts[j],offsets[k],(j&1)?0xffffffffu:0u,0xdeadbeefu+i);
    if (failures) { const char s[]="resource constructor differential failure\n"; test_write(s,sizeof s-1); return 1; }
    return 0;
}
