#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>

extern "C" void __attribute__((thiscall)) original_record12_vector_reallocate(Record12Vector *, uint32_t);
extern "C" int test_install_fs(void *);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
}

// A controlled allocator makes both runs use the same address, and retains
// old storage so deletion can be inspected without a system allocator.
static Record12 old_records[8], new_records[12];
static Record12Vector *observed;
static uint32_t event_count, events[4], requested, deleted_address;
static uint32_t alloc_old_begin, alloc_old_end, alloc_old_cap;
static uint32_t delete_old_begin, delete_old_end, delete_old_cap;
static int return_null;
static uint32_t snap_new[36];
static uint32_t ptr(const void *p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
extern "C" void *record12_allocate(size_t bytes) {
    events[event_count++] = 1; requested = static_cast<uint32_t>(bytes);
    alloc_old_begin = ptr(observed->begin); alloc_old_end = ptr(observed->end); alloc_old_cap = ptr(observed->capacity_end);
    return return_null ? 0 : new_records;
}
extern "C" void record12_allocation_failure() { events[event_count++] = 2; }
extern "C" void record12_deallocate(void *p) {
    events[event_count++] = 3; deleted_address = ptr(p);
    delete_old_begin = ptr(observed->begin); delete_old_end = ptr(observed->end); delete_old_cap = ptr(observed->capacity_end);
    for (unsigned i = 0; i < 36; ++i) snap_new[i] = reinterpret_cast<uint32_t *>(new_records)[i];
}
static void put_pointer(unsigned offset, uintptr_t value) {
    for (unsigned i = 0; i < 4; ++i) shared_iat[offset + i] = static_cast<unsigned char>(value >> (8 * i));
}
struct Log {
    uint32_t count, events[4], requested, deleted_address;
    uint32_t ab, ae, ac, db, de, dc, snapshot[36];
    uint32_t result_begin, result_end, result_cap;
    uint32_t storage[36];
};
static void prepare(Record12Vector &v, unsigned old_count, bool old_exists, bool null_result) {
    for (unsigned i = 0; i < 24; ++i) reinterpret_cast<uint32_t *>(old_records)[i] = 0x10000000u + i * 0x10203u;
    for (unsigned i = 0; i < 36; ++i) reinterpret_cast<uint32_t *>(new_records)[i] = 0xabc00000u + i;
    v.begin = old_exists ? old_records : 0;
    v.end = old_exists ? old_records + old_count : 0;
    v.capacity_end = old_exists ? old_records + 8 : 0;
    observed = &v; return_null = null_result; event_count = requested = deleted_address = 0;
    alloc_old_begin = alloc_old_end = alloc_old_cap = delete_old_begin = delete_old_end = delete_old_cap = 0;
    for (unsigned i = 0; i < 4; ++i) events[i] = 0;
    for (unsigned i = 0; i < 36; ++i) snap_new[i] = 0;
}
static void capture(const Record12Vector &v, Log &l) {
    l.count = event_count; l.requested = requested; l.deleted_address = deleted_address;
    for (unsigned i = 0; i < 4; ++i) l.events[i] = events[i];
    l.ab = alloc_old_begin; l.ae = alloc_old_end; l.ac = alloc_old_cap;
    l.db = delete_old_begin; l.de = delete_old_end; l.dc = delete_old_cap;
    l.result_begin = ptr(v.begin); l.result_end = ptr(v.end); l.result_cap = ptr(v.capacity_end);
    for (unsigned i = 0; i < 36; ++i) { l.snapshot[i] = snap_new[i]; l.storage[i] = reinterpret_cast<uint32_t *>(new_records)[i]; }
}
static bool equal(const Log &a, const Log &b) {
    const uint32_t *p = reinterpret_cast<const uint32_t *>(&a), *q = reinterpret_cast<const uint32_t *>(&b);
    for (unsigned i = 0; i < sizeof(Log) / 4; ++i) if (p[i] != q[i]) return false;
    return true;
}
static int run_case(unsigned count, bool old_exists, uint32_t capacity, bool null_result, uint32_t fs_head) {
    struct Guarded { uint32_t before; Record12Vector vector; uint32_t after; } g;
    Log original, recovered;
    g.before = 0x56781234; g.after = 0x87654321;
    prepare(g.vector, count, old_exists, null_result);
    original_record12_vector_reallocate(&g.vector, capacity);
    if (test_get_fs_head() != fs_head || g.before != 0x56781234 || g.after != 0x87654321) return 1;
    capture(g.vector, original);
    prepare(g.vector, count, old_exists, null_result);
    g.vector.reallocate(capacity);
    if (g.before != 0x56781234 || g.after != 0x87654321) return 2;
    capture(g.vector, recovered);
    if (!equal(original, recovered)) return 3;
    // Check contents and allocation/callback order independently of equality.
    const bool allocation = capacity && capacity <= 0x15555555u;
    const bool failure = capacity && (!allocation || null_result);
    unsigned expected = 0;
    if (allocation && original.events[expected++] != 1) return 4;
    if (failure && original.events[expected++] != 2) return 5;
    if (old_exists && original.events[expected++] != 3) return 6;
    if (original.count != expected || (allocation && original.requested != capacity * 12u)) return 7;
    if (old_exists && (original.deleted_address != ptr(old_records) || original.db != ptr(old_records) ||
        original.de != ptr(old_records + count) || original.dc != ptr(old_records + 8))) return 8;
    if (allocation && (original.ab != (old_exists ? ptr(old_records) : 0) ||
        original.ae != (old_exists ? ptr(old_records + count) : 0) ||
        original.ac != (old_exists ? ptr(old_records + 8) : 0))) return 9;
    if (!failure && capacity) {
        if (original.result_begin != ptr(new_records) || original.result_end != ptr(new_records + count) ||
            original.result_cap != ptr(new_records) + capacity * 12u) return 10;
        for (unsigned i = 0; i < 36; ++i) {
            uint32_t want = i < count * 3 ? 0x10000000u + i * 0x10203u : 0xabc00000u + i;
            if (original.storage[i] != want || (old_exists && original.snapshot[i] != want)) return 11;
        }
    } else {
        if (original.result_begin != 0 || original.result_end != 0 || original.result_cap != capacity * 12u) return 12;
    }
    for (unsigned i = 0; i < 24; ++i) if (reinterpret_cast<uint32_t *>(old_records)[i] != 0x10000000u + i * 0x10203u) return 13;
    return 0;
}
extern "C" int test_main() {
    static_assert(sizeof(Record12) == 12 && sizeof(Record12Vector) == 12, "x86 layout");
    uint32_t fs[16] = {}; fs[0] = 0xffffffffu;
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 1;
    put_pointer(0x4b4, reinterpret_cast<uintptr_t>(&record12_allocate));
    put_pointer(0x4b0, reinterpret_cast<uintptr_t>(&record12_deallocate));
    put_pointer(0x164, reinterpret_cast<uintptr_t>(&record12_allocation_failure));
    struct Case { unsigned count; bool old_exists; uint32_t cap; bool null_result; } cases[] = {
        {0,false,0,false}, {0,true,0,false}, {0,false,1,false}, {0,true,1,false},
        {1,true,1,false}, {3,true,7,false}, {8,true,12,false},
        {0,false,0x15555555u,false}, {0,false,0x15555555u,true},
        {0,false,0x15555556u,false}, {0,true,0xffffffffu,false},
        {0,true,1,true}
    };
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        int result = run_case(cases[i].count, cases[i].old_exists, cases[i].cap, cases[i].null_result, fs[0]);
        if (result) return 20 + i * 14 + result;
    }
    return 0;
}
