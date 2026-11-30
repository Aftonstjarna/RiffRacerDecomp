#include "impl.hpp"
#include <stdint.h>

extern "C" void __attribute__((thiscall)) original_record20_ensure_spare(riff::Record20Array*, const void*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
}

static unsigned fs_storage[8];
static unsigned char arena[2][1024];
static unsigned alloc_calls, delete_calls, alloc_size, errors, callback_failure;
static unsigned char* next_allocation;
static void* deleted_pointer;

extern "C" void* test_allocate(unsigned bytes) {
    ++alloc_calls; alloc_size = bytes;
    if (bytes > 1000) { callback_failure = 1; return 0; }
    return next_allocation;
}
extern "C" void test_delete(void* p) { ++delete_calls; deleted_pointer = p; }
extern "C" void test_error() { ++errors; callback_failure = 1; }

namespace riff {
void record20_length_error() { ++errors; callback_failure = 1; }
// Test adapter to the accepted original dependency. This is deliberately not
// a second implementation of reallocation and is not part of the submission's
// recovered target.
extern "C" void __attribute__((thiscall)) original_record20_reallocate(Record20Array*, uint32_t);
void record20_reallocate(Record20Array* a, uint32_t n) {
    original_record20_reallocate(a, n);
}
}

struct Guarded { uint32_t left; riff::Record20Array a; uint32_t right; };
static Guarded objects[2];
static unsigned char input[1024];
static unsigned trace_alloc[2], trace_size[2], trace_delete[2];
static void* trace_deleted[2];
static void install_import(unsigned offset, void (*p)()) {
    *reinterpret_cast<void (**)()>(shared_iat + offset) = p;
}
static void reset_trace() {
    alloc_calls = delete_calls = alloc_size = errors = callback_failure = 0;
    deleted_pointer = 0;
}
static bool run_case(unsigned count, unsigned capacity, bool null_empty, unsigned argument) {
    for (unsigned i = 0; i != sizeof(input); ++i) input[i] = static_cast<unsigned char>(i * 37u + count * 11u + capacity);
    for (unsigned k = 0; k != 2; ++k) {
        for (unsigned i = 0; i != sizeof(arena[k]); ++i) arena[k][i] = 0xa5;
        objects[k].left = 0x12345678; objects[k].right = 0x87654321;
        unsigned char* base = null_empty ? 0 : input;
        objects[k].a.begin = base;
        objects[k].a.end = base ? base + 20 * count : 0;
        objects[k].a.capacity_end = base ? base + 20 * capacity : 0;
        reset_trace(); next_allocation = arena[k];
        if (k == 0) objects[k].a.ensure_spare(reinterpret_cast<void*>(argument));
        else {
            original_record20_ensure_spare(&objects[k].a, reinterpret_cast<void*>(argument));
            if (test_get_fs_head() != fs_storage[0]) return false;
        }
        if (errors || callback_failure || objects[k].left != 0x12345678 || objects[k].right != 0x87654321) return false;
        trace_alloc[k] = alloc_calls; trace_size[k] = alloc_size;
        trace_delete[k] = delete_calls; trace_deleted[k] = deleted_pointer;
    }
    if (trace_alloc[0] != trace_alloc[1] || trace_size[0] != trace_size[1] ||
        trace_delete[0] != trace_delete[1] || trace_deleted[0] != trace_deleted[1]) return false;
    bool grow = count == capacity;
    unsigned expected_capacity = capacity + capacity / 2;
    if (expected_capacity < count + 1) expected_capacity = count + 1;
    if (trace_alloc[0] != (grow ? 1u : 0u) || trace_delete[0] != (grow && !null_empty ? 1u : 0u)) return false;
    if (grow && (trace_size[0] != expected_capacity * 20 || trace_deleted[0] != (null_empty ? 0 : input))) return false;
    for (unsigned k = 0; k != 2; ++k) {
        unsigned char* expected = grow ? arena[k] : (null_empty ? 0 : input);
        if (objects[k].a.begin != expected || objects[k].a.end != (expected ? expected + count * 20 : 0) ||
            objects[k].a.capacity_end != (expected ? expected + (grow ? expected_capacity : capacity) * 20 : 0)) return false;
        for (unsigned i = 0; i != sizeof(arena[k]); ++i) {
            unsigned char expected_byte = grow && i < count * 20 ? input[i] : 0xa5;
            if (arena[k][i] != expected_byte) return false;
        }
    }
    return true;
}
static bool check_arithmetic_boundaries() {
    // A negative spare distance of at least 20 is unsigned >= 1 and returns.
    riff::Record20Array a, b;
    a.begin = b.begin = reinterpret_cast<unsigned char*>(0x1000u);
    a.end = b.end = reinterpret_cast<unsigned char*>(0x1040u);
    a.capacity_end = b.capacity_end = reinterpret_cast<unsigned char*>(0x1020u);
    reset_trace(); a.ensure_spare(0);
    original_record20_ensure_spare(&b, 0);
    if (test_get_fs_head() != fs_storage[0] || alloc_calls || errors) return false;
    return a.begin == b.begin && a.end == b.end && a.capacity_end == b.capacity_end;
}
extern "C" int test_main() {
    fs_storage[0] = 0x1234abcdu;
    if (test_install_fs(fs_storage) != 0) return 1;
    install_import(0x4b4, reinterpret_cast<void (*)()>(test_allocate));
    install_import(0x4b0, reinterpret_cast<void (*)()>(test_delete));
    install_import(0x164, test_error);
    install_import(0x168, test_error);
    if (!run_case(0, 0, true, 0)) return 2;
    for (unsigned capacity = 0; capacity <= 20; ++capacity)
        for (unsigned count = 0; count <= capacity; ++count)
            if (!run_case(count, capacity, false, 0x9abcdef0u)) return 3;
    if (!check_arithmetic_boundaries()) return 4;
    return 0;
}
