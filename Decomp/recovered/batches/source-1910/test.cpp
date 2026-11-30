#include "impl.hpp"
#include <stdint.h>

extern "C" void __attribute__((thiscall)) original_worker_byte_vector_reallocate(WorkerByteVector*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));

struct Fixture {
    uint32_t prefix;
    WorkerByteVector vector;
    uint32_t suffix;
    uint8_t old_storage[32];
    uint32_t separator;
    uint8_t new_storage[32];
};
struct Trace {
    unsigned count;
    uint32_t event[8];
    uint32_t requested;
    uint32_t begin_at_allocate;
    uint32_t end_at_allocate;
    uint32_t capacity_at_allocate;
    uint32_t begin_at_move;
    uint32_t end_at_move;
    uint32_t capacity_at_move;
    uint32_t moved;
    unsigned source_kind;
    unsigned destination_kind;
    unsigned deleted_kind;
    uint32_t begin_at_delete;
    uint32_t end_at_delete;
    uint32_t capacity_at_delete;
};
static Fixture* active;
static Trace trace;
static bool failure_case;
static bool mutate_in_move;

static unsigned kind(const void* p) {
    if (!p) return 0;
    if (p == active->old_storage) return 1;
    if (p == active->new_storage) return 2;
    return 3;
}
static uint32_t pointer_offset(const uint8_t* p) {
    if (!p) return 0;
    uintptr_t value = reinterpret_cast<uintptr_t>(p);
    uintptr_t old = reinterpret_cast<uintptr_t>(active->old_storage);
    uintptr_t fresh = reinterpret_cast<uintptr_t>(active->new_storage);
    if (value >= old && value < old + 32) return 0x100u + value - old;
    if (value >= fresh && value < fresh + 32) return 0x200u + value - fresh;
    if (value == old + 32) return 0x120u;
    if (value == fresh + 32) return 0x220u;
    return 0xffffffffu;
}
static void* allocate_callback(uint32_t bytes) {
    trace.event[trace.count++] = 1;
    trace.requested = bytes;
    trace.begin_at_allocate = pointer_offset(active->vector.begin);
    trace.end_at_allocate = pointer_offset(active->vector.end);
    trace.capacity_at_allocate = pointer_offset(active->vector.capacity_end);
    return failure_case ? 0 : active->new_storage;
}
static void failure_callback() {
    // This controlled returning stub exercises the literal continuation;
    // the actual _Xbad_alloc import is a throwing function.
    trace.event[trace.count++] = 2;
}
static void* move_callback(void* destination, const void* source, size_t bytes) {
    trace.event[trace.count++] = 3;
    trace.destination_kind = kind(destination);
    trace.source_kind = kind(source);
    trace.moved = static_cast<uint32_t>(bytes);
    trace.begin_at_move = pointer_offset(active->vector.begin);
    trace.end_at_move = pointer_offset(active->vector.end);
    trace.capacity_at_move = pointer_offset(active->vector.capacity_end);
    if (destination && source) {
        uint8_t* d = static_cast<uint8_t*>(destination);
        const uint8_t* s = static_cast<const uint8_t*>(source);
        if (reinterpret_cast<uintptr_t>(d) < reinterpret_cast<uintptr_t>(s))
            for (size_t i = 0; i < bytes; ++i) d[i] = s[i];
        else
            for (size_t i = bytes; i != 0; --i) d[i-1] = s[i-1];
    }
    if (mutate_in_move) active->vector.end = active->vector.begin + 2;
    return destination;
}
static void delete_callback(void* p) {
    trace.event[trace.count++] = 4;
    trace.deleted_kind = kind(p);
    trace.begin_at_delete = pointer_offset(active->vector.begin);
    trace.end_at_delete = pointer_offset(active->vector.end);
    trace.capacity_at_delete = pointer_offset(active->vector.capacity_end);
}
void* worker_byte_allocate(uint32_t bytes) { return allocate_callback(bytes); }
void worker_byte_allocation_failure() { failure_callback(); }
void* worker_byte_move(void* d, const void* s, size_t n) { return move_callback(d, s, n); }
void worker_byte_deallocate(void* p) { delete_callback(p); }

