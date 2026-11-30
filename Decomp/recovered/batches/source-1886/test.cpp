#include "impl.hpp"
#include <stdint.h>

extern "C" TreeNode* __attribute__((thiscall)) original_tree_node_construct_narrow_move(Tree*, uint32_t, NarrowString**, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned char allocation[48] __attribute__((aligned(4)));
static unsigned allocated, moves, move_count, bad_alloc_calls;
static void* move_destination;
static const void* move_source;
static void* alloc_callback(uint32_t n) { ++allocated; if (n != 44) return 0; return allocation; }
static void bad_alloc_callback() { ++bad_alloc_calls; }
static void* move_callback(void* d, const void* s, uint32_t n) {
    ++moves; move_count=n; move_destination=d; move_source=s;
    unsigned char* dst=(unsigned char*)d; const unsigned char* src=(const unsigned char*)s;
    if (dst < src) for (uint32_t i=0;i<n;++i) dst[i]=src[i];
    else if (dst > src) for (uint32_t i=n;i!=0;--i) dst[i-1]=src[i-1];
    return d;
}
extern "C" void* tree_node_allocate(uint32_t n) { return alloc_callback(n); }
extern "C" void tree_node_allocation_failure() { bad_alloc_callback(); }
extern "C" void* tree_narrow_memmove(void* d,const void* s,uint32_t n) { return move_callback(d,s,n); }
static void fill(void* p, uint8_t b, unsigned n) { uint8_t* q=(uint8_t*)p; for(unsigned i=0;i<n;++i) q[i]=b; }
static bool equal(const void* a,const void* b,unsigned n) { const uint8_t* x=(const uint8_t*)a; const uint8_t* y=(const uint8_t*)b; for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false; return true; }
static void reset() { fill(allocation,0xa5,sizeof allocation); allocated=moves=move_count=bad_alloc_calls=0; move_destination=0; move_source=0; }
static unsigned failures;
static void check(bool b) { if(!b) ++failures; }
static unsigned fs_storage[8];
static unsigned fs_head=0x12345678;

static void run_case(uint32_t capacity,uint32_t length, bool heap) {
    TreeNode head;
    Tree tree; tree.head=&head;
    NarrowString original, recovered;
    fill(&original,0x6b,sizeof original);
    for (unsigned i=0;i<16;++i) original.storage.small[i]=(char)('a'+i);
    static char heap_chars[40];
    if(heap) original.storage.heap=heap_chars;
    original.length=length; original.capacity=capacity;
    recovered=original;
    NarrowString* src=&original;
    reset();
    TreeNode* result=original_tree_node_construct_narrow_move(&tree,0x11223344,&src,0x55667788);
    check(test_get_fs_head()==fs_head);
    check(result==(TreeNode*)allocation);
    check(src==&original);
    check(allocated==1 && bad_alloc_calls==0);
    unsigned oracle_moves=moves, oracle_count=move_count;
    check(!moves || (move_destination==allocation+16 && move_source==&original));
    uint8_t expected[48]; for(unsigned i=0;i<48;++i) expected[i]=allocation[i];
    NarrowString expected_source=original;
    check(result->left==&head && result->parent==&head && result->right==&head);
    check(result->color==0 && result->is_nil==0 && result->padding[0]==0xa5 && result->padding[1]==0xa5);
    check(result->mapped==0 && allocation[44]==0xa5 && allocation[47]==0xa5);
    check(original.length==0 && original.capacity==15 && original.storage.small[0]==0);
    reset(); src=&recovered;
    result=tree.construct_narrow_move(0xfedcba98,&src,0x76543210);
    check(result==(TreeNode*)allocation && src==&recovered);
    check(allocated==1 && bad_alloc_calls==0);
    check(moves==oracle_moves && (!moves || (move_count==oracle_count && move_destination==allocation+16 && move_source==&recovered)));
    check(equal(allocation,expected,48));
    check(equal(&recovered,&expected_source,sizeof recovered));
    check(test_get_fs_head()==fs_head);
}
extern "C" int test_main() {
    fs_storage[0]=fs_head;
    if(test_install_fs(fs_storage)!=0) return 1;
    if(test_get_fs_head()!=fs_head) return 2;
    *(void**)(shared_iat+0x4b4)=(void*)&alloc_callback;
    *(void**)(shared_iat+0x164)=(void*)&bad_alloc_callback;
    *(void**)(shared_iat+0x4a4)=(void*)&move_callback;
    run_case(15,0,false);
    run_case(15,1,false);
    run_case(15,15,false);
    run_case(0,3,false);
    run_case(15,0xffffffffu,false);
    run_case(16,16,true);
    run_case(64,0,true);
    run_case(0xffffffffu,23,true);
    if(failures) { test_write("tree constructor comparison failed\n",35); return 1; }
    test_write("tree constructor comparisons passed\n",36);
    return 0;
}
