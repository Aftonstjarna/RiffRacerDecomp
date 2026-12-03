#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using namespace rr::resource;

// Accepted original oracle for the assigned routine at 0x4533a0.
extern "C" void RIFF_THISCALL original_resource_instance_destructor(ResourceInstance*);

// Accepted reference helpers used by the original routine and by the
// recovered implementation's port hooks.
extern "C" void* RIFF_CDECL original_worker_resource_singleton_58_get();
extern "C" void RIFF_THISCALL original_resource_handle_remove(IndexPool*, int32_t);

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// Exact-size, non-executable test fixtures.  The original getter and removal
// helper read the singleton pointer at 0xc0d3d8 and the arena pointer at
// 0xbfcb38, both inside .shared_globals; they also use the security cookie.
unsigned char shared_globals[0x1f000]
    __attribute__((section(".shared_globals"), used, aligned(4)));
uint32_t shared_cookie
    __attribute__((section(".shared_cookie"), used, aligned(4)));

static unsigned getter_calls;
static unsigned remove_calls;
static uint32_t fs_head;

namespace rr {
namespace resource {

// Port hook for the original getter at 0x4171e0.  Calling the accepted helper
// keeps the dependency behavior genuine instead of inventing manager creation.
PoolSingleton* RIFF_CDECL worker_resource_pool_get() {
    ++getter_calls;
    return reinterpret_cast<PoolSingleton*>(original_worker_resource_singleton_58_get());
}

// Port hook for the thiscall removal helper at 0x41c090.
void IndexPool::remove(int32_t handle) {
    ++remove_calls;
    original_resource_handle_remove(this, handle);
}

} // namespace resource
} // namespace rr

static void fill_bytes(void* destination, unsigned size, uint8_t value) {
    uint8_t* bytes = static_cast<uint8_t*>(destination);
    for (unsigned i = 0; i < size; ++i)
        bytes[i] = value;
}

static void copy_bytes(void* destination, const void* source, unsigned size) {
    uint8_t* dst = static_cast<uint8_t*>(destination);
    const uint8_t* src = static_cast<const uint8_t*>(source);
    for (unsigned i = 0; i < size; ++i)
        dst[i] = src[i];
}

static bool equal_bytes(const void* a, const void* b, unsigned size) {
    const uint8_t* x = static_cast<const uint8_t*>(a);
    const uint8_t* y = static_cast<const uint8_t*>(b);
    for (unsigned i = 0; i < size; ++i)
        if (x[i] != y[i])
            return false;
    return true;
}

static const unsigned kObjectOffset = 0x20;
static const unsigned kMapCount = 8;
static const unsigned kRecordCount = 8;
static const unsigned kFreeCount = 8;
static const unsigned kArenaCount = 8;

struct Fixture {
    alignas(16) uint32_t head_guard[8];
    alignas(16) uint8_t object_area[0x100];
    uint32_t object_guard[8];
    PoolSingleton singleton;
    uint32_t singleton_guard;
    int16_t map[kMapCount];
    int16_t inverse[kMapCount];
    int16_t free_handles[kFreeCount];
    PoolRecord records[kRecordCount];
    uint32_t arena[kArenaCount];
    int32_t offsets[4];
    uint32_t tail_guard[8];
};

static ResourceInstance* object(Fixture& fixture) {
    return reinterpret_cast<ResourceInstance*>(fixture.object_area + kObjectOffset);
}

static void bind_fixture(Fixture& fixture) {
    *reinterpret_cast<PoolSingleton**>(shared_globals + 0x1d3d8) =
        &fixture.singleton;
    *reinterpret_cast<uint32_t**>(shared_globals + 0xcb38) = fixture.arena;
}

