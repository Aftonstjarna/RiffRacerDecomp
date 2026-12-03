#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using namespace riff;

// Accepted oracle for the assigned routine at original VA 0x43ed80.
extern "C" void RIFF_THISCALL
original_worker_reference_vector_storage_release(
    WorkerReferenceVectorStorage* storage);

// Accepted reference helper at original VA 0x43ee20, linked by the trusted
// stage and used by both original and recovered target calls.
extern "C" void RIFF_STDCALL
original_worker_view_pointer_range_destroy(WorkerView** first,
                                           WorkerView** last);

// Test binding for the accepted helper: the recovered implementation calls
// this namespace entry directly, and it forwards to the original oracle.
namespace riff {
void RIFF_STDCALL worker_view_pointer_range_destroy(WorkerView** first,
                                                    WorkerView** last) {
    original_worker_view_pointer_range_destroy(first, last);
}
} // namespace riff

extern "C" void test_write(const char*, unsigned);

// The original target reads operator delete through PE IAT slot 0x92d4b0.
// The audited shared-IAT fixture is test-owned data; only that slot is used.
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4)));

typedef void (RIFF_THISCALL *ViewDestroy)(struct CountedView*, unsigned);

struct ViewTable {
    void* unknown;
    int32_t counted_offset;
};

struct CountedViewTable {
    ViewDestroy destroy;
};

struct CountedView {
    CountedViewTable* table;
    uint32_t references;
};

namespace riff {
struct WorkerView {
    ViewTable* table;
};
} // namespace riff
using riff::WorkerView;

struct Entity {
    WorkerView view;
    CountedView counted;
};

struct Fixture {
    uint32_t guard_before[2];
    WorkerReferenceVectorStorage storage;
    uint32_t guard_middle[2];
    Entity entities[6];
    uint32_t guard_entities[2];
    WorkerView* slots[8];
    WorkerView* alternate_slots[4];
    uint32_t guard_after[2];
};

struct Log {
    unsigned destroy_calls;
    unsigned destroy_id[16];
    unsigned destroy_flag[16];
    unsigned delete_calls;
    void* delete_pointer;
    unsigned destroys_at_delete;
    WorkerView** begin_seen_by_delete;
    WorkerView** end_seen_by_delete;
    WorkerView** capacity_seen_by_delete;
};

static Fixture fixture;
static ViewTable view_table;
static CountedViewTable counted_table;
static Log log;
static unsigned helper_mutation;
static unsigned delete_mutation;
static unsigned delete_mutation_applied;

static void fill_bytes(void* destination, unsigned size, unsigned seed) {
    unsigned char* bytes = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < size; ++i)
        bytes[i] = static_cast<unsigned char>(seed + i * 37u);
}

static void copy_bytes(void* destination, const void* source, unsigned size) {
    unsigned char* out = static_cast<unsigned char*>(destination);
    const unsigned char* in = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < size; ++i)
        out[i] = in[i];
}

static int same_bytes(const void* a, const void* b, unsigned size) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < size; ++i)
        if (x[i] != y[i])
            return 0;
    return 1;
}

static unsigned identify_counted(const CountedView* p) {
    for (unsigned i = 0; i < 6; ++i)
        if (p == &fixture.entities[i].counted)
            return i;
    return 99;
}

static void RIFF_THISCALL record_destroy(CountedView* p, unsigned flag) {
    const unsigned call = log.destroy_calls++;
    if (call < 16) {
        log.destroy_id[call] = identify_counted(p);
        log.destroy_flag[call] = flag;
    }

    // Only the first helper callback mutates the storage header.  The helper
    // already captured its begin/end arguments, so this observes the target's
    // reload of begin before deletion.
    if (call == 0 && helper_mutation == 1) {
        fixture.storage.begin = fixture.alternate_slots + 1;
        fixture.storage.end = fixture.alternate_slots + 3;
        fixture.storage.capacity = fixture.alternate_slots + 4;
    } else if (call == 0 && helper_mutation == 2) {
        fixture.storage.begin = 0;
        fixture.storage.end = reinterpret_cast<WorkerView**>(0x13572468u);
        fixture.storage.capacity =
            reinterpret_cast<WorkerView**>(0x24681357u);
    } else if (call == 0 && helper_mutation == 3) {
        fixture.storage.end = reinterpret_cast<WorkerView**>(0x31415926u);
        fixture.storage.capacity =
            reinterpret_cast<WorkerView**>(0x27182818u);
    }
}

