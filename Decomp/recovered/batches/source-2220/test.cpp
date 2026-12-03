#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using namespace riff;

// Accepted original oracle: a separate destructor at 0x4533a0 is linked by the
// trusted stage.  This test only exercises the assigned 0x453310 thunk.
extern "C" ResourceInstance* RIFF_THISCALL
original_resource_instance_deleting_destructor_thunk(
    ResourceInstanceSecondary*, uint32_t);

// Accepted reference helper at 0x4533a0, bound only by this test.
extern "C" void RIFF_THISCALL
original_resource_instance_destructor(ResourceInstance*);

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// The assigned original reads its delete callback through the PE import slot
// 0x92d4b0.  The shared-IAT fixture supplies that slot as test-owned data.
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4)));
unsigned char shared_globals[0x1f000]
    __attribute__((section(".shared_globals"), used, aligned(4)));
uint32_t shared_cookie
    __attribute__((section(".shared_cookie"), used, aligned(4)));

struct PoolRecord {
    uint32_t name_offset;
    uint32_t references;
};

// Prefix observed by the accepted destructor/getter helpers.  Only +0x04 (the
// handle-to-dense map) and +0x28 (the 8-byte record array) are read here.
struct ResourcePool {
    uint32_t unknown0;          // +0x00
    int16_t* handle_to_dense;   // +0x04
    uint32_t padding[8];        // +0x08..+0x27
    PoolRecord* records;        // +0x28
    uint32_t tail;              // +0x2c
};
static_assert(offsetof(ResourcePool, records) == 0x28,
              "record pointer offset used by the original destructor");

struct Fixture {
    uint32_t guard_before[2];
    ResourceInstance object;
    uint32_t guard_after[2];
    ResourcePool pool;
    int16_t map[8];
    PoolRecord records[8];
    uint32_t guard_tail;
};

static int32_t shared_offsets[4];
static Fixture* active;
static unsigned delete_calls;
static unsigned delete_errors;
static uint32_t delete_mode;
static uint32_t expected_slot_at_delete;
static int32_t expected_record_index;
static uint32_t observed_primary;
static uint32_t observed_secondary;
static uint32_t observed_slot;
static uint32_t observed_unknown0c;
static uint32_t observed_unknown10;
static uint32_t observed_record_ref;
static uint32_t fs_head;

static void RIFF_CDECL on_delete(void* p) {
    Fixture* const f = active;
    ++delete_calls;
    if (p != reinterpret_cast<void*>(&f->object)) {
        ++delete_errors;
        return;
    }
    observed_primary = f->object.primary_vtable_address;
    observed_secondary = f->object.secondary.vtable_address;
    observed_slot = static_cast<uint32_t>(f->object.slot);
    observed_unknown0c = f->object.unknown_0c;
    observed_unknown10 = f->object.unknown_10;
    if (expected_record_index >= 0)
        observed_record_ref = f->records[expected_record_index].references;
    else
        observed_record_ref = 0;

    // Independent check of the destructor side effects visible at delete time.
    if (observed_primary != 0x009fa558u || observed_secondary != 0x00ba20bcu ||
        observed_slot != expected_slot_at_delete)
        ++delete_errors;

    if (delete_mode == 1) {
        f->object.primary_vtable_address = 0x11111111u;
        f->object.slot = 0x22222222;
        f->object.unknown_0c = 0x33333333u;
    } else if (delete_mode == 2) {
        f->object.secondary.vtable_address = 0x44444444u;
        f->object.unknown_10 = 0x55555555u;
    } else if (delete_mode == 3) {
        f->object.virtual_base_offsets = 0;
    }
}

