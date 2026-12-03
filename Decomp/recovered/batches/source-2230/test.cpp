// GCC/Linux i386 differential harness for Game.exe VA 0x598BA0.
//
// Test-only file.  It is not part of the native MSVC implementation build.
// Every scenario runs the accepted original assembly (linked at its original
// virtual address) and the recovered member/portable entries on identical
// fresh fixtures, then compares return values, the complete fixture bytes,
// ordered callbacks, helper integration, IAT usage and FS head restoration.
#include "impl.hpp"

using rr::vfs::InflateState;
using rr::vfs::VfsRecord;
using rr::vfs::VfsRecordStorage;
using rr::vfs::ZStream;

// Original entries use the i386 thiscall convention: ECX is the object and
// int32_t is returned in EAX.  The trusted stage links both accepted
// references at their original virtual addresses.
extern "C" int32_t __attribute__((thiscall))
original_vfs_record_storage_release(VfsRecord* record);
extern "C" int32_t __attribute__((thiscall))
original_vfs_callback_release_5b57f0(ZStream* stream);

extern "C" int test_install_fs(void* storage);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char* data, unsigned size);

// The original free calls read PE IAT slot 0x92D3A4.  The shared IAT fixture
// is exactly 4096 test-owned, non-executable data bytes at 0x92D000.
extern "C" {
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4))) = {};
}

static unsigned fs_storage[8];
static const unsigned fs_head = 0x12345678u;

static int fs_restored();

enum EventKind {
    EVENT_FREE = 1,
    EVENT_ZFREE = 2
};

struct Event {
    uint32_t kind;
    uint32_t arg0;
    uint32_t arg1;
    uint32_t storage_buffer;
    uint32_t storage_flag;
    uint32_t record_storage;
};

static Event expected_events[8];
static Event observed_events[8];
static unsigned expected_count;
static unsigned observed_count;
static unsigned failures;

static VfsRecordStorage* g_storage;
static VfsRecord* g_record;
static int g_mutate_flag_on_buffer_free;
static unsigned g_helper_calls;
static uint32_t g_helper_arg;