static void RIFF_CDECL audited_delete(void* p) {
    ++log.delete_calls;
    log.delete_pointer = p;
    log.destroys_at_delete = log.destroy_calls;
    log.begin_seen_by_delete = fixture.storage.begin;
    log.end_seen_by_delete = fixture.storage.end;
    log.capacity_seen_by_delete = fixture.storage.capacity;

    // The original resets every vector word after operator delete returns, so
    // mutations made here must be overwritten by the target afterwards.
    if (delete_mutation == 1) {
        fixture.storage.begin = reinterpret_cast<WorkerView**>(0x10203040u);
        fixture.storage.end = reinterpret_cast<WorkerView**>(0x50607080u);
        fixture.storage.capacity =
            reinterpret_cast<WorkerView**>(0x90a0b0c0u);
        ++delete_mutation_applied;
    }
}

static void initialize_fixture(unsigned scenario) {
    fill_bytes(&fixture, sizeof(fixture), 0x51u + scenario * 19u);

    view_table.unknown = reinterpret_cast<void*>(0x11223344u);
    view_table.counted_offset = static_cast<int32_t>(offsetof(Entity, counted));
    counted_table.destroy = record_destroy;

    for (unsigned i = 0; i < 6; ++i) {
        fixture.entities[i].view.table = &view_table;
        fixture.entities[i].counted.table = &counted_table;
        fixture.entities[i].counted.references =
            (i == 0) ? 1u : (i == 1) ? 2u : (i == 2) ? 0u :
            (i == 3) ? 3u : (i == 4) ? 1u : 4u;
    }

    // Slot 1 is a null pointer, slot 3 repeats entity 1, and slots 6/7 are
    // outside the usual ranges to detect an accidental capacity-sized walk.
    fixture.slots[0] = &fixture.entities[0].view;
    fixture.slots[1] = 0;
    fixture.slots[2] = &fixture.entities[1].view;
    fixture.slots[3] = &fixture.entities[1].view;
    fixture.slots[4] = &fixture.entities[2].view;
    fixture.slots[5] = &fixture.entities[3].view;
    fixture.slots[6] = &fixture.entities[4].view;
    fixture.slots[7] = &fixture.entities[5].view;

    fixture.alternate_slots[0] = &fixture.entities[3].view;
    fixture.alternate_slots[1] = &fixture.entities[4].view;
    fixture.alternate_slots[2] = &fixture.entities[5].view;
    fixture.alternate_slots[3] = 0;

    fixture.guard_before[0] = 0xa1b2c3d4u;
    fixture.guard_before[1] = 0x55667788u;
    fixture.guard_middle[0] = 0x99aabbccu;
    fixture.guard_middle[1] = 0xddeeff00u;
    fixture.guard_entities[0] = 0x0badf00du;
    fixture.guard_entities[1] = 0x1234abcdu;
    fixture.guard_after[0] = 0x0fedcba9u;
    fixture.guard_after[1] = 0x87654321u;

    WorkerView** begin = 0;
    WorkerView** end = 0;
    WorkerView** capacity = 0;
    helper_mutation = 0;
    delete_mutation = 0;

    switch (scenario) {
    case 0: // ordinary nonempty range, capacity beyond end
        begin = fixture.slots + 1;
        end = fixture.slots + 5;
        capacity = fixture.slots + 7;
        break;
    case 1: // nonnull empty range still deletes storage and clears fields
        begin = fixture.slots + 2;
        end = fixture.slots + 2;
        capacity = fixture.slots + 6;
        break;
    case 2: // null begin leaves end and capacity completely untouched
        begin = 0;
        end = fixture.slots + 3;
        capacity = fixture.slots + 6;
        break;
    case 3: // null begin and zero later words
        begin = 0;
        end = 0;
        capacity = 0;
        break;
    case 4: // helper callback replaces begin; delete must reload it
        begin = fixture.slots;
        end = fixture.slots + 6;
        capacity = fixture.slots + 8;
        helper_mutation = 1;
        break;
    case 5: // helper callback clears begin; delete still receives null
        begin = fixture.slots;
        end = fixture.slots + 3;
        capacity = fixture.slots + 4;
        helper_mutation = 2;
        break;
    case 6: // delete callback mutates header; target clears it afterwards
        begin = fixture.slots + 4;
        end = fixture.slots + 7;
        capacity = fixture.slots + 8;
        delete_mutation = 1;
        break;
    case 7: // full range with null and repeated view pointers
        begin = fixture.slots;
        end = fixture.slots + 8;
        capacity = fixture.slots + 8;
        break;
    case 8: // capacity lies before end; still irrelevant to the walk
        begin = fixture.slots + 5;
        end = fixture.slots + 7;
        capacity = fixture.slots + 4;
        break;
    case 9: // helper changes only end/capacity; delete uses unchanged begin
        begin = fixture.slots + 5;
        end = fixture.slots + 7;
        capacity = fixture.slots + 8;
        helper_mutation = 3;
        break;
    default:
        begin = fixture.slots;
        end = fixture.slots;
        capacity = fixture.slots;
        break;
    }

    fixture.storage.begin = begin;
    fixture.storage.end = end;
    fixture.storage.capacity = capacity;

    fill_bytes(&log, sizeof(log), 0x93u + scenario * 7u);
    log.destroy_calls = 0;
    log.delete_calls = 0;
    log.delete_pointer = 0;
    log.destroys_at_delete = 0;
    log.begin_seen_by_delete = 0;
    log.end_seen_by_delete = 0;
    log.capacity_seen_by_delete = 0;
    delete_mutation_applied = 0;
}

