#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
extern "C" void __attribute__((thiscall)) original_sprite_record_reserve_44bc30(SpriteRecordVector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
__attribute__((section(".shared_cookie"),used,aligned(4))) uint32_t shared_cookie = 0x1234abcdu;
}
struct State;
static State* active;
struct Owner : SpriteOwner {
    uint32_t id;
    void SPRITE_THISCALL dispose(unsigned flags);
};
struct Object {
    SpriteReference ref;
    uint32_t gap[2];
    Owner owner;
    uint32_t tail;
};
struct State {
    SpriteReferenceTable table;
    Object objects[3];
    SpriteRecord old[5];
    SpriteRecord pool[8];
    SpriteRecordVector vec;
    uint32_t guard;
    uint32_t alloc_count, alloc_bytes, free_count, free_correct, fail_count;
    uint32_t events, event_id, event_flags, event_count;
};
void SPRITE_THISCALL Owner::dispose(unsigned flags) {
    ++active->events;
    active->event_id = id;
    active->event_flags = flags;
    active->event_count = count;
}
extern "C" void* sprite_record_allocate(uint32_t bytes) {
    ++active->alloc_count;
    active->alloc_bytes = bytes;
    return active->pool;
}
extern "C" void sprite_record_deallocate(void* block) {
    ++active->free_count;
    active->free_correct = block == active->old;
}
extern "C" void sprite_record_allocation_failure() { ++active->fail_count; }
static void set_slot(unsigned offset, void* value) {
    *reinterpret_cast<void**>(shared_iat + offset) = value;
}
static void init(State& s, unsigned count, bool has_old, uint32_t initial_count) {
    s.table.unknown = 0x76543210u;
    s.table.owner_offset = reinterpret_cast<char*>(&s.objects[0].owner) - reinterpret_cast<char*>(&s.objects[0].ref);
    for (unsigned i = 0; i < 3; ++i) {
        s.objects[i].ref.table = &s.table;
        s.objects[i].gap[0] = 0x12000000u + i;
        s.objects[i].gap[1] = 0x23000000u + i;
        s.objects[i].owner.count = initial_count + i;
        s.objects[i].owner.id = i;
        s.objects[i].tail = 0x34000000u + i;
    }
    unsigned char* p = reinterpret_cast<unsigned char*>(s.old);
    for (unsigned i = 0; i < sizeof(s.old); ++i) p[i] = static_cast<unsigned char>(i + 0x20);
    p = reinterpret_cast<unsigned char*>(s.pool);
    for (unsigned i = 0; i < sizeof(s.pool); ++i) p[i] = 0xa5;
    for (unsigned i = 0; i < 5; ++i) {
        s.old[i].reference = i == 1 ? 0 : &s.objects[i == 2 ? 1 : 0].ref;
        s.old[i].field04 = 0x11000000u + i;
        s.old[i].field08 = 0x22000000u + i;
        s.old[i].field0c = 0x33000000u + i;
        s.old[i].field10 = static_cast<uint8_t>(0x40 + i);
    }
    s.vec.first = has_old ? s.old : 0;
    s.vec.last = has_old ? s.old + count : 0;
    s.vec.capacity_end = has_old ? s.old + 5 : 0;
    s.guard = 0xdeadbeefu;
    s.alloc_count = s.alloc_bytes = s.free_count = s.free_correct = s.fail_count = 0;
    s.events = s.event_id = s.event_flags = s.event_count = 0;
}
static int ref_index(const State& s, const SpriteReference* ref) {
    if (!ref) return -1;
    for (int i = 0; i < 3; ++i) if (ref == &s.objects[i].ref) return i;
    return -2;
}
static bool equal_record(const State& a, const SpriteRecord& x, const State& b, const SpriteRecord& y) {
    if (ref_index(a,x.reference) != ref_index(b,y.reference)) return false;
    if (x.field04 != y.field04 || x.field08 != y.field08 || x.field0c != y.field0c || x.field10 != y.field10) return false;
    for (int i = 0; i < 3; ++i) if (x.padding[i] != y.padding[i]) return false;
    return true;
}
static bool equal(const State& a, const State& b, unsigned count, unsigned capacity, bool has_old) {
    if (a.guard != 0xdeadbeefu || b.guard != 0xdeadbeefu) return false;
    if (a.alloc_count != b.alloc_count || a.alloc_bytes != b.alloc_bytes || a.free_count != b.free_count || a.free_correct != b.free_correct || a.fail_count != b.fail_count) return false;
    if (a.events != b.events || a.event_id != b.event_id || a.event_flags != b.event_flags || a.event_count != b.event_count) return false;
    for (unsigned i = 0; i < 3; ++i) {
        if (a.objects[i].owner.count != b.objects[i].owner.count || a.objects[i].owner.id != b.objects[i].owner.id || a.objects[i].tail != b.objects[i].tail || a.objects[i].gap[0] != b.objects[i].gap[0] || a.objects[i].gap[1] != b.objects[i].gap[1]) return false;
    }
    for (unsigned i = 0; i < 5; ++i) if (!equal_record(a,a.old[i],b,b.old[i])) return false;
    // Unallocated slots are raw bytes, not necessarily valid references.
    for (unsigned i = 0; i < 8; ++i) {
        if (i < count && capacity != 0) {
            if (!equal_record(a,a.pool[i],b,b.pool[i])) return false;
            if (a.pool[i].padding[0] != 0xa5 || a.pool[i].padding[1] != 0xa5 || a.pool[i].padding[2] != 0xa5) return false;
        } else {
            const unsigned char* x = reinterpret_cast<const unsigned char*>(&a.pool[i]);
            const unsigned char* y = reinterpret_cast<const unsigned char*>(&b.pool[i]);
            for (unsigned j = 0; j < sizeof(SpriteRecord); ++j) if (x[j] != y[j] || x[j] != 0xa5) return false;
        }
    }
    if (capacity) {
        if (a.vec.first != a.pool || b.vec.first != b.pool || a.vec.last != a.pool + count || b.vec.last != b.pool + count || a.vec.capacity_end != a.pool + capacity || b.vec.capacity_end != b.pool + capacity) return false;
    } else {
        if (a.vec.first || b.vec.first || reinterpret_cast<uintptr_t>(a.vec.last) != count * 20u || reinterpret_cast<uintptr_t>(b.vec.last) != count * 20u || a.vec.capacity_end || b.vec.capacity_end) return false;
    }
    return a.alloc_count == (capacity != 0) && a.alloc_bytes == capacity * 20u && a.free_count == has_old && a.fail_count == 0;
}
extern "C" int test_main() {
    if (sizeof(SpriteRecord) != 20 || offsetof(SpriteRecord, field10) != 16 || sizeof(SpriteRecordVector) != 12) return 1;
    uint32_t fs[4] = {0x13579bdfu,0,0,0};
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 2;
    set_slot(0x4b4, reinterpret_cast<void*>(&sprite_record_allocate));
    set_slot(0x4b0, reinterpret_cast<void*>(&sprite_record_deallocate));
    set_slot(0x164, reinterpret_cast<void*>(&sprite_record_allocation_failure));
    const unsigned counts[] = {0,0,0,1,3,4,1};
    const unsigned capacities[] = {0,3,0,1,5,4,0};
    const bool old[] = {false,false,true,true,true,true,true};
    const uint32_t refs[] = {4,4,4,4,4,0xffffffffu,1};
    for (unsigned i = 0; i < sizeof(counts)/sizeof(counts[0]); ++i) {
        State a,b;
        init(a,counts[i],old[i],refs[i]);
        init(b,counts[i],old[i],refs[i]);
        active = &a;
        original_sprite_record_reserve_44bc30(&a.vec, capacities[i]);
        if (test_get_fs_head() != fs[0]) return 10+i;
        active = &b;
        b.vec.reserve_records(capacities[i]);
        if (!equal(a,b,counts[i],capacities[i],old[i])) return 20+i;
        if (i == 6 && (a.events != 1 || a.event_id != 0 || a.event_flags != 1 || a.event_count != 0)) return 40;
    }
    return 0;
}