static void initialize(Fixture& fixture, int32_t handle, uint32_t references,
                       int live_count, int dense, int32_t displacement) {
    fill_bytes(&fixture, sizeof fixture, 0xa5);

    for (unsigned i = 0; i < 8; ++i) {
        fixture.head_guard[i] = 0x11110000u + i;
        fixture.object_guard[i] = 0x22220000u + i;
        fixture.tail_guard[i] = 0x44440000u + i;
    }
    fixture.singleton_guard = 0xabcdef01u;

    ResourceInstance* instance = object(fixture);
    instance->primary_vtable_address = 0x00cafebabeu;
    instance->virtual_base_offsets = fixture.offsets;
    instance->slot = handle;
    instance->unknown_0c = 0x13572468u;
    instance->unknown_10 = 0x24681357u;
    instance->secondary_vtable_address = 0x00deadbeefu;
    for (unsigned i = 0; i < sizeof instance->tail; ++i)
        instance->tail[i] = static_cast<uint8_t>(0x40u + i);

    fixture.offsets[0] = 0x01020304;
    fixture.offsets[1] = displacement;
    fixture.offsets[2] = 0x11223344;
    fixture.offsets[3] = 0x55667788;

    fixture.singleton.unknown_prefix = 0x1234abcdu;
    for (unsigned i = 0; i < sizeof fixture.singleton.trailing; ++i)
        fixture.singleton.trailing[i] = static_cast<uint8_t>(0x60u + i);

    IndexPool& pool = fixture.singleton.pool;
    pool.handle_to_dense = fixture.map;
    pool.handle_to_dense_end = fixture.map + kMapCount;
    pool.handle_to_dense_capacity = fixture.map + kMapCount;
    pool.dense_to_handle = fixture.inverse;
    pool.dense_to_handle_end = fixture.inverse + live_count;
    pool.dense_to_handle_capacity = fixture.inverse + kMapCount;
    pool.free_handles = fixture.free_handles;
    pool.free_handles_end = fixture.free_handles;
    pool.free_handles_capacity = fixture.free_handles + kFreeCount;
    pool.records = fixture.records;
    pool.records_end = fixture.records + live_count;
    pool.records_capacity = fixture.records + kRecordCount;
    pool.live_count = static_cast<int16_t>(live_count);

    for (unsigned i = 0; i < kMapCount; ++i) {
        fixture.map[i] = (i < static_cast<unsigned>(live_count))
                             ? static_cast<int16_t>(i)
                             : static_cast<int16_t>(dense);
        fixture.inverse[i] = static_cast<int16_t>(i);
    }
    for (unsigned i = 0; i < kFreeCount; ++i)
        fixture.free_handles[i] = static_cast<int16_t>(0x7000 + i);
    for (unsigned i = 0; i < kRecordCount; ++i) {
        fixture.records[i].name_offset = 0;
        fixture.records[i].references = 0x55550000u + i;
    }
    fixture.records[dense].references = references;

    for (unsigned i = 0; i < kArenaCount; ++i)
        fixture.arena[i] = 0x33330000u + i;
    fixture.arena[0] = 0x80000001u;
    fixture.arena[1] = 0; // empty C string at arena + 4
    fixture.arena[2] = 0x4000bfffu;
}

static int check_common(Fixture& fixture, ResourceInstance* instance,
                        int32_t handle, int live_count, int dense,
                        int32_t displacement, bool expect_removal,
                        uint32_t references) {
    if (instance->primary_vtable_address != 0x009fa558u)
        return 1;
    if (instance->secondary_vtable_address != 0x00ba20bcu)
        return 2;
    if (instance->slot != (handle >= 0 ? -1 : handle))
        return 3;
    if (instance->virtual_base_offsets != fixture.offsets)
        return 4;
    if (instance->unknown_0c != 0x13572468u ||
        instance->unknown_10 != 0x24681357u)
        return 5;

    const uintptr_t target = reinterpret_cast<uintptr_t>(instance) + 4u +
                             static_cast<uint32_t>(displacement);
    const uint32_t expected_target =
        (target == reinterpret_cast<uintptr_t>(&instance->secondary_vtable_address))
            ? 0x00ba20bcu
            : 0x009fa50cu;
    if (*reinterpret_cast<const uint32_t*>(target) != expected_target)
        return 6;

    for (unsigned i = 0; i < 8; ++i) {
        if (fixture.head_guard[i] != 0x11110000u + i)
            return 7;
        if (fixture.object_guard[i] != 0x22220000u + i)
            return 8;
        if (fixture.tail_guard[i] != 0x44440000u + i)
            return 9;
    }
    if (fixture.singleton_guard != 0xabcdef01u)
        return 10;
    if (fixture.offsets[0] != 0x01020304 ||
        fixture.offsets[2] != 0x11223344 ||
        fixture.offsets[3] != 0x55667788)
        return 11;

    IndexPool& pool = fixture.singleton.pool;
    if (handle < 0) {
        if (pool.live_count != live_count)
            return 12;
        if (pool.free_handles_end != pool.free_handles)
            return 13;
        if (fixture.records[dense].references != references)
            return 14;
    } else if (!expect_removal) {
        if (pool.live_count != live_count)
            return 15;
        if (pool.free_handles_end != pool.free_handles)
            return 16;
        if (fixture.records[dense].references != references - 1u)
            return 17;
    } else {
        if (pool.live_count != live_count - 1)
            return 18;
        if (pool.free_handles_end != pool.free_handles + 1)
            return 19;
        if (fixture.free_handles[0] != static_cast<int16_t>(handle))
            return 20;
        if (fixture.records[live_count - 1].references != 0u)
            return 21;
        if (fixture.records[live_count - 1].name_offset != 0u)
            return 22;
    }
    return 0;
}