static void initialize(Fixture& f, int32_t slot, uint32_t initial_ref) {
    unsigned char* const bytes = reinterpret_cast<unsigned char*>(&f);
    for (unsigned i = 0; i < sizeof(f); ++i)
        bytes[i] = 0xa5;

    f.guard_before[0] = 0x10203040u;
    f.guard_before[1] = 0x50607080u;

    f.object.primary_vtable_address = 0x00cafebabeu;
    f.object.virtual_base_offsets = shared_offsets;
    f.object.slot = slot;
    f.object.unknown_0c = 0x13572468u;
    f.object.unknown_10 = 0x24681357u;
    f.object.secondary.vtable_address = 0x00deadbeefu;

    f.guard_after[0] = 0x90a0b0c0u;
    f.guard_after[1] = 0xd0e0f001u;

    f.pool.unknown0 = 0x1234abcdu;
    f.pool.handle_to_dense = f.map;
    for (unsigned i = 0; i < 8; ++i)
        f.pool.padding[i] = 0x31415926u + i;
    f.pool.records = f.records;
    f.pool.tail = 0x27182818u;

    for (unsigned i = 0; i < 8; ++i) {
        f.map[i] = static_cast<int16_t>(i);
        f.records[i].name_offset = 0x55667788u + i;
        f.records[i].references = 0x77777770u + i;
    }
    if (slot >= 0 && slot < 8)
        f.records[slot].references = initial_ref;

    f.guard_tail = 0xaabbccddu;
}

static void bind_pool(Fixture& f) {
    *reinterpret_cast<ResourcePool**>(shared_globals + 0x1d3d8) = &f.pool;
}

static bool same_object(const ResourceInstance& a, const ResourceInstance& b) {
    return a.primary_vtable_address == b.primary_vtable_address &&
           a.virtual_base_offsets == b.virtual_base_offsets &&
           a.slot == b.slot &&
           a.unknown_0c == b.unknown_0c &&
           a.unknown_10 == b.unknown_10 &&
           a.secondary.vtable_address == b.secondary.vtable_address;
}

static bool same_fixture(const Fixture& a, const Fixture& b) {
    if (a.guard_before[0] != b.guard_before[0] ||
        a.guard_before[1] != b.guard_before[1] ||
        a.guard_after[0] != b.guard_after[0] ||
        a.guard_after[1] != b.guard_after[1] ||
        a.guard_tail != b.guard_tail)
        return false;
    if (!same_object(a.object, b.object))
        return false;
    if (a.pool.unknown0 != b.pool.unknown0 ||
        a.pool.handle_to_dense != a.map ||
        b.pool.handle_to_dense != b.map ||
        a.pool.records != a.records ||
        b.pool.records != b.records ||
        a.pool.tail != b.pool.tail)
        return false;
    for (unsigned i = 0; i < 8; ++i)
        if (a.pool.padding[i] != b.pool.padding[i])
            return false;
    for (unsigned i = 0; i < 8; ++i)
        if (a.map[i] != b.map[i] ||
            a.records[i].name_offset != b.records[i].name_offset ||
            a.records[i].references != b.records[i].references)
            return false;
    return true;
}

static bool same_log(unsigned calls_a, unsigned errors_a,
                     uint32_t p_a, uint32_t s_a, uint32_t slot_a,
                     uint32_t u0_a, uint32_t u1_a, uint32_t ref_a,
                     unsigned calls_b, unsigned errors_b,
                     uint32_t p_b, uint32_t s_b, uint32_t slot_b,
                     uint32_t u0_b, uint32_t u1_b, uint32_t ref_b) {
    return calls_a == calls_b && errors_a == errors_b &&
           p_a == p_b && s_a == s_b && slot_a == slot_b &&
           u0_a == u0_b && u1_a == u1_b && ref_a == ref_b;
}