static void init(Fixture& f, bool old, unsigned size) {
    f.prefix = 0x21436587;
    f.suffix = 0x89abcdef;
    f.separator = 0x476ac135;
    for (unsigned i = 0; i < 32; ++i) {
        f.old_storage[i] = static_cast<uint8_t>(i * 7 + 3);
        f.new_storage[i] = static_cast<uint8_t>(0xe0 + i);
    }
    f.vector.begin = old ? f.old_storage : 0;
    f.vector.end = old ? f.old_storage + size : 0;
    f.vector.capacity_end = old ? f.old_storage + 32 : 0;
}
static void clear_trace() {
    trace.count = 0;
    for (unsigned i = 0; i < 8; ++i) trace.event[i] = 0;
    trace.requested = trace.moved = 0;
    trace.begin_at_allocate = trace.end_at_allocate = trace.capacity_at_allocate = 0;
    trace.begin_at_move = trace.end_at_move = trace.capacity_at_move = 0;
    trace.source_kind = trace.destination_kind = trace.deleted_kind = 0;
    trace.begin_at_delete = trace.end_at_delete = trace.capacity_at_delete = 0;
}
static bool eq_trace(const Trace& a, const Trace& b) {
    if (a.count != b.count || a.requested != b.requested || a.moved != b.moved ||
        a.begin_at_allocate != b.begin_at_allocate || a.end_at_allocate != b.end_at_allocate ||
        a.capacity_at_allocate != b.capacity_at_allocate || a.begin_at_move != b.begin_at_move ||
        a.end_at_move != b.end_at_move || a.capacity_at_move != b.capacity_at_move ||
        a.source_kind != b.source_kind || a.destination_kind != b.destination_kind ||
        a.deleted_kind != b.deleted_kind || a.begin_at_delete != b.begin_at_delete ||
        a.end_at_delete != b.end_at_delete || a.capacity_at_delete != b.capacity_at_delete) return false;
    for (unsigned i = 0; i < 8; ++i) if (a.event[i] != b.event[i]) return false;
    return true;
}
static bool run_case(bool old, unsigned size, uint32_t capacity, bool fail, bool mutate) {
    Fixture a, b;
    init(a, old, size); init(b, old, size);
    failure_case = fail; mutate_in_move = mutate;
    active = &a; clear_trace();
    a.vector.reallocate(capacity);
    Trace first = trace;
    uint32_t abegin = pointer_offset(a.vector.begin);
    uint32_t aend = pointer_offset(a.vector.end);
    uint32_t acapacity = pointer_offset(a.vector.capacity_end);
    active = &b; clear_trace();
    original_worker_byte_vector_reallocate(&b.vector, capacity);
    if (test_get_fs_head() != 0x13572468u || !eq_trace(first, trace)) return false;
    if (abegin != pointer_offset(b.vector.begin) || aend != pointer_offset(b.vector.end) ||
        acapacity != pointer_offset(b.vector.capacity_end)) return false;
    if (a.prefix != b.prefix || a.suffix != b.suffix || a.prefix != 0x21436587 || a.suffix != 0x89abcdef || a.separator != 0x476ac135 || b.separator != a.separator) return false;
    for (unsigned i = 0; i < 32; ++i)
        if (a.old_storage[i] != b.old_storage[i] || a.new_storage[i] != b.new_storage[i] ||
            a.old_storage[i] != static_cast<uint8_t>(i * 7 + 3)) return false;
    const uint32_t old_begin = old ? 0x100 : 0;
    const uint32_t old_end = old ? 0x100 + size : 0;
    const uint32_t old_capacity = old ? 0x120 : 0;
    if (first.begin_at_move != old_begin || first.end_at_move != old_end || first.capacity_at_move != old_capacity) return false;
    if (capacity && (first.begin_at_allocate != old_begin || first.end_at_allocate != old_end || first.capacity_at_allocate != old_capacity)) return false;
    uint32_t result_base = capacity && !fail ? 0x200 : 0;
    uint32_t result_size = mutate ? 2 : size;
    // Non-null replacements point into the test array; null-derived end and
    // capacity can be nonzero only in artificial no-access callback cases.
    if (abegin != result_base || (result_base && aend != result_base + result_size)) return false;
    if (result_base && reinterpret_cast<uintptr_t>(a.vector.capacity_end) != reinterpret_cast<uintptr_t>(a.new_storage) + capacity) return false;
    if (result_base) for (unsigned i = 0; i < 32; ++i) {
        uint8_t expected = i < size ? static_cast<uint8_t>(i * 7 + 3) : static_cast<uint8_t>(0xe0 + i);
        if (a.new_storage[i] != expected) return false;
    }
    unsigned expected_count = (capacity ? 1 : 0) + (fail && capacity ? 1 : 0) + 1 + (old ? 1 : 0);
    if (first.count != expected_count || first.moved != size || first.source_kind != (old ? 1u : 0u) ||
        first.destination_kind != (capacity && !fail ? 2u : 0u) ||
        (capacity && first.requested != capacity) || (old && first.deleted_kind != 1)) return false;
    unsigned next = 0;
    if (capacity && first.event[next++] != 1) return false;
    if (capacity && fail && first.event[next++] != 2) return false;
    if (first.event[next++] != 3 || (old && first.event[next++] != 4)) return false;
    if (old && (first.begin_at_delete != 0x100 || first.end_at_delete != 0x100 + (mutate ? 2 : size) || first.capacity_at_delete != 0x120)) return false;
    return true;
}
extern "C" int test_main() {
    uint32_t fs[8] = {0x13572468u};
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 1;
    *reinterpret_cast<void* (**)(uint32_t)>(shared_iat + 0x4b4) = allocate_callback;
    *reinterpret_cast<void (**)()>(shared_iat + 0x164) = failure_callback;
    *reinterpret_cast<void* (**)(void*, const void*, size_t)>(shared_iat + 0x4a4) = move_callback;
    *reinterpret_cast<void (**)(void*)>(shared_iat + 0x4b0) = delete_callback;
    if (!run_case(false, 0, 0, false, false)) return 2;
    if (!run_case(false, 0, 1, false, false)) return 3;
    if (!run_case(false, 0, 0xffffffffu, false, false)) return 4;
    if (!run_case(true, 0, 0, false, false)) return 5;
    if (!run_case(true, 0, 7, false, false)) return 6;
    if (!run_case(true, 8, 8, false, false)) return 7;
    if (!run_case(true, 8, 24, false, false)) return 8;
    if (!run_case(true, 8, 4, false, false)) return 9;
    if (!run_case(true, 8, 0, false, false)) return 10;
    if (!run_case(true, 8, 16, false, true)) return 11;
    if (!run_case(false, 0, 17, true, false)) return 12;
    if (!run_case(true, 0, 17, true, false)) return 13;
    return 0;
}
