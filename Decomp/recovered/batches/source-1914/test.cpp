#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>

extern "C" void __attribute__((thiscall)) original_ui_visual_handle_update_1c(UiVisual*, const ResourceHandle*);
extern "C" void __attribute__((thiscall)) original_resource_handle_remove(ResourcePool*, int32_t);
extern "C" void original_pool32_chain_set_bitmap(UiVisual*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" {
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));
}
extern "C" void* memset(void* p, int c, size_t n) { unsigned char* d=(unsigned char*)p; for(size_t i=0;i<n;++i)d[i]=(unsigned char)c; return p; }
extern "C" void* memcpy(void* p, const void* q, size_t n) { unsigned char* d=(unsigned char*)p; const unsigned char* s=(const unsigned char*)q; for(size_t i=0;i<n;++i)d[i]=s[i]; return p; }

static ResourceSingleton* active;
static unsigned gets, removes, marks;
static int32_t removed;
ResourceSingleton* ui_resource_manager_get() { ++gets; return active; }
void ResourcePool::remove(int32_t h) { ++removes; removed=h; original_resource_handle_remove(this,h); }
void ui_visual_mark_chain(UiVisual* o) { ++marks; original_pool32_chain_set_bitmap(o); }

struct Fixture {
    ResourceSingleton singleton;
    int16_t map[6], reverse[6], free_list[8];
    ResourceRecord records[6];
    uint32_t arena[4];
    UiVisual nodes[3];
    ResourceHandle source;
    uint32_t bitmap[4], guard;
};
static Fixture a,b;
static unsigned char globals_snapshot[sizeof(shared_globals)];
static void global32(unsigned off, uintptr_t v) { *reinterpret_cast<uint32_t*>(shared_globals+off)=static_cast<uint32_t>(v); }
static void init(Fixture& f, int32_t old, int32_t next, uint32_t c0, uint32_t c1, bool chain) {
    memset(&f,0xa5,sizeof(f));
    ResourcePool& p=f.singleton.pool;
    p.handle_to_dense=f.map; p.handle_to_dense_end=p.handle_to_dense_capacity=f.map+6;
    p.dense_to_handle=f.reverse; p.dense_to_handle_end=p.dense_to_handle_capacity=f.reverse+6;
    p.free_handles=f.free_list; p.free_handles_end=f.free_list+1; p.free_handles_capacity=f.free_list+8;
    p.records=f.records; p.records_end=p.records_capacity=f.records+6; p.live_count=2;
    for(int i=0;i<6;++i) { f.map[i]=i; f.reverse[i]=i; f.records[i].name_offset=0; f.records[i].references=0x12340000u+i; }
    for(int i=0;i<8;++i) f.free_list[i]=100+i;
    f.records[0].references=c0; f.records[1].references=c1;
    for(int i=0;i<4;++i) f.arena[i]=0;
    for(int i=0;i<3;++i) { f.nodes[i].next=0; f.nodes[i].handle=0x12345678; }
    if(chain) { f.nodes[0].next=&f.nodes[1]; f.nodes[1].next=&f.nodes[2]; }
    f.nodes[0].handle=old; f.source.value=next;
    for(int i=0;i<4;++i) f.bitmap[i]=0xa5550000u+i;
    f.guard=0x5748392au;
}
static void globals(Fixture& f, unsigned bitcount) {
    global32(0x1d3f0,reinterpret_cast<uintptr_t>(&f.singleton));
    global32(0xcb38,reinterpret_cast<uintptr_t>(f.arena));
    global32(0xcc0c,reinterpret_cast<uintptr_t>(&f.nodes[0]));
    global32(0x107b0,reinterpret_cast<uintptr_t>(f.bitmap));
    global32(0x107b4,bitcount);
}
static bool same_bytes(const void* av,const void* bv,unsigned n) {
    const unsigned char* x=(const unsigned char*)av; const unsigned char* y=(const unsigned char*)bv;
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
static bool equal(const Fixture& x,const Fixture& y) {
    const ResourcePool& p=x.singleton.pool; const ResourcePool& q=y.singleton.pool;
    if(p.handle_to_dense!=x.map || q.handle_to_dense!=y.map || p.handle_to_dense_end!=x.map+6 || q.handle_to_dense_end!=y.map+6 || p.handle_to_dense_capacity!=x.map+6 || q.handle_to_dense_capacity!=y.map+6 ||
       p.dense_to_handle!=x.reverse || q.dense_to_handle!=y.reverse || p.dense_to_handle_end!=x.reverse+6 || q.dense_to_handle_end!=y.reverse+6 || p.dense_to_handle_capacity!=x.reverse+6 || q.dense_to_handle_capacity!=y.reverse+6 ||
       p.free_handles!=x.free_list || q.free_handles!=y.free_list || p.free_handles_end-x.free_list!=q.free_handles_end-y.free_list || p.free_handles_capacity!=x.free_list+8 || q.free_handles_capacity!=y.free_list+8 ||
       p.records-x.records!=q.records-y.records || (p.records!=x.records && p.records!=x.records+1) || p.records_end!=x.records+6 || q.records_end!=y.records+6 || p.records_capacity!=x.records+6 || q.records_capacity!=y.records+6 || p.live_count!=q.live_count) return false;
    if(!same_bytes(x.singleton.prefix,y.singleton.prefix,4) || !same_bytes((const char*)&p+50,(const char*)&q+50,sizeof(p)-50) ||
       !same_bytes(x.map,y.map,sizeof(x.map)) || !same_bytes(x.reverse,y.reverse,sizeof(x.reverse)) || !same_bytes(x.free_list,y.free_list,sizeof(x.free_list)) ||
       !same_bytes(x.records,y.records,sizeof(x.records)) || !same_bytes(x.arena,y.arena,sizeof(x.arena)) || !same_bytes(x.bitmap,y.bitmap,sizeof(x.bitmap)) || x.source.value!=y.source.value || x.guard!=y.guard) return false;
    for(int i=0;i<3;++i) {
        if(!same_bytes(x.nodes[i].unknown_00,y.nodes[i].unknown_00,12) || !same_bytes(x.nodes[i].unknown_10,y.nodes[i].unknown_10,12) || x.nodes[i].handle!=y.nodes[i].handle || !same_bytes(x.nodes[i].unknown_20,y.nodes[i].unknown_20,sizeof(x.nodes[i].unknown_20)) || x.nodes[i].dirty_flags!=y.nodes[i].dirty_flags) return false;
        if((x.nodes[i].next==0)!=(y.nodes[i].next==0)) return false;
        if(x.nodes[i].next && (x.nodes[i].next-x.nodes)!=(y.nodes[i].next-y.nodes)) return false;
    }
    return true;
}
static bool run(int32_t old,int32_t next,uint32_t c0,uint32_t c1,bool self,bool chain,unsigned bitcount,bool signed_map=false) {
    init(a,old,next,c0,c1,chain); init(b,old,next,c0,c1,chain);
    if(signed_map) { a.map[0]=b.map[0]=-1; a.singleton.pool.records=a.records+1; b.singleton.pool.records=b.records+1; }
    globals(a,bitcount); active=&a.singleton; gets=removes=marks=0; removed=-999;
    const ResourceHandle* source_a=self ? reinterpret_cast<const ResourceHandle*>(&a.nodes[0].handle) : &a.source;
    a.nodes[0].set_handle(*source_a);
    unsigned expected_gets = old==(self?old:next) ? 0u : (old>=0 ? ((old==0?c0:c1)==1 ? 2u:1u):0u) + (next>=0?1u:0u);
    unsigned expected_removes=old!=(self?old:next) && old>=0 && (old==0?c0:c1)==1 ? 1u:0u;
    if(gets!=expected_gets || removes!=expected_removes || marks!=1 || (removes && removed!=old) || test_get_fs_head()!=0x13572468u) return false;
    globals(b,bitcount);
    memcpy(globals_snapshot,shared_globals,sizeof(shared_globals));
    const ResourceHandle* source_b=self ? reinterpret_cast<const ResourceHandle*>(&b.nodes[0].handle) : &b.source;
    original_ui_visual_handle_update_1c(&b.nodes[0],source_b);
    if(test_get_fs_head()!=0x13572468u || shared_cookie!=0x31415926u || !same_bytes(shared_globals,globals_snapshot,sizeof(shared_globals))) return false;
    if(*reinterpret_cast<uint32_t*>(shared_globals+0x1d3f0)!=reinterpret_cast<uintptr_t>(&b.singleton) || *reinterpret_cast<uint32_t*>(shared_globals+0xcb38)!=reinterpret_cast<uintptr_t>(b.arena) || *reinterpret_cast<uint32_t*>(shared_globals+0xcc0c)!=reinterpret_cast<uintptr_t>(&b.nodes[0]) || *reinterpret_cast<uint32_t*>(shared_globals+0x107b0)!=reinterpret_cast<uintptr_t>(b.bitmap) || *reinterpret_cast<uint32_t*>(shared_globals+0x107b4)!=bitcount) return false;
    unsigned expected0=0xa5550000u;
    if(bitcount>0) expected0|=1u;
    if(chain && bitcount>22) expected0|=1u<<22;
    if(a.bitmap[0]!=expected0 || b.bitmap[0]!=expected0 || a.bitmap[1]!=(0xa5550001u | ((chain && bitcount>46)?(1u<<14):0)) || a.bitmap[2]!=0xa5550002u || a.bitmap[3]!=0xa5550003u) return false;
    return equal(a,b);
}
extern "C" int test_main() {
    uint32_t fs[8]={0x13572468u};
    if(test_install_fs(fs)!=0 || test_get_fs_head()!=fs[0]) return 1;
    shared_cookie=0x31415926u;
    const int32_t cases[][2]={{-1,-2},{(-2147483647-1),-1},{-1,0},{-1,1},{0,-1},{1,-1},{0,1},{1,0},{0,0},{1,1}};
    const uint32_t counts[]={0,1,2,0xffffffffu};
    for(unsigned c=0;c<10;++c) for(unsigned i=0;i<4;++i) for(unsigned j=0;j<4;++j)
        for(unsigned mode=0;mode<3;++mode)
            if(!run(cases[c][0],cases[c][1],counts[i],counts[j],false,mode!=0,mode==2?2:128)) return 2;
    if(!run(0,1,1,2,true,true,128) || !run(-1,0,1,2,true,false,0)) return 3;
    if(!run(0,-1,2,3,false,true,128,true) || !run(-1,0,2,3,false,true,128,true)) return 4;
    const unsigned boundaries[]={0,1,22,23,46,47,48,128};
    for(unsigned i=0;i<8;++i) if(!run(-1,-1,1,1,false,true,boundaries[i])) return 5;
    const char msg[]="ui-visual-handle-update-1c: comparisons passed\n"; test_write(msg,sizeof(msg)-1);
    return 0;
}
