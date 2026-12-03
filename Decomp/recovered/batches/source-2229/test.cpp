#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>

using rr::vfs::VfsRecord;
using rr::vfs::VfsRecordInner;

// Original entries use the i386 thiscall convention: ECX is the record and
// the routines return int32_t in EAX.  The accepted reference assembly is
// linked at the original virtual addresses by the trusted stage.
extern "C" int32_t __attribute__((thiscall)) original_vfs_record_dispose(VfsRecord*);
extern "C" int32_t __attribute__((thiscall)) original_vfs_record_storage_release(VfsRecord*);

extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The accepted original dispose reference reads CloseHandle from 0x92D0D4
// and free from 0x92D3A4.  The shared IAT fixture covers exactly those PE
// slots with 4096 test-owned, non-executable data bytes at 0x92D000.
extern "C" {
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4))) = {};
}

static unsigned fs_storage[8];
static const unsigned fs_head = 0x12345678u;

enum EventKind { EVENT_CLOSE = 1, EVENT_FREE = 2 };
struct Event {
    uint32_t kind;
    uint32_t value;
};

static Event expected_events[12];
static unsigned expected_count;
static unsigned event_index;
static unsigned failures;

static void put_u32(unsigned char* p, uint32_t value) {
    p[0] = static_cast<unsigned char>(value);
    p[1] = static_cast<unsigned char>(value >> 8);
    p[2] = static_cast<unsigned char>(value >> 16);
    p[3] = static_cast<unsigned char>(value >> 24);
}

static uint32_t pointer_value(const void* p) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
}

static void add_expected(uint32_t kind, uint32_t value) {
    expected_events[expected_count].kind = kind;
    expected_events[expected_count].value = value;
    ++expected_count;
}

static void observed_event(uint32_t kind, uint32_t value) {
    if (event_index >= expected_count ||
        expected_events[event_index].kind != kind ||
        expected_events[event_index].value != value) {
        ++failures;
    }
    ++event_index;
}

static int32_t RIFF_VFS_STDCALL observed_close(uint32_t handle) {
    observed_event(EVENT_CLOSE, handle);
    return 1;
}

static void RIFF_VFS_CDECL observed_free(void* block) {
    observed_event(EVENT_FREE, pointer_value(block));
}

static int fs_restored() {
    return test_get_fs_head() == fs_head;
}

// Portable integration point for the dependency at VA 0x598BA0.  The test
// routes it to the accepted original reference so dispose can be compared
// without reimplementing an out-of-scope helper.
namespace rr {
namespace vfs {
int32_t vfs_record_storage_release(VfsRecord* record) {
    const int32_t result = original_vfs_record_storage_release(record);
    if (!fs_restored()) ++failures;
    return result;
}
}
}

struct Fixture {
    uint32_t before[4];
    VfsRecord record;
    VfsRecordInner inner;
    unsigned char buffer_6c[16];
    unsigned char buffer_70[16];
    unsigned char storage_payload[16];
    unsigned char storage[0x4c];
    uint32_t after[4];
};

static void fill_bytes(unsigned char* p, unsigned count, unsigned seed) {
    for (unsigned i = 0; i < count; ++i)
        p[i] = static_cast<unsigned char>((i * 37u + seed * 13u + 11u) & 255u);
}

