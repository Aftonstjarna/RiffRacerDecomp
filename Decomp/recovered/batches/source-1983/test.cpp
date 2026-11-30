#include "impl.hpp"

extern "C" AllocatorStatistics* __attribute__((stdcall)) original_allocator_statistics_snapshot(AllocatorStatistics*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
static unsigned char heap[512] __attribute__((aligned(8)));
static unsigned fs_storage[8];
static unsigned calls[8], call_count, lock_error, zero_error;
static int mutate_on_enter;
static AllocatorStatistics* current_result;
static int expect_zero_on_enter;
static void* const lock_address = reinterpret_cast<void*>(0xbfcbd0u);

static uint32_t& global(unsigned address);
static void record_enter(void* p) {
    if (p != lock_address) ++lock_error;
    calls[call_count++] = 1;
    if (mutate_on_enter) global(0xc00b78) = 0;
    if (expect_zero_on_enter) {
        const uint32_t* v = reinterpret_cast<const uint32_t*>(current_result);
        for (unsigned i = 0; i < 6; ++i) if (v[i]) ++zero_error;
    }
}
static void record_leave(void* p) {
    if (p != lock_address) ++lock_error;
    calls[call_count++] = 2;
}
static void __attribute__((stdcall)) oracle_enter(void* p) { record_enter(p); }
static void __attribute__((stdcall)) oracle_leave(void* p) { record_leave(p); }
static uint32_t& global(unsigned address) {
    return *reinterpret_cast<uint32_t*>(shared_globals + address - 0xbf0000u);
}
static uint32_t addr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }
static void put(unsigned offset, uint32_t value) {
    *reinterpret_cast<uint32_t*>(heap + offset) = value;
}
static void clear_heap() { for (unsigned i = 0; i < sizeof(heap); ++i) heap[i] = 0xa5; }
static void reset_log(AllocatorStatistics* result) {
    call_count = lock_error = zero_error = 0; current_result = result; expect_zero_on_enter = 1;
}
struct Guarded { uint32_t before; AllocatorStatistics value; uint32_t after; };
static void init(Guarded& g) {
    g.before = 0x12345678u; g.after = 0x87654321u;
    uint32_t* v = reinterpret_cast<uint32_t*>(&g.value);
    for (unsigned i = 0; i < 6; ++i) v[i] = 0xfeed0000u + i;
}
static bool check_log() { return call_count == 2 && calls[0] == 1 && calls[1] == 2 && !lock_error && !zero_error; }
static bool check_values(const Guarded& g, const uint32_t expected[6]) {
    const uint32_t* v = reinterpret_cast<const uint32_t*>(&g.value);
    if (g.before != 0x12345678u || g.after != 0x87654321u) return false;
    for (unsigned i = 0; i < 6; ++i) if (v[i] != expected[i]) return false;
    return true;
}
static bool run(const uint32_t expected[6]) {
    Guarded original, recovered;
    init(original); init(recovered);
    unsigned char heap_copy[sizeof(heap)];
    for (unsigned i = 0; i < sizeof(heap); ++i) heap_copy[i] = heap[i];
    uint32_t globals_before[6] = {global(0xc00b78),global(0xc00b6c),global(0xc00d04),global(0xc00d08),global(0xc00d0c),global(0xc00d10)};
    reset_log(&original.value);
    unsigned fs_head = test_get_fs_head();
    if (original_allocator_statistics_snapshot(&original.value) != &original.value || test_get_fs_head() != fs_head || !check_log()) return false;
    AllocatorSnapshotEnvironment env = {&global(0xc00b78), &global(0xc00b6c), &global(0xc00d04), &global(0xc00d08), &global(0xc00d0c), &global(0xc00d10), lock_address, record_enter, record_leave};
    reset_log(&recovered.value);
    if (allocator_statistics_snapshot(&recovered.value, env) != &recovered.value || !check_log()) return false;
    if (!check_values(original, expected) || !check_values(recovered, expected)) return false;
    for (unsigned i = 0; i < sizeof(heap); ++i) if (heap[i] != heap_copy[i]) return false;
    const unsigned locations[6] = {0xc00b78,0xc00b6c,0xc00d04,0xc00d08,0xc00d0c,0xc00d10};
    for (unsigned i = 0; i < 6; ++i) if (global(locations[i]) != globals_before[i]) return false;
    return true;
}
static void setup(uint32_t start, uint32_t size, uint32_t marker, uint32_t initial, uint32_t total, uint32_t recorded) {
    global(0xc00b78) = marker; global(0xc00b6c) = initial;
    global(0xc00d04) = total; global(0xc00d08) = recorded;
    global(0xc00d0c) = start; global(0xc00d10) = size;
}
extern "C" int test_main() {
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_storage[0]) return 1;
    *reinterpret_cast<void (__attribute__((stdcall)) **)(void*)>(shared_iat + 0x24) = oracle_enter;
    *reinterpret_cast<void (__attribute__((stdcall)) **)(void*)>(shared_iat + 0x28) = oracle_leave;
    clear_heap();
    setup(addr(heap), 128, 0, 55, 1000, 777);
    const uint32_t empty[6] = {0,0,0,0,0,0}; if (!run(empty)) return 2;
    // Alignment skips five bytes; both low flag bits occur, then marker stops traversal.
    clear_heap(); put(12, 17); put(28, 26); put(52, 12); put(64, 7);
    setup(addr(heap)+3, 120, addr(heap)+60, 100, 1000, 777);
    const uint32_t blocks[6] = {184,3,816,777,840,160}; if (!run(blocks)) return 3;
    // Sentinel 7 stops without counting; marker is elsewhere.
    setup(addr(heap)+3, 120, addr(heap)+112, 100, 1000, 777);
    if (!run(blocks)) return 4;
    // Marker at first aligned block; region size zero and wrapped end also stop before a read.
    setup(addr(heap)+3, 120, addr(heap)+8, 0xfffffff0u, 10, 0x12345678u);
    const uint32_t initial[6] = {16,1,0xfffffffau,0x12345678u,0xfffffffau,16}; if (!run(initial)) return 5;
    setup(addr(heap), 0, addr(heap)+8, 0xfffffff0u, 10, 0x12345678u); if (!run(initial)) return 6;
    setup(addr(heap), 0xffffffffu, addr(heap)+8, 0xfffffff0u, 10, 0x12345678u); if (!run(initial)) return 7;
    // Alignment itself wraps: no memory dereference and count remains one.
    setup(0xfffffffdu, 100, 1, 0xfffffff0u, 10, 0x12345678u); if (!run(initial)) return 8;
    // Jump across the region boundary and terminate; subtraction wraps.
    clear_heap(); put(4, 0x202u);
    setup(addr(heap), 32, addr(heap)+16, 0, 100, 9);
    const uint32_t beyond[6] = {544,1,0xfffffe44u,9,68,32}; if (!run(beyond)) return 9;
    // Traversal address wraps after a very large flagged block.
    clear_heap(); put(4, (0u - addr(heap)) | 2u);
    setup(addr(heap), 32, addr(heap)+16, 7, 0x200, 11);
    const uint32_t jump = (0u - addr(heap)) & ~3u;
    const uint32_t wrapping[6] = {39u+jump,1,0x200u-(39u+jump),11,0x200u-39u,39}; if (!run(wrapping)) return 10;
    // State is read after entering the lock, not before it.
    clear_heap(); setup(addr(heap), 32, addr(heap)+8, 0, 100, 9);
    Guarded locked_original, locked_recovered; init(locked_original); init(locked_recovered);
    mutate_on_enter = 1; reset_log(&locked_original.value);
    unsigned head = test_get_fs_head();
    if (original_allocator_statistics_snapshot(&locked_original.value) != &locked_original.value || test_get_fs_head() != head || !check_log() || !check_values(locked_original, empty) || global(0xc00b78) != 0) return 11;
    setup(addr(heap), 32, addr(heap)+8, 0, 100, 9);
    AllocatorSnapshotEnvironment env = {&global(0xc00b78), &global(0xc00b6c), &global(0xc00d04), &global(0xc00d08), &global(0xc00d0c), &global(0xc00d10), lock_address, record_enter, record_leave};
    reset_log(&locked_recovered.value);
    if (allocator_statistics_snapshot(&locked_recovered.value, env) != &locked_recovered.value || !check_log() || !check_values(locked_recovered, empty) || global(0xc00b78) != 0) return 12;
    mutate_on_enter = 0;
    return 0;
}