static Fixture saved_fixture;
static Log saved_log;

static void run_target(int original) {
    if (original)
        original_worker_reference_vector_storage_release(&fixture.storage);
    else
        fixture.storage.release();
}

static int check_common(unsigned scenario, const Log& actual,
                        const Log& expected) {
    if (actual.destroy_calls != expected.destroy_calls ||
        actual.delete_calls != expected.delete_calls ||
        actual.delete_pointer != expected.delete_pointer ||
        actual.destroys_at_delete != expected.destroys_at_delete ||
        actual.begin_seen_by_delete != expected.begin_seen_by_delete ||
        actual.end_seen_by_delete != expected.end_seen_by_delete ||
        actual.capacity_seen_by_delete != expected.capacity_seen_by_delete)
        return 1;

    for (unsigned i = 0; i < 16; ++i)
        if (actual.destroy_id[i] != expected.destroy_id[i] ||
            actual.destroy_flag[i] != expected.destroy_flag[i])
            return 2;

    // Deletion is always after the complete range walk when it happens, and
    // the virtual destroy callbacks always pass argument 1.
    if (actual.delete_calls == 1 &&
        actual.destroys_at_delete != actual.destroy_calls)
        return 3;
    for (unsigned i = 0; i < actual.destroy_calls && i < 16; ++i)
        if (actual.destroy_flag[i] != 1u)
            return 4;

    // Independent, scenario-specific expectations.
    if (scenario == 0) {
        if (actual.destroy_calls != 1 || actual.delete_calls != 1)
            return 5;
        if (actual.delete_pointer != fixture.slots + 1)
            return 6;
        if (actual.destroy_id[0] != 1)
            return 7;
    } else if (scenario == 1) {
        if (actual.destroy_calls != 0 || actual.delete_calls != 1)
            return 8;
        if (actual.delete_pointer != fixture.slots + 2)
            return 9;
    } else if (scenario == 2 || scenario == 3) {
        if (actual.destroy_calls != 0 || actual.delete_calls != 0)
            return 10;
    } else if (scenario == 4) {
        if (actual.destroy_calls != 2 || actual.delete_calls != 1)
            return 11;
        if (actual.delete_pointer != fixture.alternate_slots + 1)
            return 12;
        if (actual.destroy_id[0] != 0 || actual.destroy_id[1] != 1)
            return 32;
        if (actual.begin_seen_by_delete != fixture.alternate_slots + 1 ||
            actual.end_seen_by_delete != fixture.alternate_slots + 3)
            return 13;
    } else if (scenario == 5) {
        if (actual.destroy_calls != 1 || actual.delete_calls != 1)
            return 14;
        if (actual.delete_pointer != 0)
            return 15;
        if (actual.destroy_id[0] != 0)
            return 33;
    } else if (scenario == 6) {
        if (actual.destroy_calls != 1 || actual.delete_calls != 1)
            return 16;
        if (actual.destroy_id[0] != 4)
            return 34;
        if (actual.delete_pointer != fixture.slots + 4)
            return 17;
        if (actual.begin_seen_by_delete != fixture.slots + 4 ||
            actual.end_seen_by_delete != fixture.slots + 7 ||
            actual.capacity_seen_by_delete != fixture.slots + 8)
            return 18;
        if (delete_mutation_applied != 1)
            return 19;
    } else if (scenario == 7) {
        if (actual.destroy_calls != 3 || actual.delete_calls != 1)
            return 20;
        if (actual.delete_pointer != fixture.slots)
            return 21;
        if (actual.destroy_id[0] != 0 || actual.destroy_id[1] != 1 ||
            actual.destroy_id[2] != 4)
            return 35;
    } else if (scenario == 8) {
        if (actual.destroy_calls != 1 || actual.delete_calls != 1)
            return 22;
        if (actual.delete_pointer != fixture.slots + 5)
            return 23;
    } else if (scenario == 9) {
        if (actual.destroy_calls != 1 || actual.delete_calls != 1)
            return 24;
        if (actual.delete_pointer != fixture.slots + 5)
            return 25;
        if (actual.begin_seen_by_delete != fixture.slots + 5)
            return 26;
    } else {
        return 27;
    }

    // Final header state: either untouched for a null begin, or all zero.
    if (scenario == 2) {
        if (fixture.storage.begin != 0 ||
            fixture.storage.end != fixture.slots + 3 ||
            fixture.storage.capacity != fixture.slots + 6)
            return 28;
    } else if (scenario == 3) {
        if (fixture.storage.begin != 0 || fixture.storage.end != 0 ||
            fixture.storage.capacity != 0)
            return 29;
    } else {
        if (fixture.storage.begin != 0 || fixture.storage.end != 0 ||
            fixture.storage.capacity != 0)
            return 30;
        if (delete_mutation == 1 && delete_mutation_applied != 1)
            return 31;
    }

    return 0;
}