static int run_case(int32_t handle, uint32_t references, int live_count,
                    int dense, int32_t displacement, bool expect_removal) {
    static Fixture fixture;
    static uint8_t initial[sizeof(Fixture)];
    static uint8_t original_bytes[sizeof(Fixture)];
    static uint8_t recovered_bytes[sizeof(Fixture)];

    initialize(fixture, handle, references, live_count, dense, displacement);
    copy_bytes(initial, &fixture, sizeof fixture);

    bind_fixture(fixture);
    getter_calls = 0;
    remove_calls = 0;
    original_resource_instance_destructor(object(fixture));
    if (test_get_fs_head() != fs_head)
        return 10;
    copy_bytes(original_bytes, &fixture, sizeof fixture);

    copy_bytes(&fixture, initial, sizeof fixture);
    bind_fixture(fixture);
    getter_calls = 0;
    remove_calls = 0;
    object(fixture)->destroy();
    if (test_get_fs_head() != fs_head)
        return 11;
    copy_bytes(recovered_bytes, &fixture, sizeof fixture);

    if (!equal_bytes(original_bytes, recovered_bytes, sizeof fixture))
        return 12;

    const unsigned expected_gets =
        (handle >= 0) ? (expect_removal ? 2u : 1u) : 0u;
    if (getter_calls != expected_gets)
        return 13;
    if (remove_calls != (expect_removal ? 1u : 0u))
        return 14;

    const int common = check_common(fixture, object(fixture), handle, live_count,
                                    dense, displacement, expect_removal,
                                    references);
    if (common != 0)
        return 20 + common;
    return 0;
}

extern "C" int test_main() {
    static uint32_t fs[8];
    fs[0] = 0x13572468u;
    if (test_install_fs(fs) != 0)
        return 1;
    if (test_get_fs_head() != fs[0])
        return 2;
    fs_head = fs[0];
    shared_cookie = 0x31415926u;

    int rc;

    // Negative handles skip the pool entirely, including INT32_MIN.
    rc = run_case(-1, 0x55550000u, 1, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(-2, 0xffffffffu, 1, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(static_cast<int32_t>(0x80000000u), 0, 1, 0, 0x10, false);
    if (rc) return 100 + rc;

    // Nonzero remaining counts take the decrement-and-clear path.
    rc = run_case(0, 2u, 1, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(0, 3u, 2, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(1, 2u, 2, 1, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(7, 2u, 8, 7, 0x10, false); if (rc) return 100 + rc;

    // Wrapping decrements: zero becomes 0xffffffff and 0x80000000 becomes
    // 0x7fffffff, so neither reaches the removal branch.
    rc = run_case(0, 0u, 1, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(0, 0x80000000u, 1, 0, 0x10, false); if (rc) return 100 + rc;
    rc = run_case(0, 0xffffffffu, 1, 0, 0x10, false); if (rc) return 100 + rc;

    // Reference count reaching zero calls the accepted removal helper.  The
    // first case removes the only live record; the others exercise transfer
    // of the last record into the hole and removal of a last live record.
    rc = run_case(0, 1u, 1, 0, 0x10, true); if (rc) return 100 + rc;
    rc = run_case(0, 1u, 2, 0, 0x10, true); if (rc) return 100 + rc;
    rc = run_case(1, 1u, 2, 1, 0x10, true); if (rc) return 100 + rc;
    rc = run_case(1, 1u, 3, 1, 0x10, true); if (rc) return 100 + rc;

    // Every removal position: removing a last live record and transferring
    // the last live record into each earlier hole.
    for (int live = 1; live <= 8; ++live) {
        for (int dense_index = 0; dense_index < live; ++dense_index) {
            rc = run_case(dense_index, 1u, live, dense_index, 0x10, true);
            if (rc) return 400 + rc;
        }
    }

    // Every handle value against every live-record count, with a remaining
    // count of two so the removal branch is not entered.
    for (int live = 1; live <= 8; ++live) {
        for (int handle_value = 0; handle_value < 8; ++handle_value) {
            const int dense_index = (handle_value < live) ? handle_value : 0;
            rc = run_case(handle_value, 2u, live, dense_index, 0x10, false);
            if (rc) return 500 + rc;
        }
    }

    // The vbtable displacement store is not hardwired to +0x14.  These
    // displacements land in the object's tail or the scratch area around it,
    // leaving the named fields and guards intact.
    const int32_t displacements[] = { 0x18, 0x20, 0x40, 0x60, -0x08, -0x10, -0x20 };
    for (unsigned i = 0; i < sizeof displacements / sizeof displacements[0]; ++i) {
        rc = run_case(0, 2u, 1, 0, displacements[i], false);
        if (rc) return 300 + rc;
    }
    rc = run_case(0, 1u, 1, 0, 0x18, true); if (rc) return 100 + rc;
    rc = run_case(static_cast<int32_t>(0x80000000u), 0, 1, 0, 0x18, false);
    if (rc) return 100 + rc;

    test_write("resource instance destructor comparisons passed\n", 48);
    return 0;
}
