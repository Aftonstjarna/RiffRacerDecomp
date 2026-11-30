#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_viewport_add_content(Viewport*, ViewContent*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
ViewportService* viewport_service;

struct Item {
    ViewContent content;
    uint32_t guard;
    ReferenceBase base;
    uint32_t tail;
};
static const int32_t offsets[] = {0, 8};
static Item items[5];
static unsigned destroys;
static void __attribute__((thiscall)) destroy(ReferenceBase*, unsigned flag) {
    if (flag == 1) ++destroys; else destroys += 1000;
}
static ReferenceDestroy destruction_table[] = {destroy};
static unsigned service_calls, service_observed_count, service_observed_refs;
static bool service_replaces_entry;
static Viewport* service_view;
static void __attribute__((thiscall)) service_callback(ViewportService*) {
    ++service_calls;
    service_observed_count = service_view->content.begin ?
        static_cast<unsigned>(service_view->content.end-service_view->content.begin) : 0;
    service_observed_refs = items[0].base.references;
    if (service_replaces_entry) service_view->content.begin[0] = &items[4].content;
}
static ServiceCall service_table[0x168 / 4 + 1];
static ViewportService service = {service_table};

// Deterministic test allocator. Each run uses distinct static blocks, and the
// callbacks record allocation sizes, old releases, and reference counts observed
// at the exact points where the original performs these operations.
static ViewContent* pool[8][16];
static unsigned allocated, freed, alloc_bytes[8], free_indices[8], alloc_refs[8], free_refs[8];
static void* __attribute__((cdecl)) allocate(unsigned bytes) {
    unsigned i = allocated++;
    if (i >= 8 || bytes > sizeof(pool[0])) return 0;
    alloc_bytes[i] = bytes;
    alloc_refs[i] = items[0].base.references;
    return pool[i];
}
static void __attribute__((cdecl)) deallocate(void* ptr) {
    unsigned index = 99;
    for (unsigned i=0; i<8; ++i) if (ptr == pool[i]) index=i;
    free_indices[freed] = index;
    free_refs[freed++] = items[0].base.references;
}
static void retain_for_grow(ViewContent* p) {
    if (p) {
        ReferenceBase* b = reinterpret_cast<ReferenceBase*>(reinterpret_cast<unsigned char*>(p) + p->virtual_base_offsets[1]);
        ++b->references;
    }
}
static void release_for_grow(ViewContent* p) {
    if (p) {
        ReferenceBase* b = reinterpret_cast<ReferenceBase*>(reinterpret_cast<unsigned char*>(p) + p->virtual_base_offsets[1]);
        if (--b->references == 0) b->vtable[0](b,1);
    }
}
void content_vector_grow(ContentVector& v, unsigned extra) {
    unsigned size = v.begin ? static_cast<unsigned>(v.end-v.begin) : 0;
    unsigned capacity = v.begin ? static_cast<unsigned>(v.capacity_end-v.begin) : 0;
    unsigned desired = capacity + capacity/2;
    if (desired < size + extra) desired = size + extra;
    ViewContent** replacement = static_cast<ViewContent**>(allocate(desired*sizeof(ViewContent*)));
    for (unsigned i=0;i<size;++i) { replacement[i]=v.begin[i]; retain_for_grow(replacement[i]); }
    if (v.begin) {
        for (unsigned i=0;i<size;++i) release_for_grow(v.begin[i]);
        deallocate(v.begin);
    }
    v.begin=replacement; v.end=replacement+size; v.capacity_end=replacement+desired;
}