static int run_case(unsigned scenario) {
    initialize_fixture(scenario);
    run_target(1);
    copy_bytes(&saved_fixture, &fixture, sizeof(fixture));
    saved_log = log;
    const unsigned saved_mutation = delete_mutation_applied;
    int result = check_common(scenario, saved_log, saved_log);
    if (result)
        return 100 + result;
    if (saved_mutation != delete_mutation_applied)
        return 140;

    initialize_fixture(scenario);
    run_target(0);
    if (!same_bytes(&saved_fixture, &fixture, sizeof(fixture)))
        return 200;
    result = check_common(scenario, log, saved_log);
    if (result)
        return 200 + result;
    if (saved_mutation != delete_mutation_applied)
        return 240;
    return 0;
}

extern "C" int test_main() {
    // Bind the port delete import and the original IAT slot to the same
    // audited callback used by the recovered implementation.
    worker_view_delete = &audited_delete;
    {
        DeleteImport const delete_slot = &audited_delete;
        copy_bytes(shared_iat + 0x4b0, &delete_slot, sizeof(delete_slot));
    }

    for (unsigned scenario = 0; scenario < 10; ++scenario) {
        const int result = run_case(scenario);
        if (result)
            return result;
    }

    test_write("10 worker reference vector release cases passed\n", 48);
    return 0;
}