static uint32_t pointer_value(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

static void fill_bytes(unsigned char* p, unsigned count, unsigned seed) {
    for (unsigned i = 0; i < count; ++i)
        p[i] = static_cast<unsigned char>((i * 37u + seed * 13u + 11u) & 255u);
}

static void copy_bytes(unsigned char* destination, const unsigned char* source,
                       unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        destination[i] = source[i];
}

static int bytes_equal(const unsigned char* a, const unsigned char* b,
                       unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return 0;
    return 1;
}

static void put_u32(unsigned char* p, uint32_t value) {
    p[0] = static_cast<unsigned char>(value);
    p[1] = static_cast<unsigned char>(value >> 8);
    p[2] = static_cast<unsigned char>(value >> 16);
    p[3] = static_cast<unsigned char>(value >> 24);
}

static void reset_observed() {
    observed_count = 0;
    failures = 0;
}

static void log_event(uint32_t kind, uint32_t arg0, uint32_t arg1) {
    if (observed_count >= 8) {
        ++failures;
        return;
    }
    Event& event = observed_events[observed_count];
    event.kind = kind;
    event.arg0 = arg0;
    event.arg1 = arg1;
    if (g_storage != 0) {
        event.storage_buffer = pointer_value(g_storage->buffer);
        event.storage_flag = g_storage->inflate_initialized;
    } else {
        event.storage_buffer = 0xDEADBEEFu;
        event.storage_flag = 0xDEADBEEFu;
    }
    event.record_storage =
        g_record != 0 ? pointer_value(g_record->storage) : 0xDEADBEEFu;
    ++observed_count;
}

// The original free import (IAT 0x92D3A4) is bound to this callback.  The
// optional mutation proves that the routine reloads storage+0x48 after the
// first free returns instead of caching the flag.
static void RIFF_VFS_CDECL observed_free(void* block) {
    if (g_mutate_flag_on_buffer_free && g_storage != 0 && block != 0 &&
        block == g_storage->buffer) {
        g_storage->inflate_initialized = 1;
    }
    log_event(EVENT_FREE, pointer_value(block), 0);
}

// z_free callback stored in the fixture's z_stream.  Both the original direct
// helper call and the recovered portable helper call reach this same code.
static void RIFF_VFS_CDECL observed_zfree(void* opaque, void* address) {
    log_event(EVENT_ZFREE, pointer_value(opaque), pointer_value(address));
}

// Portable binding for the accepted inflateEnd reference at VA 0x5B57F0.
// The recovered implementation calls this through stream_release; the
// original calls the same helper directly.
static int32_t RIFF_VFS_THISCALL observed_stream_release(ZStream* stream) {
    ++g_helper_calls;
    g_helper_arg = pointer_value(stream);
    const int32_t result = original_vfs_callback_release_5b57f0(stream);
    if (!fs_restored()) ++failures;
    return result;
}

static int fs_restored() {
    return test_get_fs_head() == fs_head;
}

struct Fixture {
    uint32_t guard_before[4];
    VfsRecord record;
    VfsRecordStorage storage;
    InflateState state;
    unsigned char buffer_object[32];
    unsigned char window_object[32];
    uint32_t guard_after[4];
};

struct Case {
    unsigned seed;
    int with_storage;
    int has_buffer;
    uint32_t flag;
    int has_state;
    int has_zfree;
    int has_window;
    int mutate_flag;
};

static void snapshot(const Fixture& fixture, unsigned char* out) {
    copy_bytes(out, reinterpret_cast<const unsigned char*>(&fixture),
               sizeof(Fixture));
}

static void init_fixture(Fixture& fixture, const Case& c) {
    fill_bytes(reinterpret_cast<unsigned char*>(&fixture), sizeof(Fixture),
               c.seed);

    fixture.guard_before[0] = 0xA5A5A5A5u;
    fixture.guard_before[1] = 0x5A5A5A5Au;
    fixture.guard_before[2] = 0x13572468u;
    fixture.guard_before[3] = 0x24681357u;
    fixture.guard_after[0] = 0xA5A5A5A5u;
    fixture.guard_after[1] = 0x5A5A5A5Au;
    fixture.guard_after[2] = 0x13572468u;
    fixture.guard_after[3] = 0x24681357u;

    fixture.record.storage =
        c.with_storage ? static_cast<VfsRecordStorage*>(&fixture.storage) : 0;

    fixture.storage.buffer =
        c.has_buffer ? static_cast<void*>(fixture.buffer_object) : 0;
    fixture.storage.inflate_initialized = c.flag;
    fixture.storage.stream.state =
        c.has_state ? static_cast<InflateState*>(&fixture.state) : 0;
    fixture.storage.stream.zalloc = 0;
    fixture.storage.stream.zfree = c.has_zfree ? observed_zfree : 0;
    fixture.storage.stream.opaque =
        reinterpret_cast<void*>(static_cast<uintptr_t>(0x21222324u));
    fixture.state.window =
        c.has_window ? static_cast<void*>(fixture.window_object) : 0;
}

static uint32_t event_flag(const Case& c) {
    if (c.mutate_flag && c.has_buffer) return 1u;
    return c.flag;
}

static void add_event(uint32_t kind, uint32_t arg0, uint32_t arg1,
                      uint32_t storage_buffer, uint32_t storage_flag,
                      uint32_t record_storage) {
    Event& event = expected_events[expected_count];
    event.kind = kind;
    event.arg0 = arg0;
    event.arg1 = arg1;
    event.storage_buffer = storage_buffer;
    event.storage_flag = storage_flag;
    event.record_storage = record_storage;
    ++expected_count;
}

static int helper_active(const Case& c) {
    if (!c.with_storage) return 0;
    return (c.flag != 0) || (c.mutate_flag && c.has_buffer);
}

static void build_expected(const unsigned char* initial, const Case& c,
                           unsigned char* expected) {
    copy_bytes(expected, initial, sizeof(Fixture));
    if (!c.with_storage) return;

    const unsigned record_storage =
        static_cast<unsigned>(offsetof(Fixture, record)) +
        static_cast<unsigned>(offsetof(VfsRecord, storage));
    const unsigned storage_base =
        static_cast<unsigned>(offsetof(Fixture, storage));

    put_u32(expected + record_storage, 0);
    put_u32(expected + storage_base + offsetof(VfsRecordStorage, buffer), 0);
    put_u32(expected + storage_base +
                offsetof(VfsRecordStorage, inflate_initialized),
            0);

    // The accepted inflateEnd helper clears stream.state only when both state
    // and zfree are non-null.
    if (helper_active(c) && c.has_state && c.has_zfree) {
        put_u32(expected + storage_base +
                    offsetof(VfsRecordStorage, stream) +
                    offsetof(ZStream, state),
                0);
    }
}

static void build_events(const Fixture& fixture, const Case& c) {
    expected_count = 0;
    if (!c.with_storage) return;

    const uint32_t flag_at_first_free = event_flag(c);
    const uint32_t buffer_value = pointer_value(fixture.storage.buffer);
    const uint32_t record_value = pointer_value(&fixture.storage);

    // 1. free(storage->buffer): buffer still holds the original pointer; the
    //    flag was read after this callback returns, and record+0x58 still
    //    points at the storage.
    add_event(EVENT_FREE, buffer_value, 0, buffer_value, flag_at_first_free,
              record_value);

    // 2. Optional inflateEnd on storage+4.  The buffer has already been
    //    cleared, and the flag is still the value observed by the branch.
    if (helper_active(c) && c.has_state && c.has_zfree) {
        const uint32_t opaque = pointer_value(fixture.storage.stream.opaque);
        if (c.has_window)
            add_event(EVENT_ZFREE, opaque, pointer_value(fixture.state.window),
                      0, flag_at_first_free, record_value);
        add_event(EVENT_ZFREE, opaque,
                  pointer_value(fixture.storage.stream.state), 0,
                  flag_at_first_free, record_value);
    }

    // 3. free(storage): flag was cleared just before this call, but
    //    record+0x58 is cleared only after the callback returns.
    add_event(EVENT_FREE, pointer_value(&fixture.storage), 0, 0, 0,
              record_value);
}

static int events_equal() {
    if (observed_count != expected_count) return 0;
    for (unsigned i = 0; i < expected_count; ++i) {
        const Event& a = expected_events[i];
        const Event& b = observed_events[i];
        if (a.kind != b.kind || a.arg0 != b.arg0 || a.arg1 != b.arg1 ||
            a.storage_buffer != b.storage_buffer ||
            a.storage_flag != b.storage_flag ||
            a.record_storage != b.record_storage)
            return 0;
    }
    return 1;
}

static int32_t expected_result(const Case& c) {
    return c.with_storage ? 0 : -102;
}

// Runs original, portable free function and member entry on identical fresh
// fixtures.  Returns 0 on full agreement.
static int run_case(const Case& c) {
    static Fixture fixture;
    static unsigned char initial[sizeof(Fixture)];
    static unsigned char expected[sizeof(Fixture)];
    static unsigned char original_bytes[sizeof(Fixture)];
    static unsigned char recovered_bytes[sizeof(Fixture)];

    init_fixture(fixture, c);
    snapshot(fixture, initial);
    build_expected(initial, c, expected);
    build_events(fixture, c);

    g_storage = c.with_storage ? &fixture.storage : 0;
    g_record = &fixture.record;
    g_mutate_flag_on_buffer_free = c.mutate_flag;
    reset_observed();
    g_helper_calls = 0;
    g_helper_arg = 0;

    const int32_t original_result =
        original_vfs_record_storage_release(&fixture.record);
    if (!fs_restored()) return 1;
    if (original_result != expected_result(c)) return 2;
    if (failures != 0 || !events_equal()) return 3;
    snapshot(fixture, original_bytes);
    if (!bytes_equal(original_bytes, expected, sizeof(Fixture))) return 4;
    if (g_helper_calls != 0) return 5;

    // Recovered portable entry.
    copy_bytes(reinterpret_cast<unsigned char*>(&fixture), initial,
               sizeof(Fixture));
    g_storage = c.with_storage ? &fixture.storage : 0;
    g_record = &fixture.record;
    g_mutate_flag_on_buffer_free = c.mutate_flag;
    reset_observed();
    g_helper_calls = 0;
    g_helper_arg = 0;

    const int32_t recovered_result =
        rr::vfs::vfs_record_storage_release(&fixture.record);
    if (!fs_restored()) return 6;
    if (recovered_result != original_result) return 7;
    if (g_helper_calls != static_cast<unsigned>(helper_active(c))) return 8;
    if (helper_active(c) &&
        g_helper_arg != pointer_value(&fixture.storage.stream)) return 9;
    if (failures != 0 || !events_equal()) return 10;
    snapshot(fixture, recovered_bytes);
    if (!bytes_equal(recovered_bytes, original_bytes, sizeof(Fixture))) return 11;
    if (!bytes_equal(recovered_bytes, expected, sizeof(Fixture))) return 12;

    // Recovered genuine member-method entry.
    copy_bytes(reinterpret_cast<unsigned char*>(&fixture), initial,
               sizeof(Fixture));
    g_storage = c.with_storage ? &fixture.storage : 0;
    g_record = &fixture.record;
    g_mutate_flag_on_buffer_free = c.mutate_flag;
    reset_observed();
    g_helper_calls = 0;
    g_helper_arg = 0;

    const int32_t member_result = fixture.record.release_storage();
    if (!fs_restored()) return 13;
    if (member_result != original_result) return 14;
    if (g_helper_calls != static_cast<unsigned>(helper_active(c))) return 15;
    if (helper_active(c) &&
        g_helper_arg != pointer_value(&fixture.storage.stream)) return 16;
    if (failures != 0 || !events_equal()) return 17;
    snapshot(fixture, recovered_bytes);
    if (!bytes_equal(recovered_bytes, original_bytes, sizeof(Fixture))) return 18;
    if (!bytes_equal(recovered_bytes, expected, sizeof(Fixture))) return 19;

    return 0;
}

static int null_record_case() {
    g_storage = 0;
    g_record = 0;
    g_mutate_flag_on_buffer_free = 0;
    reset_observed();
    g_helper_calls = 0;

    const int32_t original_result = original_vfs_record_storage_release(0);
    if (!fs_restored()) return 1;
    if (original_result != -102) return 2;
    if (failures != 0 || observed_count != 0) return 3;

    reset_observed();
    g_helper_calls = 0;
    const int32_t recovered_result = rr::vfs::vfs_record_storage_release(0);
    if (!fs_restored()) return 4;
    if (recovered_result != original_result) return 5;
    if (failures != 0 || observed_count != 0) return 6;
    if (g_helper_calls != 0) return 7;

    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(VfsRecord) == 0x60, "outer record layout");
    static_assert(sizeof(VfsRecordStorage) == 0x78, "storage layout");
    static_assert(offsetof(VfsRecord, storage) == 0x58, "record storage offset");
    static_assert(offsetof(VfsRecordStorage, stream) == 0x04, "stream offset");
    static_assert(offsetof(VfsRecordStorage, inflate_initialized) == 0x48,
                  "inflate flag offset");
    static_assert(sizeof(ZStream) == 0x2C, "z_stream layout");
    static_assert(offsetof(ZStream, state) == 0x1C, "z_stream state");
    static_assert(offsetof(ZStream, zfree) == 0x24, "z_stream zfree");
    static_assert(offsetof(ZStream, opaque) == 0x28, "z_stream opaque");
    static_assert(offsetof(InflateState, window) == 0x34, "state window");
    static_assert(sizeof(shared_iat) == 4096, "shared IAT size");

    fs_storage[0] = fs_head;
    if (test_install_fs(fs_storage) != 0 || !fs_restored()) return 1;

    *reinterpret_cast<rr::vfs::FreeFn*>(shared_iat + 0x3A4) = observed_free;
    rr::vfs::free_storage = observed_free;
    rr::vfs::stream_release = observed_stream_release;

    if (null_record_case() != 0) return 2;

    static const Case cases[] = {
        // storage absent: return -102, touch nothing
        { 1u, 0, 0, 0x00000000u, 0, 0, 0, 0 },
        // flag clear: buffer free then storage free, no helper call
        { 2u, 1, 1, 0x00000000u, 0, 0, 0, 0 },
        { 3u, 1, 0, 0x00000000u, 0, 0, 0, 0 },
        // helper observable through zfree: window present / absent
        { 4u, 1, 1, 0x00000001u, 1, 1, 1, 0 },
        { 5u, 1, 1, 0x00000001u, 1, 1, 0, 0 },
        // helper inert because state or zfree is null
        { 6u, 1, 0, 0x00000001u, 0, 1, 1, 0 },
        { 7u, 1, 1, 0x00000001u, 1, 0, 1, 0 },
        // high-bit and all-ones flags are still non-zero
        { 8u, 1, 1, 0x80000000u, 1, 1, 1, 0 },
        { 9u, 1, 0, 0xFFFFFFFFu, 1, 1, 0, 0 },
        // free(buffer) sets the flag: the branch must reload it
        { 10u, 1, 1, 0x00000000u, 1, 1, 1, 1 },
        // mutation cannot fire on a null buffer pointer
        { 11u, 1, 0, 0x00000000u, 1, 1, 1, 1 },
        { 12u, 1, 1, 0x12345678u, 1, 1, 1, 0 }
    };

    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const int result = run_case(cases[i]);
        if (result != 0) return 10 + static_cast<int>(i) * 20 + result;
    }

    if (!fs_restored()) return 300;

    // Only the free slot may change in the 4096-byte shared IAT fixture.
    for (unsigned i = 0; i < sizeof(shared_iat); ++i) {
        if (i >= 0x3A4 && i < 0x3A8) continue;
        if (shared_iat[i] != 0) return 301;
    }
    if (*reinterpret_cast<rr::vfs::FreeFn*>(shared_iat + 0x3A4) !=
        observed_free) return 302;
    if (rr::vfs::free_storage != observed_free) return 303;
    if (rr::vfs::stream_release != observed_stream_release) return 304;

    const char message[] =
        "vfs-record-storage-release: 12 cases + null passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
