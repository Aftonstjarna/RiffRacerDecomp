#include "impl.hpp"
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void __attribute__((thiscall)) original_record12_vector_ensure_spare(Record12Vector*, Record12*);
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4))) = {};
}

static Record12 input[32], output[64];
static unsigned calls, allocation_size, deletes, errors, requested;
static void* deleted_ptr;
static void* allocate(unsigned size) { ++calls; allocation_size = size; return output; }
static void release(void* ptr) { ++deletes; deleted_ptr = ptr; }
static void fail() { ++errors; }
void record12_length_error() { ++errors; }
void Record12Vector::reallocate(uint32_t n) {
    requested = n;
    uint32_t size = ((uint32_t)(uintptr_t)end - (uint32_t)(uintptr_t)begin) / 12;
    Record12* fresh = static_cast<Record12*>(allocate(n * 12));
    for (uint32_t i = 0; i < size; ++i) fresh[i] = begin[i];
    if (begin) release(begin);
    begin = fresh; end = fresh + size; capacity_end = fresh + n;
}
static unsigned fs_storage[4];
static int run(unsigned size, unsigned capacity, bool null_empty, unsigned arg) {
    for (unsigned i = 0; i < 32; ++i)
        for (unsigned j = 0; j < 3; ++j) input[i].word[j] = i * 101 + j + 17;
    for (unsigned i = 0; i < 64; ++i)
        for (unsigned j = 0; j < 3; ++j) output[i].word[j] = 0xdeadbeefU;
    Record12Vector a, b;
    a.begin = null_empty ? 0 : input;
    a.end = null_empty ? 0 : input + size;
    a.capacity_end = null_empty ? 0 : input + capacity;
    b = a;
    calls = deletes = errors = requested = allocation_size = 0; deleted_ptr = 0;
    a.ensure_spare(reinterpret_cast<Record12*>(arg));
    unsigned ac = calls, ad = deletes, ae = errors, as = allocation_size, ar = requested;
    void* ap = deleted_ptr;
    Record12 saved[64];
    for (unsigned i = 0; i < 64; ++i) saved[i] = output[i];
    for (unsigned i = 0; i < 64; ++i)
        for (unsigned j = 0; j < 3; ++j) output[i].word[j] = 0xdeadbeefU;
    calls = deletes = errors = allocation_size = 0; deleted_ptr = 0;
    unsigned head = test_get_fs_head();
    original_record12_vector_ensure_spare(&b, reinterpret_cast<Record12*>(arg));
    if (head != test_get_fs_head()) return 1;
    if (a.begin != b.begin || a.end != b.end || a.capacity_end != b.capacity_end ||
        ac != calls || ad != deletes || ae != errors || as != allocation_size || ap != deleted_ptr) return 2;
    if (calls && ar * 12 != allocation_size) return 3;
    for (unsigned i = 0; i < 64; ++i)
        for (unsigned j = 0; j < 3; ++j)
            if (saved[i].word[j] != output[i].word[j]) return 4;
    for (unsigned i = 0; i < 32; ++i)
        for (unsigned j = 0; j < 3; ++j)
            if (input[i].word[j] != i * 101 + j + 17) return 5;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0] = 0x12345678U;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 10;
    *reinterpret_cast<void**>(shared_iat + 0x4b4) = reinterpret_cast<void*>(&allocate);
    *reinterpret_cast<void**>(shared_iat + 0x4b0) = reinterpret_cast<void*>(&release);
    *reinterpret_cast<void**>(shared_iat + 0x164) = reinterpret_cast<void*>(&fail);
    *reinterpret_cast<void**>(shared_iat + 0x168) = reinterpret_cast<void*>(&fail);
    for (unsigned cap = 0; cap <= 24; ++cap)
        for (unsigned size = 0; size <= cap; ++size) {
            int result = run(size, cap, false, 0xa5a50000U + size);
            if (result) return 20 + result;
        }
    int empty_result = run(0, 0, true, 0);
    if (empty_result) return empty_result;
    // A spare count is signed division followed by an unsigned comparison:
    // exercise partial and negative offsets without dereferencing fake storage.
    for (unsigned offset = 1; offset <= 23; ++offset) {
        if (offset < 12) continue; // growth requires a real, record-aligned range
        Record12Vector a, b;
        a.begin = a.end = input;
        a.capacity_end = reinterpret_cast<Record12*>(reinterpret_cast<uintptr_t>(input) + offset);
        b = a;
        calls = deletes = errors = 0;
        a.ensure_spare(0);
        unsigned head = test_get_fs_head();
        original_record12_vector_ensure_spare(&b, reinterpret_cast<Record12*>(0x11111111U));
        if (head != test_get_fs_head() || a.begin != b.begin || a.end != b.end ||
            a.capacity_end != b.capacity_end || calls || deletes || errors) return 30;
    }
    Record12Vector a = { input, input + 2, input };
    Record12Vector b = a;
    calls = deletes = errors = 0;
    a.ensure_spare(0);
    unsigned head = test_get_fs_head();
    original_record12_vector_ensure_spare(&b, 0);
    if (head != test_get_fs_head() || a.begin != b.begin || a.end != b.end ||
        a.capacity_end != b.capacity_end || calls || deletes || errors) return 31;
    return 0;
}
