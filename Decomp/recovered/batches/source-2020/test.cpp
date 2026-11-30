#include "impl.hpp"
#include <stdint.h>
extern "C" void __attribute__((fastcall)) original_worker_record12_range_destroy(WorkerRecord12*, WorkerRecord12*);
extern "C" void __attribute__((thiscall)) original_resource_handle_remove(WorkerResourcePool*, int32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
uint32_t shared_cookie __attribute__((section(".shared_cookie"),used,aligned(4)));

static unsigned gets, removes, calls, flag_seen, callback_index;
static int removed[8], events[8];
static WorkerRecord12* callback_records;
static bool mutate_handle;
static WorkerResourcePool* callback_pool;
static uint32_t callback_pool_count[8];
static WorkerRefBase* seen_base[8];
static WorkerPoolSingleton* active;
WorkerPoolSingleton* worker_resource_pool_get() { ++gets; return active; }
void WorkerResourcePool::remove(int32_t handle) {
    removed[removes++] = handle;
    original_resource_handle_remove(this, handle);
}
static void __attribute__((thiscall)) deleting(WorkerRefBase* base, unsigned flag) {
    flag_seen |= flag;
    seen_base[calls] = base;
    callback_pool_count[calls] = callback_pool->records[callback_pool->handle_to_dense[callback_records[callback_index].handle >= 0 ? callback_records[callback_index].handle : 0]].references;
    events[calls++] = static_cast<int>(base->references);
    if (mutate_handle) callback_records[callback_index].handle = 1;
}
static WorkerRefVtable vtable = {deleting};
struct Object { uint32_t untouched; int32_t* vbtable; uint32_t pad[2]; WorkerRefBase base; uint32_t tail; };
struct Fixture {
    WorkerPoolSingleton singleton;
    uint32_t suffix;
    int16_t map[6], reverse[6], free_list[8];
    WorkerPoolRecord pool_records[6];
    uint32_t arena[4];
    int32_t vbtable[2];
    Object objects[3];
    WorkerRecord12 records[4];
    uint32_t guard;
};
static void init(Fixture& f, int h0, int h1, uint32_t c0, uint32_t c1, uint32_t objcount, bool has_object) {
    unsigned char* b = reinterpret_cast<unsigned char*>(&f);
    for (unsigned i=0; i<sizeof(f); ++i) b[i]=0xa5;
    WorkerResourcePool& p=f.singleton.pool;
    p.handle_to_dense=f.map; p.handle_to_dense_end=f.map+6; p.handle_to_dense_capacity=f.map+6;
    p.dense_to_handle=f.reverse; p.dense_to_handle_end=f.reverse+6; p.dense_to_handle_capacity=f.reverse+6;
    p.free_handles=f.free_list; p.free_handles_end=f.free_list+1; p.free_handles_capacity=f.free_list+8;
    p.records=f.pool_records; p.records_end=f.pool_records+6; p.records_capacity=f.pool_records+6; p.live_count=2;
    for (int i=0; i<6; ++i) { f.map[i]=i; f.reverse[i]=i; f.pool_records[i].name_offset=0; f.pool_records[i].references=0x12340000u+i; }
    for (int i=0; i<8; ++i) f.free_list[i]=100+i;
    f.pool_records[0].references=c0; f.pool_records[1].references=c1;
    for (int i=0; i<4; ++i) f.arena[i]=0;
    f.vbtable[0]=0; f.vbtable[1]=12;
    for (int i=0; i<3; ++i) { f.objects[i].vbtable=f.vbtable; f.objects[i].base.vtable=&vtable; f.objects[i].base.references=objcount; }
    for (int i=0; i<4; ++i) { f.records[i].opaque=0x11223340u+i; f.records[i].handle=-9-i; f.records[i].object=0; }
    f.records[0].handle=h0; f.records[1].handle=h1;
    if (has_object) { f.records[0].object=&f.objects[0]; f.records[1].object=&f.objects[1]; }
    f.guard=0x5748392a;
}
static void globals(Fixture& f) {
    *reinterpret_cast<WorkerPoolSingleton**>(shared_globals+0x1d3d8)=&f.singleton;
    *reinterpret_cast<uint32_t**>(shared_globals+0xcb38)=f.arena;
}
static bool same(const Fixture& a, const Fixture& b) {
    const WorkerResourcePool& x=a.singleton.pool; const WorkerResourcePool& y=b.singleton.pool;
    if (x.handle_to_dense!=a.map || y.handle_to_dense!=b.map || x.handle_to_dense_end!=a.map+6 || y.handle_to_dense_end!=b.map+6 || x.handle_to_dense_capacity!=a.map+6 || y.handle_to_dense_capacity!=b.map+6 ||
        x.dense_to_handle!=a.reverse || y.dense_to_handle!=b.reverse || x.dense_to_handle_end!=a.reverse+6 || y.dense_to_handle_end!=b.reverse+6 || x.dense_to_handle_capacity!=a.reverse+6 || y.dense_to_handle_capacity!=b.reverse+6 ||
        x.free_handles!=a.free_list || y.free_handles!=b.free_list || x.free_handles_end-a.free_list!=y.free_handles_end-b.free_list || x.free_handles_capacity!=a.free_list+8 || y.free_handles_capacity!=b.free_list+8 ||
        x.records!=a.pool_records || y.records!=b.pool_records || x.records_end!=a.pool_records+6 || y.records_end!=b.pool_records+6 || x.records_capacity!=a.pool_records+6 || y.records_capacity!=b.pool_records+6 || x.live_count!=y.live_count || a.suffix!=b.suffix || a.guard!=b.guard) return false;
    for (unsigned i=0;i<4;++i) {
        if (a.singleton.prefix[i]!=b.singleton.prefix[i] || a.arena[i]!=b.arena[i] || a.records[i].opaque!=b.records[i].opaque || a.records[i].handle!=b.records[i].handle || (a.records[i].object==0)!=(b.records[i].object==0)) return false;
        if (a.records[i].object && (a.records[i].object!=&a.objects[i] || b.records[i].object!=&b.objects[i])) return false;
    }
    for (int i=0;i<6;++i) if (a.map[i]!=b.map[i] || a.reverse[i]!=b.reverse[i] || a.pool_records[i].name_offset!=b.pool_records[i].name_offset || a.pool_records[i].references!=b.pool_records[i].references) return false;
    for (int i=0;i<8;++i) if (a.free_list[i]!=b.free_list[i]) return false;
    for (int i=0;i<3;++i) if (a.objects[i].untouched!=b.objects[i].untouched || a.objects[i].pad[0]!=b.objects[i].pad[0] || a.objects[i].pad[1]!=b.objects[i].pad[1] || a.objects[i].base.references!=b.objects[i].base.references || a.objects[i].base.vtable!=b.objects[i].base.vtable || a.objects[i].tail!=b.objects[i].tail || a.objects[i].vbtable!=a.vbtable || b.objects[i].vbtable!=b.vbtable) return false;
    return a.vbtable[0]==b.vbtable[0] && a.vbtable[1]==b.vbtable[1];
}
static bool run(int h0,int h1,uint32_t c0,uint32_t c1,uint32_t oc,bool objects,bool mutate,unsigned length) {
    Fixture a,b; init(a,h0,h1,c0,c1,oc,objects); init(b,h0,h1,c0,c1,oc,objects);
    globals(a); active=&a.singleton; gets=removes=calls=flag_seen=0; callback_records=a.records; callback_pool=&a.singleton.pool; callback_index=0; mutate_handle=mutate;
    worker_record12_range_destroy(a.records,a.records+length);
    unsigned acalls=calls, aflag=flag_seen, aremoves=removes, agets=gets; int first_removed=removed[0]; int ae0=events[0], ae1=events[1]; uint32_t ap0=callback_pool_count[0], ap1=callback_pool_count[1];
    if ((acalls>0 && seen_base[0]!=&a.objects[0].base) || (acalls>1 && seen_base[1]!=&a.objects[1].base) || (acalls && aflag!=1)) return false;
    unsigned expected_removes=(length>0 && (mutate && objects && oc==1 ? h1 : h0)>=0 && (mutate && objects && oc==1 ? c1 : (h0==0?c0:c1))==1) ? 1:0;
    if (length==1 && (aremoves!=expected_removes || (aremoves && first_removed!=(mutate && objects && oc==1 ? 1 : h0)))) return false;
    if (agets != (length==0 ? 0u : (length==1 ? ((mutate && objects && oc==1 ? 1 : h0)>=0 ? 1u+aremoves : 0u) : agets))) return false;
    globals(b); calls=flag_seen=0; callback_records=b.records; callback_pool=&b.singleton.pool;
    original_worker_record12_range_destroy(b.records,b.records+length);
    if (test_get_fs_head()!=0x13572468u || calls!=acalls || flag_seen!=aflag || (calls>0 && (events[0]!=ae0 || callback_pool_count[0]!=ap0 || seen_base[0]!=&b.objects[0].base)) || (calls>1 && (events[1]!=ae1 || callback_pool_count[1]!=ap1 || seen_base[1]!=&b.objects[1].base))) return false;
    if (*reinterpret_cast<WorkerPoolSingleton**>(shared_globals+0x1d3d8)!=&b.singleton || *reinterpret_cast<uint32_t**>(shared_globals+0xcb38)!=b.arena || shared_cookie!=0x31415926u) return false;
    return same(a,b);
}
extern "C" int test_main() {
    uint32_t fs[8]={0x13572468u}; if (test_install_fs(fs)!=0 || test_get_fs_head()!=fs[0]) return 1;
    shared_cookie=0x31415926u;
    const int handles[]={-2147483647-1,-1,0,1}; const uint32_t counts[]={0,1,2,0xffffffffu};
    for (unsigned h=0;h<4;++h) for (unsigned c=0;c<4;++c) for (unsigned o=0;o<4;++o) for (unsigned present=0;present<2;++present)
        if (!run(handles[h],1,counts[c],counts[c],counts[o],present!=0,false,1)) return 2;
    if (!run(0,1,1,2,1,true,true,1)) return 3;
    if (!run(0,1,2,2,1,true,false,2)) return 4;
    if (!run(0,1,1,1,1,true,false,2)) return 5;
    if (!run(0,1,1,1,1,true,false,0)) return 6;
    test_write("worker record range comparisons passed\n",39); return 0;
}
