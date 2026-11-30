#include "impl.hpp"
#include <stddef.h>
extern "C" uint32_t __attribute__((thiscall)) original_worker_collect_slot(WorkerCollectContext*);
extern "C" void __attribute__((thiscall)) original_worker_record_reset(WorkerRecord*);
extern "C" void __attribute__((thiscall)) original_worker_pointer_ensure_spare(WorkerPointerVector*, void*);
extern "C" void __attribute__((thiscall)) original_worker_slot_reset(WorkerSlot*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4))) = {};
WorkerCollectServices worker_collect_services;

struct RecordImage { unsigned char bytes[0x604]; };
struct Control { void (**vtable)(); uint32_t count; uint32_t marker; };
struct Object { uint32_t marker; int32_t* table; uint32_t pad[2]; Control control; uint32_t tail; };
static WorkerCollectContext context;
static WorkerCollectOwner owner;
static RecordImage records[3];
static Object object;
static int32_t offsets[2] = {0,12};
static void* references[3];
static WorkerRecord* slot_entries[2][4];
static WorkerRecord* initial_recycled[4];
static WorkerRecord* appended_slot_entries[4];
static WorkerRecord* heap[8][16];
static int heap_used, allocation_count, deletion_count, move_count, wait_count, release_count, bad, mutate_wait, grow_slot_on_release;
static uint32_t wait_handle, wait_timeout;
static unsigned char context_snapshot[sizeof(context)], owner_snapshot[sizeof(owner)], record_snapshot[sizeof(records)], object_snapshot[sizeof(object)];
static WorkerRecord* recycled_snapshot[16];
static int expected_allocations, expected_deletions, expected_moves, expected_waits, expected_releases, expected_size;
static uint32_t expected_result, expected_handle, expected_timeout;
static unsigned char slot_entries_snapshot[sizeof(slot_entries)];

