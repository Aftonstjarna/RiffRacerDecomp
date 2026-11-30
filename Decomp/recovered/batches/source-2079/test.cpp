#include "impl.hpp"
#include <stdint.h>

extern "C" void __attribute__((stdcall)) original_sprite_record_release_range(SpriteRecord*, SpriteRecord*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

struct Fixture;
static Fixture* active;
struct Owner : SpriteOwner {
    unsigned id;
    void SPRITE_THISCALL dispose(unsigned int flags);
};
struct Object {
    SpriteReference ref;
    uint32_t gap[2];
    Owner owner;
    uint32_t tail;
};
struct Fixture {
    SpriteReferenceTable table;
    Object objects[4];
    SpriteRecord records[7];
    unsigned events[12];
    unsigned event_count;
    unsigned mutate;
};
void SPRITE_THISCALL Owner::dispose(unsigned int flags) {
    active->events[active->event_count++] = id;
    active->events[active->event_count++] = flags;
    active->events[active->event_count++] = count;
    // The original reads each slot only as it reaches it.
    if (active->mutate && id == 0)
        active->records[4].reference = &active->objects[3].ref;
}
static void init(Fixture& f, unsigned mode) {
    f.table.unknown = 0x527b13a5u;
    f.table.owner_offset = reinterpret_cast<char*>(&f.objects[0].owner) - reinterpret_cast<char*>(&f.objects[0].ref);
    f.event_count = 0;
    f.mutate = mode == 1;
    for (unsigned i = 0; i < 12; ++i) f.events[i] = 0xface0000u + i;
    for (unsigned i = 0; i < 4; ++i) {
        f.objects[i].ref.table = &f.table;
        f.objects[i].gap[0] = 0x11110000u + i;
        f.objects[i].gap[1] = 0x22220000u + i;
        f.objects[i].owner.id = i;
        f.objects[i].owner.count = i == 0 ? 1 : i == 1 ? 2 : i == 2 ? 0 : 1;
        f.objects[i].tail = 0x33330000u + i;
    }
    for (unsigned i = 0; i < 7; ++i) {
        f.records[i].reference = 0;
        for (unsigned j = 0; j < 4; ++j) f.records[i].unknown[j] = 0x45670000u + i * 4 + j;
    }
    f.records[0].reference = &f.objects[0].ref;
    f.records[1].reference = &f.objects[1].ref;
    f.records[2].reference = &f.objects[2].ref;
    f.records[4].reference = &f.objects[1].ref;
    f.records[5].reference = &f.objects[3].ref;
    f.records[6].reference = &f.objects[0].ref;
}
static int ref_index(const Fixture& f, const SpriteReference* p) {
    if (!p) return -1;
    for (int i = 0; i < 4; ++i) if (p == &f.objects[i].ref) return i;
    return -2;
}
static bool equal(const Fixture& a, const Fixture& b) {
    if (a.table.unknown != b.table.unknown || a.table.owner_offset != b.table.owner_offset || a.event_count != b.event_count || a.mutate != b.mutate) return false;
    for (unsigned i = 0; i < 12; ++i) if (a.events[i] != b.events[i]) return false;
    for (unsigned i = 0; i < 4; ++i) {
        if (a.objects[i].ref.table != &a.table || b.objects[i].ref.table != &b.table ||
            a.objects[i].gap[0] != b.objects[i].gap[0] || a.objects[i].gap[1] != b.objects[i].gap[1] ||
            a.objects[i].owner.count != b.objects[i].owner.count || a.objects[i].owner.id != b.objects[i].owner.id || a.objects[i].tail != b.objects[i].tail) return false;
    }
    for (unsigned i = 0; i < 7; ++i) {
        if (ref_index(a, a.records[i].reference) != ref_index(b, b.records[i].reference)) return false;
        for (unsigned j = 0; j < 4; ++j) if (a.records[i].unknown[j] != b.records[i].unknown[j]) return false;
    }
    return true;
}
extern "C" int test_main() {
    unsigned fs_storage[2] = {0x13579bdfu, 0};
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != 0x13579bdfu) return 1;
    // Empty, interior, whole range, and callback mutation; null/aliased refs,
    // zero count wrapping, nonzero decrement, and last-release dispatch.
    const unsigned begin[] = {0, 2, 0, 0, 6};
    const unsigned end[] = {0, 5, 6, 6, 7};
    for (unsigned k = 0; k < 5; ++k) {
        Fixture a, b;
        init(a, k == 3); init(b, k == 3);
        active = &a;
        original_sprite_record_release_range(a.records + begin[k], a.records + end[k]);
        if (test_get_fs_head() != 0x13579bdfu) return 2;
        active = &b;
        sprite_record_release_range(b.records + begin[k], b.records + end[k]);
        if (!equal(a, b)) return 3 + k;
        if (k == 2 && (a.event_count != 9 || a.events[0] != 0 || a.events[3] != 1 || a.events[6] != 3 || a.objects[2].owner.count != 0xffffffffu)) return 10;
        if (k == 3 && (a.event_count != 6 || a.events[0] != 0 || a.events[3] != 3 || a.objects[3].owner.count != 0xffffffffu)) return 11;
    }
    active = 0;
    original_sprite_record_release_range(0, 0);
    if (test_get_fs_head() != 0x13579bdfu) return 12;
    sprite_record_release_range(0, 0);
    return 0;
}