static void copy_bytes(unsigned char* d, const unsigned char* s, unsigned count) {
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static int bytes_equal(const unsigned char* a, const unsigned char* b, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return 0;
    return 1;
}

static void snapshot(const Fixture& f, unsigned char* out) {
    copy_bytes(out, reinterpret_cast<const unsigned char*>(&f), sizeof(Fixture));
}

static void init_fixture(Fixture& f, unsigned seed, int with_storage,
                         uint32_t file_handle, uint32_t secondary_handle,
                         int null_buffers) {
    fill_bytes(reinterpret_cast<unsigned char*>(&f), sizeof(Fixture), seed);
    f.record.inner = &f.inner;
    f.record.storage = with_storage ? static_cast<void*>(f.storage) : 0;
    f.inner.file_handle = file_handle;
    f.inner.secondary_handle = secondary_handle;
    f.inner.buffer_6c = null_buffers ? 0 : static_cast<void*>(f.buffer_6c);
    f.inner.buffer_70 = null_buffers ? 0 : static_cast<void*>(f.buffer_70);
    f.inner.opaque74 = 0xa5a55a5au;
    if (with_storage) {
        *reinterpret_cast<void**>(f.storage) = static_cast<void*>(f.storage_payload);
        put_u32(f.storage + 0x48, 0);
    }
}

static void build_events(const Fixture& f, int with_storage,
                         uint32_t file_handle, uint32_t secondary_handle) {
    expected_count = 0;
    event_index = 0;
    failures = 0;
    if (with_storage) {
        add_expected(EVENT_FREE, pointer_value(f.storage_payload));
        add_expected(EVENT_FREE, pointer_value(f.storage));
    }
    add_expected(EVENT_CLOSE, secondary_handle);
    add_expected(EVENT_CLOSE, file_handle);
    add_expected(EVENT_FREE, pointer_value(f.inner.buffer_6c));
    add_expected(EVENT_FREE, pointer_value(f.inner.buffer_70));
    add_expected(EVENT_FREE, pointer_value(&f.inner));
    add_expected(EVENT_FREE, pointer_value(&f.record));
}

static void build_expected(const unsigned char* initial, int with_storage,
                           unsigned char* expected) {
    copy_bytes(expected, initial, sizeof(Fixture));
    if (with_storage) {
        const unsigned record_storage =
            static_cast<unsigned>(offsetof(Fixture, record)) +
            static_cast<unsigned>(offsetof(VfsRecord, storage));
        put_u32(expected + record_storage, 0);
        put_u32(expected + offsetof(Fixture, storage), 0);
    }
}

static int run_case(unsigned seed, int with_storage,
                    uint32_t file_handle, uint32_t secondary_handle,
                    int null_buffers) {
    static Fixture fixture;
    static unsigned char initial[sizeof(Fixture)];
    static unsigned char expected[sizeof(Fixture)];
    static unsigned char original_bytes[sizeof(Fixture)];
    static unsigned char recovered_bytes[sizeof(Fixture)];

    init_fixture(fixture, seed, with_storage, file_handle, secondary_handle,
                 null_buffers);
    snapshot(fixture, initial);
    build_expected(initial, with_storage, expected);
    build_events(fixture, with_storage, file_handle, secondary_handle);

    const int32_t original_result = original_vfs_record_dispose(&fixture.record);
    if (original_result != 0 || !fs_restored() || failures != 0 ||
        event_index != expected_count) return 1;
    snapshot(fixture, original_bytes);
    if (!bytes_equal(original_bytes, expected, sizeof(Fixture))) return 2;

    init_fixture(fixture, seed, with_storage, file_handle, secondary_handle,
                 null_buffers);
    build_events(fixture, with_storage, file_handle, secondary_handle);

    const int32_t recovered_result = fixture.record.dispose();
    if (recovered_result != 0 || !fs_restored() || failures != 0 ||
        event_index != expected_count) return 3;
    snapshot(fixture, recovered_bytes);
    if (!bytes_equal(recovered_bytes, original_bytes, sizeof(Fixture))) return 4;
    if (!bytes_equal(recovered_bytes, expected, sizeof(Fixture))) return 5;

    return 0;
}

static int null_case() {
    expected_count = 0;
    event_index = 0;
    failures = 0;

    const int32_t original_result = original_vfs_record_dispose(0);
    if (original_result != -102 || !fs_restored() || failures != 0 ||
        event_index != 0) return 1;

    const int32_t recovered_result = rr::vfs::vfs_record_dispose(0);
    if (recovered_result != original_result || !fs_restored() ||
        failures != 0 || event_index != 0) return 2;

    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(VfsRecord) == 0x60, "outer record layout");
    static_assert(sizeof(VfsRecordInner) == 0x78, "inner record layout");
    static_assert(offsetof(VfsRecordInner, secondary_handle) == 0x3C,
                  "secondary handle offset");
    static_assert(offsetof(VfsRecordInner, buffer_6c) == 0x6C,
                  "buffer 6c offset");
    static_assert(offsetof(VfsRecordInner, buffer_70) == 0x70,
                  "buffer 70 offset");
    static_assert(sizeof(shared_iat) == 4096, "shared IAT size");

    fs_storage[0] = fs_head;
    if (test_install_fs(fs_storage) != 0 || !fs_restored()) return 1;

    *reinterpret_cast<rr::vfs::CloseHandleFn*>(shared_iat + 0x0d4) = observed_close;
    *reinterpret_cast<rr::vfs::FreeFn*>(shared_iat + 0x3a4) = observed_free;
    rr::vfs::close_handle = observed_close;
    rr::vfs::free_storage = observed_free;

    if (null_case() != 0) return 2;

    struct Case {
        unsigned seed;
        int with_storage;
        uint32_t file_handle;
        uint32_t secondary_handle;
        int null_buffers;
    };
    static const Case cases[] = {
        { 1u, 0, 0x11111111u, 0x22222222u, 0 },
        { 2u, 1, 0x33333333u, 0x44444444u, 0 },
        { 3u, 0, 0x00000000u, 0xffffffffu, 1 },
        { 4u, 1, 0xffffffffu, 0x00000000u, 1 },
        { 5u, 0, 0x80000000u, 0x7fffffffu, 0 },
        { 6u, 1, 0x00000001u, 0xfffffffeu, 0 },
    };

    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const int result = run_case(cases[i].seed, cases[i].with_storage,
                                    cases[i].file_handle,
                                    cases[i].secondary_handle,
                                    cases[i].null_buffers);
        if (result != 0) return 10 + static_cast<int>(i) * 10 + result;
    }

    // The original accesses only the two IAT slots above; no other fixture
    // byte may be modified.
    for (unsigned i = 0; i < sizeof(shared_iat); ++i) {
        if ((i >= 0x0d4 && i < 0x0d8) || (i >= 0x3a4 && i < 0x3a8)) continue;
        if (shared_iat[i] != 0) return 100;
    }
    if (*reinterpret_cast<rr::vfs::CloseHandleFn*>(shared_iat + 0x0d4) !=
            observed_close) return 101;
    if (*reinterpret_cast<rr::vfs::FreeFn*>(shared_iat + 0x3a4) !=
            observed_free) return 102;

    const char message[] = "vfs-record-dispose: 7 comparisons passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