static void fill(void* p, unsigned n, unsigned char b) { unsigned char* a = static_cast<unsigned char*>(p); while (n--) *a++ = b; }
static void copy(void* d, const void* s, unsigned n) { unsigned char* a = static_cast<unsigned char*>(d); const unsigned char* b = static_cast<const unsigned char*>(s); while (n--) *a++ = *b++; }
static bool same(const void* d, const void* s, unsigned n) { const unsigned char* a = static_cast<const unsigned char*>(d); const unsigned char* b = static_cast<const unsigned char*>(s); while (n--) if (*a++ != *b++) return false; return true; }
static void set_ptr(void* p, unsigned off, void* value) { *reinterpret_cast<void**>(static_cast<unsigned char*>(p) + off) = value; }
static void __attribute__((thiscall)) release_callback(Control* c, unsigned flag) {
    if (c != &object.control || flag != 1 || c->count != 0 || context.recycled.end != initial_recycled + 1 || context.selected != &context.slots[context.slot_index]) bad = 1;
    if (grow_slot_on_release) context.selected->records.end = appended_slot_entries + 3;
    ++release_count;
}
static void (*vtable[1])() = { reinterpret_cast<void(*)()>(release_callback) };
static uint32_t RIFF_STDCALL wait_callback(uint32_t handle, uint32_t timeout) {
    ++wait_count; wait_handle = handle; wait_timeout = timeout;
    if (mutate_wait) context.slot_index = 1;
    return 0x102;
}
static void* alloc_callback(unsigned bytes) {
    if (heap_used >= 8 || bytes > sizeof(heap[0])) { bad = 1; return 0; }
    ++allocation_count;
    return heap[heap_used++];
}
static void delete_callback(void* p) { if (!p) bad = 1; ++deletion_count; }
static void* move_callback(void* d, const void* s, unsigned n) {
    ++move_count;
    unsigned char* a = static_cast<unsigned char*>(d); const unsigned char* b = static_cast<const unsigned char*>(s);
    if (a < b) for (unsigned i = 0; i < n; ++i) a[i] = b[i];
    else if (a > b) while (n) { --n; a[n] = b[n]; }
    return d;
}
static void fail_callback() { bad = 1; }
static void reset_record(WorkerRecord* p) { original_worker_record_reset(p); }
static void grow(WorkerPointerVector* p) { original_worker_pointer_ensure_spare(p, p->begin); }
static void reset_slot(WorkerSlot* p) { original_worker_slot_reset(p); }
static void bind() {
    *reinterpret_cast<WorkerCollectOwner**>(shared_globals + 0xcc44) = &owner;
    *reinterpret_cast<WorkerWait*>(shared_iat + 0x124) = wait_callback;
    *reinterpret_cast<void**>(shared_iat + 0x4b4) = reinterpret_cast<void*>(alloc_callback);
    *reinterpret_cast<void**>(shared_iat + 0x4b0) = reinterpret_cast<void*>(delete_callback);
    *reinterpret_cast<void**>(shared_iat + 0x4a4) = reinterpret_cast<void*>(move_callback);
    *reinterpret_cast<void**>(shared_iat + 0x164) = reinterpret_cast<void*>(fail_callback);
    *reinterpret_cast<void**>(shared_iat + 0x168) = reinterpret_cast<void*>(fail_callback);
    worker_collect_services.owner = &owner; worker_collect_services.wait = wait_callback;
    worker_collect_services.reset_record = reset_record; worker_collect_services.ensure_spare = grow; worker_collect_services.reset_slot = reset_slot;
}
static void setup(int scenario) {
    fill(&context, sizeof(context), 0xa5); fill(&owner, sizeof(owner), 0x6b);
    fill(records, sizeof(records), 0x93); fill(&object, sizeof(object), 0x79);
    fill(slot_entries, sizeof(slot_entries), 0x87); fill(initial_recycled, sizeof(initial_recycled), 0x54); fill(heap, sizeof(heap), 0x45);
    heap_used = allocation_count = deletion_count = move_count = wait_count = release_count = bad = 0;
    wait_handle = wait_timeout = 0; mutate_wait = scenario == 5; grow_slot_on_release = scenario == 6;
    owner.handles[0] = 0x11112222; owner.handles[1] = 0x33334444;
    owner.results[0] = 0xabcddcba; owner.results[1] = 0x98765432;
    owner.skip_wait = (scenario == 0 || scenario == 2 || scenario == 4) ? 1 : 0;
    context.slot_index = (scenario == 3 || scenario == 4) ? 1 : 0;
    context.selected = 0;
    context.recycled.begin = initial_recycled;
    context.recycled.end = initial_recycled + 1;
    context.recycled.capacity = initial_recycled + ((scenario == 2 || scenario == 4) ? 1 : 4);
    initial_recycled[0] = reinterpret_cast<WorkerRecord*>(0x13572468u);
    for (int s = 0; s < 2; ++s) {
        context.slots[s].records.begin = slot_entries[s];
        context.slots[s].records.end = slot_entries[s];
        context.slots[s].records.capacity = slot_entries[s] + 4;
    }
    int target = scenario == 5 ? 1 : static_cast<int>(context.slot_index);
    int count = scenario == 0 || scenario == 1 ? 0 : scenario == 3 ? 1 : 3;
    context.slots[target].records.end = slot_entries[target] + (scenario == 6 ? 1 : count);
    for (int i = 0; i < 3; ++i) {
        slot_entries[target][i] = reinterpret_cast<WorkerRecord*>(&records[i]);
        set_ptr(&records[i], 0x34, references);
        set_ptr(&records[i], 0x38, references);
        set_ptr(&records[i], 0x3c, references + 3);
    }
    for (int i = 0; i < 3; ++i) appended_slot_entries[i] = reinterpret_cast<WorkerRecord*>(&records[i]);
    if (scenario == 6) { context.slots[target].records.begin = appended_slot_entries; context.slots[target].records.end = appended_slot_entries + 1; context.slots[target].records.capacity = appended_slot_entries + 4; }
    offsets[1] = 12; object.table = offsets; object.control.vtable = vtable; object.control.count = 1;
    references[0] = &object; references[1] = 0; references[2] = &object;
    if (count) set_ptr(&records[0], 0x38, references + 2);
    bind();
}
static int run(int scenario) {
    setup(scenario);
    unsigned head = test_get_fs_head();
    expected_result = original_worker_collect_slot(&context);
    if (test_get_fs_head() != head || bad) return 1;
    int count = scenario == 0 || scenario == 1 ? 0 : scenario == 3 ? 1 : 3;
    if (expected_result != ((scenario == 3 || scenario == 4) ? owner.results[1] : owner.results[0]) || wait_count != (owner.skip_wait ? 0 : 1) || release_count != (count ? 1 : 0)) return 2;
    if (wait_count && (wait_handle != ((scenario == 3 || scenario == 4) ? owner.handles[1] : owner.handles[0]) || wait_timeout != 0xffffffffu)) return 3;
    if (context.selected != &context.slots[scenario == 5 ? 1 : context.slot_index] || context.selected->records.end != context.selected->records.begin || context.recycled.end - context.recycled.begin != count + 1 || context.recycled.begin[0] != reinterpret_cast<WorkerRecord*>(0x13572468u)) return 4;
    for (int i = 0; i < count; ++i) if (context.recycled.begin[i+1] != reinterpret_cast<WorkerRecord*>(&records[i])) return 5;
    expected_size = static_cast<int>(context.recycled.end - context.recycled.begin);
    for (int i = 0; i < expected_size; ++i) recycled_snapshot[i] = context.recycled.begin[i];
    copy(context_snapshot, &context, sizeof(context)); copy(owner_snapshot, &owner, sizeof(owner)); copy(record_snapshot, records, sizeof(records)); copy(object_snapshot, &object, sizeof(object)); copy(slot_entries_snapshot, slot_entries, sizeof(slot_entries));
    expected_allocations = allocation_count; expected_deletions = deletion_count; expected_moves = move_count; expected_waits = wait_count; expected_releases = release_count; expected_handle = wait_handle; expected_timeout = wait_timeout;
    setup(scenario);
    uint32_t result = context.collect_slot();
    if (test_get_fs_head() != head || bad || result != expected_result || allocation_count != expected_allocations || deletion_count != expected_deletions || move_count != expected_moves || wait_count != expected_waits || release_count != expected_releases || wait_handle != expected_handle || wait_timeout != expected_timeout) return 6;
    if (!same(&context, context_snapshot, sizeof(context)) || !same(&owner, owner_snapshot, sizeof(owner)) || !same(records, record_snapshot, sizeof(records)) || !same(&object, object_snapshot, sizeof(object)) || !same(slot_entries, slot_entries_snapshot, sizeof(slot_entries))) return 7;
    for (int i = 0; i < expected_size; ++i) if (context.recycled.begin[i] != recycled_snapshot[i]) return 8;
    return 0;
}
extern "C" int test_main() {
    uint32_t fs[8] = {0x12345678};
    if (sizeof(void*) != 4 || sizeof(WorkerSlot) != 0x1ac || offsetof(WorkerCollectContext,recycled) != 0x2938 || offsetof(WorkerCollectContext,slots) != 0x2944 || offsetof(WorkerCollectContext,selected) != 0x2ccc || offsetof(WorkerCollectContext,slot_index) != 0x2cd0 || offsetof(WorkerCollectOwner,skip_wait) != 0xba0) return 1;
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 2;
    for (int i = 0; i < 7; ++i) { int r = run(i); if (r) return 10 + i * 10 + r; }
    return 0;
}
