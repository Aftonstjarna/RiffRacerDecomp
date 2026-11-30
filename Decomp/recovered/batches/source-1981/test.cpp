#include "impl.hpp"

extern "C" void __attribute__((thiscall)) original_worker_view_pointer_vector_reallocate(WorkerViewPointerVector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_cookie[4] __attribute__((section(".shared_cookie"),used,aligned(4)));
static uint32_t fs_storage[16];
static WorkerView* new_storage[16];
static uint32_t allocation_size, allocations, deallocations, bad_allocations;
static void* freed_pointer;
static int events[32], event_count;
static uint32_t* watched_refs;
static uint32_t refs_at_free;
static uint32_t* mutate_on_alloc;
static uint32_t refs_seen_on_alloc;

extern "C" void* worker_view_allocate(size_t n) {
    allocation_size = (uint32_t)n; ++allocations; events[event_count++] = 1;
    if (mutate_on_alloc) { refs_seen_on_alloc = *mutate_on_alloc; *mutate_on_alloc = 0; }
    for (unsigned i = 0; i < 16; ++i) new_storage[i] = reinterpret_cast<WorkerView*>(0x55555555u);
    return new_storage;
}
extern "C" void worker_view_deallocate(void* p) {
    ++deallocations; freed_pointer = p; events[event_count++] = 2;
    if (watched_refs) refs_at_free = *watched_refs;
}
extern "C" void worker_view_bad_alloc() { ++bad_allocations; }

struct OffsetTable { int32_t unused, offset; };
struct RefTable { void (__attribute__((thiscall)) *destroy)(void*, unsigned); };
struct ViewFixture { OffsetTable* offsets; uint32_t marker; RefTable* ref_table; uint32_t refs; uint32_t tail; };
static unsigned destroys, destroy_arg;
static void* destroyed_ref;
static void __attribute__((thiscall)) destroy(void* p, unsigned flags) {
    ++destroys; destroyed_ref = p; destroy_arg = flags; events[event_count++] = 3;
}
static OffsetTable offsets = { 0, 8 };
static RefTable ref_table = { destroy };
static void reset_log() {
    allocation_size = allocations = deallocations = bad_allocations = 0;
    freed_pointer = 0; destroys = destroy_arg = 0; destroyed_ref = 0; event_count = 0;
    watched_refs = 0; refs_at_free = 0; mutate_on_alloc = 0; refs_seen_on_alloc = 0;
}
static void setup_view(ViewFixture& v, uint32_t refs) {
    v.offsets = &offsets; v.marker = 0x12345678; v.ref_table = &ref_table; v.refs = refs; v.tail = 0x89abcdef;
}
static void bind_imports() {
    *reinterpret_cast<void**>(shared_iat + 0x4b4) = reinterpret_cast<void*>(&worker_view_allocate);
    *reinterpret_cast<void**>(shared_iat + 0x4b0) = reinterpret_cast<void*>(&worker_view_deallocate);
    *reinterpret_cast<void**>(shared_iat + 0x164) = reinterpret_cast<void*>(&worker_view_bad_alloc);
    *reinterpret_cast<uint32_t*>(shared_cookie) = 0x1234abcd;
}
static int check_case(bool oracle, unsigned scenario) {
    ViewFixture a, b; setup_view(a, scenario == 4 ? 0xffffffffu : 4); setup_view(b, 7);
    WorkerView* old[8];
    for (unsigned i = 0; i < 8; ++i) old[i] = reinterpret_cast<WorkerView*>(0x77777777u);
    WorkerView* pa = reinterpret_cast<WorkerView*>(&a);
    WorkerView* pb = reinterpret_cast<WorkerView*>(&b);
    unsigned count = 0, capacity = 0;
    if (scenario == 1) { capacity = 5; }
    if (scenario == 2) { capacity = 6; count = 4; old[0] = pa; old[1] = 0; old[2] = pb; old[3] = pa; }
    if (scenario == 3) { capacity = 3; }
    if (scenario == 4) { capacity = 1; count = 1; old[0] = pa; }
    if (scenario == 5) { capacity = 2; count = 2; old[0] = pb; old[1] = pa; }
    if (scenario == 6) { capacity = 0; }
    if (scenario == 7) { capacity = 1; count = 1; old[0] = pa; }
    struct GuardedVector { uint32_t before; WorkerViewPointerVector vector; uint32_t after; };
    GuardedVector guarded = { 0x31415926u, { 0, 0, 0 }, 0x27182818u };
    WorkerViewPointerVector& v = guarded.vector;
    bool has_old = scenario >= 2;
    v.begin = has_old ? old : 0;
    v.end = has_old ? old + count : 0;
    v.capacity_end = has_old ? old + 8 : 0;
    reset_log();
    watched_refs = &a.refs;
    if (scenario == 7) mutate_on_alloc = &a.refs;
    const unsigned head = test_get_fs_head();
    if (oracle) original_worker_view_pointer_vector_reallocate(&v, capacity);
    else v.reallocate(capacity);
    if (test_get_fs_head() != head) return 1;
    if (guarded.before != 0x31415926u || guarded.after != 0x27182818u) return 18;
    if (v.begin != (capacity ? new_storage : 0)) return 2;
    if (v.end != (capacity ? new_storage + count : 0)) return 3;
    if (v.capacity_end != (capacity ? new_storage + capacity : 0)) return 4;
    if (allocations != (capacity ? 1u : 0u) || (capacity && allocation_size != 4 * capacity)) return 5;
    if (deallocations != (has_old ? 1u : 0u) || (has_old && freed_pointer != old)) return 6;
    if (bad_allocations) return 7;
    if (has_old && refs_at_free != (scenario == 4 ? 0xffffffffu : scenario == 7 ? 0u : 4u)) return 17;
    if (scenario == 7 && refs_seen_on_alloc != 4) return 19;
    for (unsigned i = 0; i < count; ++i) if (new_storage[i] != old[i]) return 8;
    for (unsigned i = count; capacity && i < 16; ++i) if (new_storage[i] != reinterpret_cast<WorkerView*>(0x55555555u)) return 9;
    if (a.refs != (scenario == 4 ? 0xffffffffu : scenario == 7 ? 0u : 4u) || b.refs != 7) return 10;
    if (a.marker != 0x12345678 || b.marker != 0x12345678 || a.tail != 0x89abcdef || b.tail != 0x89abcdef) return 11;
    if (scenario == 7) {
        if (destroys != 1 || destroyed_ref != &a.ref_table || destroy_arg != 1) return 12;
    } else if (destroys || destroyed_ref || destroy_arg) return 12;
    if (event_count != int((capacity ? 1 : 0) + (has_old ? 1 : 0) + (scenario == 7 ? 1 : 0))) return 13;
    if (capacity && events[0] != 1) return 14;
    if (scenario == 7 && events[1] != 3) return 20;
    if (has_old && events[(capacity ? 1 : 0) + (scenario == 7 ? 1 : 0)] != 2) return 15;
    for (unsigned i = count; i < 8; ++i) if (old[i] != reinterpret_cast<WorkerView*>(0x77777777u)) return 16;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0] = 0x13243546;
    if (test_install_fs(fs_storage) != 0) return 90;
    if (test_get_fs_head() != fs_storage[0]) return 91;
    bind_imports();
    for (unsigned scenario = 0; scenario < 8; ++scenario) {
        int r = check_case(true, scenario); if (r) return 10 + r;
        r = check_case(false, scenario); if (r) return 40 + r;
    }
    return 0;
}