static int run_case(int32_t slot, uint32_t initial_ref,
                    uint32_t flags, uint32_t mode) {
    Fixture a;
    Fixture b;
    initialize(a, slot, initial_ref);
    initialize(b, slot, initial_ref);

    shared_offsets[0] = 0x76543210;
    shared_offsets[1] = 0x10;
    shared_offsets[2] = 0x11111111;
    shared_offsets[3] = 0x22222222;

    const int32_t record_index = (slot >= 0 && slot < 8) ? slot : -1;
    expected_slot_at_delete = (slot >= 0) ? 0xffffffffu : static_cast<uint32_t>(slot);
    expected_record_index = record_index;
    delete_mode = mode;

    // Original oracle.
    bind_pool(a);
    active = &a;
    delete_calls = 0;
    delete_errors = 0;
    observed_primary = observed_secondary = observed_slot = 0;
    observed_unknown0c = observed_unknown10 = observed_record_ref = 0;

    ResourceInstance* const ra =
        original_resource_instance_deleting_destructor_thunk(&a.object.secondary, flags);

    const unsigned calls_a = delete_calls;
    const unsigned errors_a = delete_errors;
    const uint32_t p_a = observed_primary;
    const uint32_t s_a = observed_secondary;
    const uint32_t slot_a = observed_slot;
    const uint32_t u0_a = observed_unknown0c;
    const uint32_t u1_a = observed_unknown10;
    const uint32_t ref_a = observed_record_ref;

    if (ra != &a.object)
        return 1;
    if (errors_a != 0)
        return 2;
    if (calls_a != (flags & 1u))
        return 3;
    if (test_get_fs_head() != fs_head)
        return 4;
    if (*reinterpret_cast<ResourcePool**>(shared_globals + 0x1d3d8) != &a.pool)
        return 5;

    // Independent final-state checks (before callback mutations are considered).
    if (mode == 0) {
        if (a.object.primary_vtable_address != 0x009fa558u ||
            a.object.secondary.vtable_address != 0x00ba20bcu ||
            a.object.virtual_base_offsets != shared_offsets ||
            a.object.unknown_0c != 0x13572468u ||
            a.object.unknown_10 != 0x24681357u)
            return 6;
        if (slot >= 0) {
            if (a.object.slot != -1)
                return 7;
            if (a.records[record_index].references != initial_ref - 1u)
                return 8;
        } else {
            if (a.object.slot != slot)
                return 9;
        }
    }

    // Recovered method.
    bind_pool(b);
    active = &b;
    delete_calls = 0;
    delete_errors = 0;
    observed_primary = observed_secondary = observed_slot = 0;
    observed_unknown0c = observed_unknown10 = observed_record_ref = 0;

    ResourceInstance* const rb = b.object.secondary.scalar_deleting_destructor(flags);

    if (rb != &b.object)
        return 10;
    if (delete_errors != 0)
        return 11;
    if (delete_calls != (flags & 1u))
        return 12;
    if (test_get_fs_head() != fs_head)
        return 13;
    if (*reinterpret_cast<ResourcePool**>(shared_globals + 0x1d3d8) != &b.pool)
        return 14;
    if (!same_log(calls_a, errors_a, p_a, s_a, slot_a, u0_a, u1_a, ref_a,
                  delete_calls, delete_errors, observed_primary, observed_secondary,
                  observed_slot, observed_unknown0c, observed_unknown10,
                  observed_record_ref))
        return 15;
    if (!same_fixture(a, b))
        return 16;

    return 0;
}

extern "C" int test_main() {
    static uint32_t fs[8];
    fs[0] = 0x13572468u;
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0])
        return 100;
    fs_head = fs[0];
    shared_cookie = 0x31415926u;

    *reinterpret_cast<DeleteImport*>(shared_iat + 0x4b0) = on_delete;
    resource_instance_delete = on_delete;
    resource_instance_destructor = original_resource_instance_destructor;

    const int32_t slots[] = { -32768, -2, -1, 0, 1, 7 };
    const uint32_t refs[] = { 0u, 2u, 3u, 0x80000000u, 0xffffffffu };
    const uint32_t modes[] = { 0u, 1u, 2u, 3u };

    for (unsigned s = 0; s < sizeof(slots) / sizeof(slots[0]); ++s)
        for (unsigned r = 0; r < sizeof(refs) / sizeof(refs[0]); ++r)
            for (unsigned m = 0; m < sizeof(modes) / sizeof(modes[0]); ++m)
                for (unsigned low = 0; low < 256; ++low) {
                    uint32_t flags = low;
                    if (low & 2u) flags |= 0xffffff00u;
                    const int rc = run_case(slots[s], refs[r], flags, modes[m]);
                    if (rc != 0)
                        return 200 + rc;
                }

    test_write("resource instance deleting destructor thunk comparisons passed\n", 63);
    return 0;
}