static Viewport view;
static unsigned char initial_view[sizeof(Viewport)];
static unsigned fs_storage[8];
struct Snapshot {
    unsigned char view_bytes[sizeof(Viewport)];
    int begin_index, end_index, capacity_index;
    int entries[16];
    uint32_t counts[5], guards[5], tails[5];
    unsigned service_calls, service_count, service_refs, allocated, freed, destroys;
    unsigned alloc_bytes[8], free_indices[8], alloc_refs[8], free_refs[8];
};
static int item_index(ViewContent* p) {
    if (!p) return -1;
    for (int i=0;i<5;++i) if (p==&items[i].content) return i;
    return -2;
}
static int pointer_index(ViewContent** p) {
    if (!p) return -1;
    for (int i=0;i<8;++i)
        for (int j=0;j<=16;++j)
            if (p==&pool[i][j]) return i*16+j;
    return -2;
}
static void prepare(unsigned size, unsigned capacity, unsigned flags, unsigned which, bool mutate) {
    unsigned char* raw=reinterpret_cast<unsigned char*>(&view);
    for (unsigned i=0;i<sizeof(view);++i) raw[i]=static_cast<unsigned char>(i*37u+19u);
    for (unsigned i=0;i<5;++i) {
        items[i].content.virtual_base_offsets=offsets; items[i].guard=0xabc00000u+i;
        items[i].base.vtable=destruction_table; items[i].base.references=10+i;
        items[i].tail=0xdef00000u+i;
    }
    for (unsigned i=0;i<8;++i) for (unsigned j=0;j<16;++j) pool[i][j]=0;
    for (unsigned i=0;i<size;++i) pool[0][i]= i==1 && which ? 0 : &items[i].content;
    view.flags=flags;
    view.content.begin=capacity ? pool[0] : 0;
    view.content.end=capacity ? pool[0]+size : 0;
    view.content.capacity_end=capacity ? pool[0]+capacity : 0;
    for (unsigned i=0;i<sizeof(view);++i) initial_view[i]=raw[i];
    allocated=capacity ? 1 : 0; freed=destroys=service_calls=0;
    service_observed_count=service_observed_refs=0;
    for (unsigned i=0;i<8;++i) alloc_bytes[i]=free_indices[i]=alloc_refs[i]=free_refs[i]=0;
    service_view=&view; service_replaces_entry=mutate;
}
static uint32_t displaced_storage[8];
static const int32_t displaced_offsets[2] = {0, 16};
static bool test_displaced() {
    uint32_t counts[2], guards[2], tails[2], callbacks[2];
    for (unsigned pass=0; pass<2; ++pass) {
        prepare(0,1,0,0,false);
        for (unsigned i=0;i<8;++i) displaced_storage[i]=0x81230000u+i;
        ViewContent* object = reinterpret_cast<ViewContent*>(displaced_storage);
        object->virtual_base_offsets=displaced_offsets;
        ReferenceBase* base=reinterpret_cast<ReferenceBase*>(displaced_storage+4);
        base->vtable=destruction_table; base->references=27;
        if (pass==0) view.add_content(object);
        else { original_viewport_add_content(&view,object); if (test_get_fs_head()!=fs_storage[0]) return false; }
        if(view.content.begin[0]!=object || view.content.end!=view.content.begin+1) return false;
        counts[pass]=base->references; guards[pass]=displaced_storage[3];
        tails[pass]=displaced_storage[7]; callbacks[pass]=destroys;
    }
    return counts[0]==28 && counts[0]==counts[1] && guards[0]==0x81230003u && guards[0]==guards[1] && tails[0]==0x81230007u && tails[0]==tails[1] && callbacks[0]==callbacks[1] && callbacks[0]==0;
}
static void capture(Snapshot& s) {
    unsigned char* raw=reinterpret_cast<unsigned char*>(&view);
    for (unsigned i=0;i<sizeof(view);++i) s.view_bytes[i]=raw[i];
    s.begin_index=pointer_index(view.content.begin); s.end_index=pointer_index(view.content.end);
    s.capacity_index=pointer_index(view.content.capacity_end);
    unsigned count=view.content.begin ? static_cast<unsigned>(view.content.end-view.content.begin) : 0;
    for (unsigned i=0;i<16;++i) s.entries[i]=i<count ? item_index(view.content.begin[i]) : -3;
    for (unsigned i=0;i<5;++i) {s.counts[i]=items[i].base.references; s.guards[i]=items[i].guard; s.tails[i]=items[i].tail;}
    s.service_calls=service_calls; s.service_count=service_observed_count; s.service_refs=service_observed_refs;
    s.allocated=allocated; s.freed=freed; s.destroys=destroys;
    for (unsigned i=0;i<8;++i) {s.alloc_bytes[i]=alloc_bytes[i]; s.free_indices[i]=free_indices[i]; s.alloc_refs[i]=alloc_refs[i]; s.free_refs[i]=free_refs[i];}
}
static bool compare(const Snapshot& a,const Snapshot& b) {
    // Pointer-valued vector fields are compared separately in normalized form.
    for (unsigned i=0;i<sizeof(view);++i)
        if ((i<0x1b0 || i>=0x1bc) && (a.view_bytes[i]!=b.view_bytes[i] || a.view_bytes[i]!=initial_view[i])) return false;
    if (a.begin_index!=b.begin_index || a.end_index!=b.end_index || a.capacity_index!=b.capacity_index) return false;
    for(unsigned i=0;i<16;++i) if(a.entries[i]!=b.entries[i]) return false;
    for(unsigned i=0;i<5;++i) if(a.counts[i]!=b.counts[i] || a.guards[i]!=b.guards[i] || a.tails[i]!=b.tails[i]) return false;
    if (a.service_calls!=b.service_calls || a.service_count!=b.service_count || a.service_refs!=b.service_refs || a.allocated!=b.allocated || a.freed!=b.freed || a.destroys!=b.destroys) return false;
    for(unsigned i=0;i<8;++i) if(a.alloc_bytes[i]!=b.alloc_bytes[i] || a.free_indices[i]!=b.free_indices[i] || a.alloc_refs[i]!=b.alloc_refs[i] || a.free_refs[i]!=b.free_refs[i]) return false;
    return true;
}
static Snapshot a,b;
static bool run_case(unsigned size,unsigned capacity,unsigned flags,unsigned which,int input, bool mutate = false, uint32_t initial_refs = 10) {
    prepare(size,capacity,flags,which,mutate);
    items[0].base.references=initial_refs;
    ViewContent* value=input<0 ? 0 : &items[input].content;
    view.add_content(value);
    capture(a);
    prepare(size,capacity,flags,which,mutate);
    items[0].base.references=initial_refs;
    value=input<0 ? 0 : &items[input].content;
    original_viewport_add_content(&view,value);
    if(test_get_fs_head()!=fs_storage[0]) return false;
    capture(b);
    if(!compare(a,b)) return false;
    bool duplicate=false;
    for(unsigned i=0;i<size;++i) if((i==0 && mutate ? 4 : (i==1 && which ? -1 : static_cast<int>(i)))==input) duplicate=true;
    unsigned count=size+(duplicate ? 0 : 1);
    if(b.end_index-b.begin_index!=static_cast<int>(count)) return false;
    if(!duplicate && b.entries[size]!=input) return false;
    for(unsigned i=0;i<5;++i) {
        unsigned expected=(i==0 ? initial_refs : 10+i)+(!duplicate && input==static_cast<int>(i) ? 1 : 0);
        if(b.counts[i]!=expected || b.guards[i]!=0xabc00000u+i || b.tails[i]!=0xdef00000u+i) return false;
    }
    if(b.service_calls != ((flags & 0x1000) ? 1u : 0u)) return false;
    if(b.service_calls && (b.service_count!=size || b.service_refs!=initial_refs)) return false;
    if(b.destroys != (!duplicate && input == 0 && initial_refs == 0xffffffffu ? 1u : 0u)) return false;
    return true;
}
extern "C" int test_main() {
    fs_storage[0]=0x12345678;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    *reinterpret_cast<uint32_t*>(shared_cookie)=0x71bc23d4;
    *reinterpret_cast<ViewportService**>(shared_globals+0x1d408)=&service;
    viewport_service=&service;
    service_table[0x168/4]=service_callback;
    *reinterpret_cast<void**>(shared_iat+0x4b4)=reinterpret_cast<void*>(allocate);
    *reinterpret_cast<void**>(shared_iat+0x4b0)=reinterpret_cast<void*>(deallocate);
    for(unsigned size=0;size<=4;++size) for(unsigned cap=size;cap<=5;++cap)
        for(unsigned flags=0;flags<2;++flags) for(unsigned which=0;which<2;++which)
            for(int value=-1;value<5;++value)
                if(!run_case(size,cap,flags ? 0x1000 : 0x4000,which,value)) return 2;
    if(!run_case(1, 3, 0x1000, 0, 4, true)) return 3;
    if(!run_case(1, 1, 0x1000, 0, 0, true)) return 4;
    if(!run_case(0, 1, 0, 0, 0, false, 0xffffffffu)) return 5;
    if(!test_displaced()) return 6;
    const char message[]="viewport-add-content: original comparisons passed\n";
    test_write(message,sizeof(message)-1);
    return 0;
}
