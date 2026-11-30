#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_worker_record12_destroy_one(WorkerRecord12*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void __attribute__((thiscall)) original_resource_handle_remove(void*, int32_t);
static uint32_t fs_storage[8];
__attribute__((section(".shared_cookie"),used,aligned(4))) static uint32_t cookie;
__attribute__((section(".shared_globals"),used,aligned(4))) static uint8_t globals[0x1f000];
static WorkerPool* active_pool;
static int gets, removes;
WorkerPool* worker_record_pool_get() { ++gets; return active_pool; }
void WorkerResourceManager::remove(int32_t handle) {
    ++removes;
    original_resource_handle_remove(this, handle);
}

typedef void (__attribute__((thiscall)) *Destroy)(void*, int);
static int calls, flag_seen;
static void* self_seen;
static WorkerRecord12* callback_record;
static int mutate_handle;
static bool callback_saw_count_zero, callback_saw_handle;
static void __attribute__((thiscall)) on_destroy(void* self, int flag) {
    ++calls; self_seen=self; flag_seen=flag;
    callback_saw_count_zero=*reinterpret_cast<uint32_t*>(static_cast<char*>(self)+4)==0;
    callback_saw_handle=callback_record->handle!= -1;
    if (mutate_handle) callback_record->handle=mutate_handle;
}
static Destroy vtable[] = { on_destroy };
struct Ref { uint32_t marker; const int32_t* offsets; uint32_t padding[5]; Destroy* vt; uint32_t count; uint32_t tail; };
static const int32_t offsets[] = { 0x777, 24 };
static void init_ref(Ref& r, uint32_t count) {
    r.marker=0x1234abcd; r.offsets=offsets;
    for(int i=0;i<5;++i) r.padding[i]=0x55660000u+i;
    r.vt=vtable; r.count=count; r.tail=0x76543210;
}
static int check_ref(const Ref& r, uint32_t count) {
    if(r.marker!=0x1234abcd || r.offsets!=offsets || r.vt!=vtable || r.count!=count || r.tail!=0x76543210) return 0;
    for(int i=0;i<5;++i) if(r.padding[i]!=0x55660000u+(unsigned)i) return 0;
    return 1;
}
struct ManagerFixture {
    WorkerPool pool;
    // Fields through pool+0x34 model handle-removal vector headers.
    uint8_t after_pool[16];
    int16_t map[4];
    int16_t inverse[4];
    uint16_t free_handles[4];
    WorkerPoolEntry entries[4];
    uint32_t arena[4];
};
static void init_fixture(ManagerFixture& f, uint32_t count) {
    uint8_t* p=reinterpret_cast<uint8_t*>(&f);
    for(unsigned i=0;i<sizeof(f);++i) p[i]=0;
    f.pool.unknown0=0x13572468;
    f.pool.handle_to_index=f.map;
    f.pool.entries=f.entries;
    for (int i=0;i<4;++i) f.free_handles[i]=0xaaaa;
    f.map[0]=0; f.map[1]=1; f.map[2]=2; f.map[3]=3;
    f.inverse[0]=0; f.inverse[1]=1; f.inverse[2]=2; f.inverse[3]=3;
    f.entries[0].value=0; f.entries[0].references=count;
    f.entries[1].value=0xabcdef01; f.entries[1].references=9;
    // Manager starts at pool+4: vectors at +0,+c,+18,+24, count +30.
    uint8_t* m=reinterpret_cast<uint8_t*>(&f.pool)+4;
    *reinterpret_cast<int16_t**>(m+4)=f.map+4;
    *reinterpret_cast<int16_t**>(m+8)=f.map+4;
    *reinterpret_cast<int16_t**>(m+12)=f.inverse;
    *reinterpret_cast<int16_t**>(m+16)=f.inverse+4;
    *reinterpret_cast<int16_t**>(m+20)=f.inverse+4;
    *reinterpret_cast<uint16_t**>(m+24)=f.free_handles;
    *reinterpret_cast<uint16_t**>(m+28)=f.free_handles;
    *reinterpret_cast<uint16_t**>(m+32)=f.free_handles+4;
    *reinterpret_cast<WorkerPoolEntry**>(m+40)=f.entries+4;
    *reinterpret_cast<WorkerPoolEntry**>(m+44)=f.entries+4;
    *reinterpret_cast<int16_t*>(m+48)=1;
    f.arena[0]=0x80000001; f.arena[1]=0; f.arena[2]=0x4000bfff;
}
static void install_pool(ManagerFixture& f) {
    active_pool=&f.pool;
    *reinterpret_cast<WorkerPool**>(globals+0x1d3d8)=&f.pool;
    *reinterpret_cast<uint32_t**>(globals+0xcb38)=f.arena;
}
static int same_fixture(const ManagerFixture& a,const ManagerFixture& b) {
    if(a.pool.unknown0!=b.pool.unknown0) return 0;
    for(int i=0;i<4;++i) if(a.map[i]!=i || b.map[i]!=i || a.inverse[i]!=i || b.inverse[i]!=i || a.free_handles[i]!=b.free_handles[i] || a.entries[i].value!=b.entries[i].value || a.entries[i].references!=b.entries[i].references || a.arena[i]!=b.arena[i]) return 0;

    const uint8_t* am=reinterpret_cast<const uint8_t*>(&a.pool)+4;
    const uint8_t* bm=reinterpret_cast<const uint8_t*>(&b.pool)+4;
    if(*reinterpret_cast<const int16_t*>(am+48)!=*reinterpret_cast<const int16_t*>(bm+48)) return 0;
    if(*reinterpret_cast<uint16_t* const*>(am+28)-a.free_handles != *reinterpret_cast<uint16_t* const*>(bm+28)-b.free_handles) return 0;
    if(a.pool.handle_to_index!=a.map || b.pool.handle_to_index!=b.map || a.pool.entries!=a.entries || b.pool.entries!=b.entries) return 0;
    if(*reinterpret_cast<int16_t* const*>(am+4)!=a.map+4 || *reinterpret_cast<int16_t* const*>(bm+4)!=b.map+4 ||
       *reinterpret_cast<int16_t* const*>(am+8)!=a.map+4 || *reinterpret_cast<int16_t* const*>(bm+8)!=b.map+4 ||
       *reinterpret_cast<int16_t* const*>(am+12)!=a.inverse || *reinterpret_cast<int16_t* const*>(bm+12)!=b.inverse ||
       *reinterpret_cast<int16_t* const*>(am+16)!=a.inverse+4 || *reinterpret_cast<int16_t* const*>(bm+16)!=b.inverse+4 ||
       *reinterpret_cast<int16_t* const*>(am+20)!=a.inverse+4 || *reinterpret_cast<int16_t* const*>(bm+20)!=b.inverse+4 ||
       *reinterpret_cast<uint16_t* const*>(am+24)!=a.free_handles || *reinterpret_cast<uint16_t* const*>(bm+24)!=b.free_handles ||
       *reinterpret_cast<uint16_t* const*>(am+32)!=a.free_handles+4 || *reinterpret_cast<uint16_t* const*>(bm+32)!=b.free_handles+4 ||
       *reinterpret_cast<WorkerPoolEntry* const*>(am+40)!=a.entries+4 || *reinterpret_cast<WorkerPoolEntry* const*>(bm+40)!=b.entries+4 ||
       *reinterpret_cast<WorkerPoolEntry* const*>(am+44)!=a.entries+4 || *reinterpret_cast<WorkerPoolEntry* const*>(bm+44)!=b.entries+4) return 0;
    for (int i=8;i<16;++i) if(a.after_pool[i]!=b.after_pool[i]) return 0;
    return 1;
}
static int run_case(int initial_handle, int has_ref, uint32_t ref_count, uint32_t pool_count, int mutation) {
    ManagerFixture a,b; init_fixture(a,pool_count); init_fixture(b,pool_count);
    if (mutation>0) { a.entries[1].value=0; b.entries[1].value=0; a.entries[1].references=1; b.entries[1].references=1; *reinterpret_cast<int16_t*>(reinterpret_cast<char*>(&a.pool)+0x34)=2; *reinterpret_cast<int16_t*>(reinterpret_cast<char*>(&b.pool)+0x34)=2; }
    Ref ra,rb; init_ref(ra,ref_count); init_ref(rb,ref_count);
    WorkerRecord12 x={0xcafebabe,initial_handle,has_ref?&ra:0};
    WorkerRecord12 y={0xcafebabe,initial_handle,has_ref?&rb:0};
    install_pool(a); calls=0; self_seen=0; flag_seen=0; callback_saw_count_zero=false; callback_saw_handle=false; callback_record=&x; mutate_handle=mutation;
    original_worker_record12_destroy_one(&x);
    if(test_get_fs_head()!=fs_storage[0]) return 1;
    int ocalls=calls, oflag=flag_seen; bool oself=self_seen==&ra.vt;
    bool ozero=callback_saw_count_zero, ohandle=callback_saw_handle;
    install_pool(b); calls=0; self_seen=0; flag_seen=0; callback_saw_count_zero=false; callback_saw_handle=false; callback_record=&y; gets=removes=0;
    y.destroy_one();
    if (calls!=ocalls || flag_seen!=oflag || (self_seen==&rb.vt)!=oself || callback_saw_count_zero!=ozero || callback_saw_handle!=ohandle) return 2;
    if (ocalls != (has_ref && ref_count==1 ? 1 : 0) || (ocalls && (!ozero || oflag!=1 || !oself))) return 8;
    if (x.unknown0!=y.unknown0 || x.handle!=y.handle || x.reference!=(has_ref?&ra:0) || y.reference!=(has_ref?&rb:0)) return 3;
    uint32_t expected=has_ref?ref_count-1:ref_count;
    if(!check_ref(ra,expected) || !check_ref(rb,expected)) return 4;
    if (!same_fixture(a,b)) return 5;
    uint32_t processed_count = mutation > 0 ? 1 : pool_count;
    if (gets != (x.handle==-1 && (initial_handle>=0 || mutation>0)?(processed_count==1?2:1):0)) return 6;
    if (removes != ((initial_handle>=0 || mutation>0) && processed_count==1?1:0)) return 7;
    if (initial_handle==0 && !mutation) {
        if (pool_count==1) {
            if (a.entries[0].references!=0 || a.free_handles[0]!=0 || *reinterpret_cast<int16_t*>(reinterpret_cast<char*>(&a.pool)+0x34)!=0) return 9;
        } else if (a.entries[0].references!=pool_count-1) return 9;
    }
    if (mutation>0 && (a.entries[1].references!=0 || a.free_handles[0]!=1 || *reinterpret_cast<int16_t*>(reinterpret_cast<char*>(&a.pool)+0x34)!=1)) return 9;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdf; if(test_install_fs(fs_storage)!=0) return 1;
    cookie=0xbb40e64e;
    const int handles[]={-1,-2,static_cast<int>(0x80000000u),0};
    const uint32_t refs[]={0,1,2,0x80000000u};
    const uint32_t counts[]={0,1,2,0x80000000u};
    for(unsigned h=0;h<4;++h) for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c) for(int present=0;present<2;++present) {
        int e=run_case(handles[h],present,refs[r],counts[c],0); if(e) return 10+e;
    }
    // Destructor callback runs before the handle is fetched.
    int e=run_case(-2,1,1,2,1); if(e) return 30+e;
    return 0;
}
