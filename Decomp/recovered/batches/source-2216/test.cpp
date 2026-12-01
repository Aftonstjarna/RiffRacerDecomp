#include "impl.hpp"
#include <stddef.h>

extern "C" void RIFF_THISCALL original_worker_view_release(WorkerView*);
extern "C" void RIFF_THISCALL original_worker_slot_remove(WorkerViewResource*, WorkerReference*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The implementation intentionally delegates the independently recovered
// removal operation. Bind its portable test adapter to the accepted original.
static void record_detach(WorkerViewResource*, WorkerReference*);
void WorkerViewResource::remove_slot(WorkerReference* slot) {
    record_detach(this, slot);
    original_worker_slot_remove(this, slot);
}

__attribute__((section(".shared_cookie"),used,aligned(4))) unsigned cookie;
__attribute__((section(".shared_globals"),used,aligned(4))) unsigned char globals[0x1f000];

struct RefObject {
    const int32_t* offsets;
    unsigned marker;
    WorkerDelete* vtable;
    uint32_t count;
    unsigned tag;
};
struct Resource {
    const int32_t* offsets;
    unsigned char body[0x180 - 4];
    uint32_t flags;
    unsigned char tail[0x1b0 - 0x184];
    WorkerReference** begin;
    WorkerReference** end;
    WorkerReference** capacity;
    WorkerDelete* vtable;
    uint32_t count;
    unsigned tag;
};
static int32_t ref_offsets[2] = {0, 8};
static int32_t resource_offsets[2] = {0, 0x1bc};
typedef char check_view_resource[(offsetof(WorkerView, resource)==0x14) ? 1 : -1];
typedef char check_view_slots[(offsetof(WorkerView, slots)==0x18) ? 1 : -1];
typedef char check_resource_flags[(offsetof(Resource, flags)==0x180) ? 1 : -1];
typedef char check_resource_begin[(offsetof(Resource, begin)==0x1b0) ? 1 : -1];
typedef char check_resource_vbase[(offsetof(Resource, vtable)==0x1bc) ? 1 : -1];
static unsigned deletes[16], delete_count;
static WorkerView* active_view;
static WorkerReference* expected_resource;
static unsigned view_seen, detach_count, detached_ids[4];
static WorkerViewResource* detach_resources[4];
static void RIFF_THISCALL deleted(void* adjusted, unsigned flags) {
    unsigned* tag = reinterpret_cast<unsigned*>(static_cast<char*>(adjusted) + 8);
    deletes[delete_count++] = (*tag << 8) | flags;
    if (active_view && reinterpret_cast<WorkerReference*>(active_view->resource) == expected_resource)
        ++view_seen;
}
static WorkerDelete delete_vtable[1] = {deleted};
static unsigned fs_backing[8];

struct Fixture {
    WorkerView view;
    Resource resource;
    RefObject objects[5];
    WorkerReference* entries[10];
    unsigned guard;
};
static Fixture fixture;
struct Result {
    unsigned view_unknown[5], slots[4], resource_is_null, flags, tag, offsets_ok, resource_offsets_ok, vtables_ok;
    unsigned count[6], entries[10], size, capacity, marker[5];
    unsigned calls[16], calls_count, seen;
    unsigned resource_body[0x180-4], resource_tail[0x1b0-0x184];
    unsigned object_tags[5], resource_tag;
};
static unsigned id(WorkerReference* p) {
    if (!p) return 0;
    for (unsigned i=0; i<5; ++i)
        if (p == reinterpret_cast<WorkerReference*>(&fixture.objects[i])) return i+1;
    return 99;
}
static void record_detach(WorkerViewResource* resource, WorkerReference* slot) {
    if (detach_count < 4) {
        detach_resources[detach_count]=resource;
        detached_ids[detach_count]=id(slot);
    }
    ++detach_count;
}
static void init(unsigned scenario) {
    Fixture& f=fixture;
    for (unsigned i=0; i<5; ++i) {
        f.view.unknown[i]=0x12200000u+i;
        f.objects[i].offsets=ref_offsets;
        f.objects[i].marker=0x33000000u+i;
        f.objects[i].vtable=delete_vtable;
        f.objects[i].count=20;
        f.objects[i].tag=i+1;
    }
    for (unsigned i=0; i<sizeof(f.resource.body); ++i) f.resource.body[i]=(unsigned char)(i*7+3);
    for (unsigned i=0; i<sizeof(f.resource.tail); ++i) f.resource.tail[i]=(unsigned char)(i*11+1);
    f.resource.offsets=resource_offsets;
    f.resource.flags=0;
    f.resource.begin=f.entries;
    f.resource.end=f.entries;
    f.resource.capacity=f.entries+10;
    f.resource.vtable=delete_vtable;
    f.resource.count=2;
    f.resource.tag=9;
    f.guard=0xfeeefeee;
    for (unsigned i=0; i<10; ++i) f.entries[i]=0;
    for (unsigned i=0; i<4; ++i) f.view.slots[i]=0;
    f.view.resource=reinterpret_cast<WorkerViewResource*>(&f.resource);
    delete_count=0; view_seen=0; detach_count=0;
    active_view=&f.view;
    expected_resource=reinterpret_cast<WorkerReference*>(&f.resource);
    if (scenario==0) f.view.resource=0;
    if (scenario==1) f.resource.count=1;
    if (scenario>=2 && scenario<=7) {
        const unsigned layouts[][7] = {
            {1,2,3,4,5,0,0},
            {1,1,1,2,1,3,0},
            {1,2,1,3,1,1,0},
            {1,0,2,0,3,0,0},
            {5,4,3,2,1,0,0},
            {1,2,3,4,5,0,0}
        };
        unsigned row=scenario-2;
        unsigned n= scenario==5 ? 5 : (scenario==3 || scenario==4 ? 6 : 5);
        for (unsigned i=0; i<n; ++i) {
            unsigned x=layouts[row][i];
            if (x) f.entries[i]=reinterpret_cast<WorkerReference*>(&f.objects[x-1]);
        }
        f.resource.end=f.entries+n;
        if (scenario==2 || scenario==3 || scenario==4 || scenario==5) {
            f.view.slots[0]=reinterpret_cast<WorkerReference*>(&f.objects[0]);
            f.view.slots[1]=reinterpret_cast<WorkerReference*>(&f.objects[2]);
            f.view.slots[2]=reinterpret_cast<WorkerReference*>(&f.objects[0]);
            f.view.slots[3]=reinterpret_cast<WorkerReference*>(&f.objects[4]);
        } else if (scenario==6) {
            f.view.slots[0]=reinterpret_cast<WorkerReference*>(&f.objects[0]);
            f.objects[0].count=1;
            f.resource.count=1;
        } else {
            // No matches: nonempty slots exercise scanning without mutations.
            f.view.slots[0]=reinterpret_cast<WorkerReference*>(&f.objects[4]);
            f.entries[4]=reinterpret_cast<WorkerReference*>(&f.objects[3]);
        }
    }
    if (scenario==8) {
        f.resource.count=0;
        f.view.slots[1]=reinterpret_cast<WorkerReference*>(&f.objects[0]);
        f.view.slots[3]=reinterpret_cast<WorkerReference*>(&f.objects[2]);
    }
    if (scenario==9) {
        f.view.slots[0]=reinterpret_cast<WorkerReference*>(&f.objects[0]);
        f.entries[0]=f.view.slots[0];
        f.resource.end=f.entries+1;
        f.objects[0].count=0;
    }
}
static void snapshot(Result& r) {
    Fixture& f=fixture;
    for (unsigned i=0; i<5; ++i) { r.view_unknown[i]=f.view.unknown[i]; r.marker[i]=f.objects[i].marker; r.count[i]=f.objects[i].count; }
    for (unsigned i=0; i<4; ++i) r.slots[i]=id(f.view.slots[i]);
    r.resource_is_null=f.view.resource==0; r.flags=f.resource.flags; r.tag=f.guard;
    r.offsets_ok=1; r.vtables_ok=(f.resource.vtable==delete_vtable);
    r.resource_offsets_ok=(f.resource.offsets==resource_offsets);
    for (unsigned i=0; i<5; ++i) {
        if (f.objects[i].offsets!=ref_offsets) r.offsets_ok=0;
        if (f.objects[i].vtable!=delete_vtable) r.vtables_ok=0;
    }
    r.count[5]=f.resource.count;
    for (unsigned i=0; i<10; ++i) r.entries[i]=id(f.entries[i]);
    r.size=(unsigned)(f.resource.end-f.resource.begin); r.capacity=(unsigned)(f.resource.capacity-f.resource.begin);
    for (unsigned i=0; i<sizeof(f.resource.body); ++i) r.resource_body[i]=f.resource.body[i];
    for (unsigned i=0; i<sizeof(f.resource.tail); ++i) r.resource_tail[i]=f.resource.tail[i];
    for (unsigned i=0; i<5; ++i) r.object_tags[i]=f.objects[i].tag;
    r.resource_tag=f.resource.tag;
    r.calls_count=delete_count; r.seen=view_seen;
    for (unsigned i=0; i<16; ++i) r.calls[i]=i<delete_count ? deletes[i] : 0;
}
static bool equal(const Result& a, const Result& b) {
    const unsigned* x=reinterpret_cast<const unsigned*>(&a);
    const unsigned* y=reinterpret_cast<const unsigned*>(&b);
    for (unsigned i=0; i<sizeof(Result)/sizeof(unsigned); ++i) if (x[i]!=y[i]) return false;
    return true;
}
extern "C" int test_main() {
    fs_backing[0]=0x13579bdf;
    if (test_install_fs(fs_backing)!=0 || test_get_fs_head()!=fs_backing[0]) return 1;
    cookie=0x8431267a;
    for (unsigned s=0; s<10; ++s) {
        Result original, recovered;
        init(s); original_worker_view_release(&fixture.view);
        if (test_get_fs_head()!=fs_backing[0]) return 2;
        snapshot(original);
        init(s); fixture.view.release();
        if (test_get_fs_head()!=fs_backing[0]) return 3;
        unsigned expected_calls = s==0 || s==1 ? 0 : (s==8 ? 2 : (s==6 || s==7 || s==9 ? 1 : 4));
        if (detach_count!=expected_calls) return 120+s;
        for (unsigned i=0, slot=0; i<detach_count; ++i) {
            while (slot<4 && !fixture.view.slots[slot]) ++slot;
            if (slot==4 || detach_resources[i]!=reinterpret_cast<WorkerViewResource*>(&fixture.resource) || detached_ids[i]!=id(fixture.view.slots[slot])) return 130+s;
            ++slot;
        }
        snapshot(recovered);
        if (!equal(original,recovered)) return 10+s;
        if (!original.resource_is_null || original.tag!=0xfeeefeee || original.capacity!=10 || original.flags!=0 || !original.offsets_ok || !original.resource_offsets_ok || !original.vtables_ok) return 30+s;
        for (unsigned i=0; i<5; ++i) {
            if (original.view_unknown[i]!=0x12200000u+i || original.marker[i]!=0x33000000u+i || original.object_tags[i]!=i+1) return 50+s;
        }
        for (unsigned i=0; i<sizeof(fixture.resource.body); ++i) if (original.resource_body[i]!=(unsigned char)(i*7+3)) return 60+s;
        for (unsigned i=0; i<sizeof(fixture.resource.tail); ++i) if (original.resource_tail[i]!=(unsigned char)(i*11+1)) return 70+s;
        if (original.resource_tag!=9) return 80+s;
        if (s==0 && (original.count[5]!=2 || original.calls_count!=0)) return 90;
        if (s==2 && (original.size!=2 || original.entries[0]!=2 || original.entries[1]!=4 || original.count[0]!=19 || original.count[2]!=19 || original.count[4]!=19)) return 91;
        if (s==3 && (original.size!=1 || original.entries[0]!=2 || original.count[0]!=16 || original.count[2]!=19)) return 92;
        if (s==7 && (original.size!=5 || original.count[4]!=20)) return 93;
        if (s==8 && (original.count[5]!=0xffffffffu || original.calls_count!=0 || original.size!=0)) return 94;
        if (s==9 && (original.count[0]!=0xffffffffu || original.calls_count!=0 || original.size!=0)) return 95;
        if (s==1 && (original.count[5]!=0 || original.calls_count!=1 || original.calls[0]!=(9u<<8|1) || original.seen!=1)) return 40;
        if (s==6 && (original.calls_count!=2 || original.calls[0]!=(1u<<8|1) || original.calls[1]!=(9u<<8|1))) return 41;
    }
    test_write("worker-view-release: comparisons passed\n",40);
    return 0;
}
