#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

// Freestanding memory support (no 32-bit libc linked).
extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) {
        d[i] = s[i];
    }
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < count; ++i) {
        d[i] = static_cast<unsigned char>(value);
    }
    return destination;
}

extern "C" int test_install_fs(void* writable_storage);
extern "C" unsigned test_get_fs_head();

// Accepted original references linked at their original virtual addresses:
//   0x44bd30: ui-record20-growth-44bd30 (assigned target, 146 bytes)
//   0x44bc30: sprite-record-reserve-44bc30 (callee dependency, 245 bytes)
//   0x44bdd0: sprite-record-release-range (transitive dependency, 53 bytes)
//   0x44be90: sprite-record-copy-range (transitive dependency, 85 bytes)
extern "C" void __attribute__((thiscall))
original_ui_record20_growth_44bd30(UiRecord20Vector*, uint32_t);
extern "C" void __attribute__((thiscall))
original_sprite_record_reserve_44bc30(UiRecord20Vector*, uint32_t);

// Audited opt-in shared data fixtures (non-executable, exact declared sizes):
//   .shared_iat    at 0x92d000 (4096 bytes)
//   .shared_cookie at 0xbaabc0 (4 bytes)
extern "C" {
__attribute__((section(".shared_iat"), used, aligned(4)))
unsigned char shared_iat[4096];
__attribute__((section(".shared_cookie"), used, aligned(4)))
uint32_t shared_cookie = 0x1234abcdu;
}

namespace {

struct SpriteReferenceTable {
    uintptr_t unknown;
    intptr_t owner_offset;
};

struct SpriteReference {
    const SpriteReferenceTable* table;
};

struct SpriteOwner {
    virtual void RIFF_THISCALL dispose(unsigned flags) = 0;
    uint32_t count;
};

struct TestOwner : SpriteOwner {
    uint32_t id;
    void RIFF_THISCALL dispose(unsigned flags);
};

struct TestObject {
    SpriteReference ref;
    uint32_t gap[2];
    TestOwner owner;
    uint32_t tail;
};

struct TestRecord {
    SpriteReference* reference;
    uint32_t field04;
    uint32_t field08;
    uint32_t field0c;
    uint8_t field10;
    uint8_t padding[3];
};

enum {
    kOldCapacity = 16,
    kPoolBytes = 4096,
    kMaxEvents = 64
};

struct Event {
    uint32_t kind; // 1 = new, 2 = delete, 3 = dispose
    uint32_t a;
    uint32_t b;
    uint32_t c;
};

// One static workspace is reset identically before the original and recovered
// runs so both executions operate on identical 32-bit virtual addresses.
struct Workspace {
    uint32_t guard_head;
    UiRecord20Vector vec;
    uint32_t guard_vec;
    SpriteReferenceTable table;
    TestObject objects[4];
    uint32_t guard_old_pre;
    TestRecord old_records[kOldCapacity];
    uint32_t guard_old_post;
    uint32_t guard_pool_pre;
    unsigned char pool[kPoolBytes];
    uint32_t guard_pool_post;
    uint32_t pool_top;
    uint32_t alloc_count;
    uint32_t last_alloc_bytes;
    uint32_t free_count;
    uint32_t dispose_count;
    uint32_t bad_alloc_count;
    uint32_t length_error_count;
    uint32_t event_count;
    Event events[kMaxEvents];
};

Workspace ws;
Workspace snap_orig;
Workspace snap_rec;

uint32_t recovered_reserve_calls = 0;
uint32_t recovered_last_capacity = 0;

const uint32_t kGuardMagic = 0xdeadbeefu;
const uint32_t kFsSentinel = 0x13579bdfu;

inline uint32_t addr_of(const void* p) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
}

void record_event(uint32_t kind, uint32_t a, uint32_t b, uint32_t c) {
    if (ws.event_count < kMaxEvents) {
        Event& e = ws.events[ws.event_count++];
        e.kind = kind;
        e.a = a;
        e.b = b;
        e.c = c;
    }
}

void RIFF_THISCALL TestOwner::dispose(unsigned flags) {
    ++ws.dispose_count;
    record_event(3u, id, flags, count);
}

extern "C" void* test_operator_new(uint32_t bytes) {
    ++ws.alloc_count;
    ws.last_alloc_bytes = bytes;
    const uint32_t offset = (ws.pool_top + 15u) & ~15u;
    if (offset > kPoolBytes || bytes > kPoolBytes - offset) {
        return 0;
    }
    ws.pool_top = offset + bytes;
    void* ptr = ws.pool + offset;
    record_event(1u, bytes, addr_of(ptr), 0u);
    return ptr;
}

extern "C" void test_operator_delete(void* ptr) {
    ++ws.free_count;
    record_event(2u, addr_of(ptr), 0u, 0u);
}

extern "C" void test_bad_alloc() {
    ++ws.bad_alloc_count;
    __builtin_trap();
}

extern "C" void test_length_error(const char*) {
    ++ws.length_error_count;
    __builtin_trap();
}

template <typename Fn>
void bind_iat_slot(uint32_t offset, Fn fn) {
    const uint32_t raw = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(fn));
    unsigned char* p = shared_iat + offset;
    p[0] = static_cast<unsigned char>(raw & 0xffu);
    p[1] = static_cast<unsigned char>((raw >> 8) & 0xffu);
    p[2] = static_cast<unsigned char>((raw >> 16) & 0xffu);
    p[3] = static_cast<unsigned char>((raw >> 24) & 0xffu);
}

bool bytes_equal(const void* a, const void* b, size_t count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (size_t i = 0; i < count; ++i) {
        if (x[i] != y[i]) {
            return false;
        }
    }
    return true;
}

bool str_equal(const char* a, const char* b) {
    for (;;) {
        if (*a != *b) {
            return false;
        }
        if (*a == '\0') {
            return true;
        }
        ++a;
        ++b;
    }
}

void init_workspace_base(uint32_t initial_refcount) {
    ws.guard_head = kGuardMagic;
    ws.guard_vec = kGuardMagic;
    ws.guard_old_pre = kGuardMagic;
    ws.guard_old_post = kGuardMagic;
    ws.guard_pool_pre = kGuardMagic;
    ws.guard_pool_post = kGuardMagic;

    ws.table.unknown = 0x76543210u;
    ws.table.owner_offset =
        reinterpret_cast<char*>(&ws.objects[0].owner) -
        reinterpret_cast<char*>(&ws.objects[0].ref);

    for (uint32_t i = 0; i < 4u; ++i) {
        ws.objects[i].ref.table = &ws.table;
        ws.objects[i].gap[0] = 0x12000000u + i;
        ws.objects[i].gap[1] = 0x23000000u + i;
        ws.objects[i].owner.count = initial_refcount + i;
        ws.objects[i].owner.id = i;
        ws.objects[i].tail = 0x34000000u + i;
    }

    unsigned char* old_raw = reinterpret_cast<unsigned char*>(ws.old_records);
    for (size_t i = 0; i < sizeof(ws.old_records); ++i) {
        old_raw[i] = static_cast<unsigned char>((i * 13u + 0x21u) & 0xffu);
    }
    for (uint32_t i = 0; i < kOldCapacity; ++i) {
        if (i % 4u == 1u) {
            ws.old_records[i].reference = 0;
        } else {
            ws.old_records[i].reference = &ws.objects[i % 4u].ref;
        }
        ws.old_records[i].field04 = 0x11000000u + i;
        ws.old_records[i].field08 = 0x22000000u + i;
        ws.old_records[i].field0c = 0x33000000u + i;
        ws.old_records[i].field10 = static_cast<uint8_t>(0x40u + i);
    }

    memset(ws.pool, 0xa5, sizeof(ws.pool));
    ws.pool_top = 0u;
    ws.alloc_count = 0u;
    ws.last_alloc_bytes = 0u;
    ws.free_count = 0u;
    ws.dispose_count = 0u;
    ws.bad_alloc_count = 0u;
    ws.length_error_count = 0u;
    ws.event_count = 0u;
    memset(ws.events, 0, sizeof(ws.events));
}

bool check_guards(const Workspace& w) {
    return w.guard_head == kGuardMagic &&
           w.guard_vec == kGuardMagic &&
           w.guard_old_pre == kGuardMagic &&
           w.guard_old_post == kGuardMagic &&
           w.guard_pool_pre == kGuardMagic &&
           w.guard_pool_post == kGuardMagic &&
           w.bad_alloc_count == 0u &&
           w.length_error_count == 0u;
}

uint32_t expected_grown_capacity(uint32_t size, uint32_t capacity) {
    const uint32_t required = size + 1u;
    const uint32_t half = capacity >> 1u;
    uint32_t grown = (0x0cccccccu - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }
    return grown;
}

int compare_single_call(uint32_t begin,
                        uint32_t end,
                        uint32_t capacity_end,
                        uint32_t unused_arg,
                        uint32_t initial_refcount,
                        bool expect_growth,
                        uint32_t expect_capacity) {
    // 1. Run original VA 0x44bd30
    init_workspace_base(initial_refcount);
    ws.vec.begin = begin;
    ws.vec.end = end;
    ws.vec.capacity_end = capacity_end;
    original_ui_record20_growth_44bd30(&ws.vec, unused_arg);
    if (test_get_fs_head() != kFsSentinel) {
        return 1;
    }
    if (!check_guards(ws)) {
        return 2;
    }
    memcpy(&snap_orig, &ws, sizeof(Workspace));

    // 2. Run recovered C++ member on identical initial state & addresses
    init_workspace_base(initial_refcount);
    ws.vec.begin = begin;
    ws.vec.end = end;
    ws.vec.capacity_end = capacity_end;
    recovered_reserve_calls = 0u;
    recovered_last_capacity = 0u;
    ws.vec.ensure_spare(unused_arg);
    if (test_get_fs_head() != kFsSentinel) {
        return 3;
    }
    if (!check_guards(ws)) {
        return 4;
    }
    memcpy(&snap_rec, &ws, sizeof(Workspace));

    // 3. Exact byte-for-byte workspace equivalence (header, records, padding,
    //    objects, refcounts, arena, and event logs).
    if (!bytes_equal(&snap_orig, &snap_rec, sizeof(Workspace))) {
        return 5;
    }

    // 4. Independent semantic assertions on expected growth/no-growth behavior.
    if (expect_growth) {
        if (recovered_reserve_calls != 1u ||
            recovered_last_capacity != expect_capacity ||
            snap_orig.alloc_count != 1u ||
            snap_orig.last_alloc_bytes != expect_capacity * 20u) {
            return 6;
        }
        const uint32_t actual_cap =
            (snap_orig.vec.capacity_end - snap_orig.vec.begin) / 20u;
        if (actual_cap != expect_capacity) {
            return 7;
        }
        if (begin != 0u && snap_orig.free_count != 1u) {
            return 8;
        }
        if (begin == 0u && snap_orig.free_count != 0u) {
            return 9;
        }
    } else {
        if (recovered_reserve_calls != 0u ||
            snap_orig.alloc_count != 0u ||
            snap_orig.free_count != 0u ||
            snap_orig.dispose_count != 0u ||
            snap_orig.vec.begin != begin ||
            snap_orig.vec.end != end ||
            snap_orig.vec.capacity_end != capacity_end) {
            return 10;
        }
    }

    return 0;
}

int test_repeated_growth_sequence() {
    // Simulate 25 push_back-style appends starting from an empty vector {0,0,0}
    // and verify the entire growth progression 0->1->2->3->4->6->9->13->19->28.
    const uint32_t expected_caps[] = {
        1u, 2u, 3u, 4u, 6u, 9u, 13u, 19u, 28u
    };

    for (int mode = 0; mode < 2; ++mode) {
        init_workspace_base(10u);
        ws.vec.begin = 0u;
        ws.vec.end = 0u;
        ws.vec.capacity_end = 0u;
        uint32_t growth_idx = 0u;

        for (uint32_t step = 0; step < 25u; ++step) {
            const bool should_grow = (ws.vec.end == ws.vec.capacity_end);
            const uint32_t prev_allocs = ws.alloc_count;
            if (mode == 0) {
                original_ui_record20_growth_44bd30(&ws.vec, ws.vec.end);
            } else {
                ws.vec.ensure_spare(ws.vec.end);
            }
            if (test_get_fs_head() != kFsSentinel) {
                return 1;
            }
            if (!check_guards(ws)) {
                return 2;
            }
            if (should_grow) {
                if (ws.alloc_count != prev_allocs + 1u) {
                    return 3;
                }
                if (growth_idx >= sizeof(expected_caps) / sizeof(expected_caps[0])) {
                    return 4;
                }
                const uint32_t cap =
                    (ws.vec.capacity_end - ws.vec.begin) / 20u;
                if (cap != expected_caps[growth_idx]) {
                    return 5;
                }
                ++growth_idx;
            } else {
                if (ws.alloc_count != prev_allocs) {
                    return 6;
                }
            }

            // Append one record with reference acquisition (like 0x44b9a0).
            TestRecord* dst = reinterpret_cast<TestRecord*>(
                static_cast<uintptr_t>(ws.vec.end));
            SpriteReference* ref = (step % 3u == 0u) ? 0 : &ws.objects[step % 4u].ref;
            dst->reference = ref;
            if (ref) {
                ++ws.objects[step % 4u].owner.count;
            }
            dst->field04 = 0x50000000u + step;
            dst->field08 = 0x60000000u + step;
            dst->field0c = 0x70000000u + step;
            dst->field10 = static_cast<uint8_t>(step & 0xffu);
            ws.vec.end += 20u;
        }

        if (growth_idx != sizeof(expected_caps) / sizeof(expected_caps[0])) {
            return 7;
        }

        if (mode == 0) {
            memcpy(&snap_orig, &ws, sizeof(Workspace));
        } else {
            memcpy(&snap_rec, &ws, sizeof(Workspace));
        }
    }

    if (!bytes_equal(&snap_orig, &snap_rec, sizeof(Workspace))) {
        return 8;
    }
    return 0;
}

} // namespace

// Member dependency adapter: delegates to the accepted original 0x44bc30 so
// the recovered target does not expand scope into reallocation/copy/release.
void RIFF_THISCALL UiRecord20Vector::reserve_records(uint32_t capacity) {
    ++recovered_reserve_calls;
    recovered_last_capacity = capacity;
    original_sprite_record_reserve_44bc30(this, capacity);
}

extern "C" RIFF_NORETURN void ui_record20_length_error(const char* message) {
    (void)message;
    ++ws.length_error_count;
    __builtin_trap();
}

extern "C" int test_main() {
    // 1. Structure layout and string constant verification.
    if (sizeof(UiRecord20Vector) != 12u ||
        offsetof(UiRecord20Vector, begin) != 0u ||
        offsetof(UiRecord20Vector, end) != 4u ||
        offsetof(UiRecord20Vector, capacity_end) != 8u) {
        return 1;
    }
    if (sizeof(TestRecord) != 20u || offsetof(TestRecord, field10) != 16u) {
        return 2;
    }
    if (!str_equal(ui_record20_length_message, "vector<T> too long")) {
        return 3;
    }

    // 2. Verify fixed fixture placement and install FS:[0] backing.
    if (addr_of(shared_iat) != 0x92d000u || addr_of(&shared_cookie) != 0xbaabc0u) {
        return 4;
    }
    uint32_t fs_storage[4] = { kFsSentinel, 0u, 0u, 0u };
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != kFsSentinel) {
        return 5;
    }

    memset(shared_iat, 0, sizeof(shared_iat));
    bind_iat_slot(0x164u, &test_bad_alloc);
    bind_iat_slot(0x168u, &test_length_error);
    bind_iat_slot(0x4b0u, &test_operator_delete);
    bind_iat_slot(0x4b4u, &test_operator_new);

    const uint32_t old_base = addr_of(ws.old_records);

    // 3. No-growth cases: positive spare >= 20 bytes and negative spare <= -20
    //    bytes (including wraparound and malformed headers).
    struct RawCase {
        uint32_t begin;
        uint32_t end;
        uint32_t cap;
        uint32_t arg;
    };
    const RawCase no_growth_cases[] = {
        { 0u, 0u, 20u, 0u },
        { 0u, 0u, 21u, 1u },
        { 0u, 0u, 0xffffffecu, 2u }, // -20 bytes -> spare = -1 (0xffffffff >= 1)
        { 0u, 0u, 0xffffffebu, 3u }, // -21 bytes
        { 0u, 0u, 0x80000000u, 4u }, // INT32_MIN -> spare = -107374182
        { 0u, 0u, 0x7fffffffu, 5u }, // INT32_MAX -> spare = +107374182
        { old_base, old_base, old_base + 20u, old_base },
        { old_base, old_base + 40u, old_base + 60u, old_base + 40u },
        { old_base, old_base + 40u, old_base + 79u, 0xdeadbeefu },
        { old_base, old_base + 40u, old_base + 20u, 0xffffffffu }, // -20
        { old_base, old_base + 40u, old_base, 0x12345678u },       // -40
        { 0x1000u, 0x2000u, 0x1500u, 0u },
        { 0xfffffff0u, 0xfffffff4u, 0x00000008u, 7u }, // +20 across 2^32 wrap
        { 0x7ffffff0u, 0x7ffffff0u, 0x80000004u, 8u }, // +20 across sign boundary
        { 0x80000000u, 0x80000000u, 0x7fffffecu, 9u }, // -20 across sign boundary
    };
    for (unsigned i = 0; i < sizeof(no_growth_cases) / sizeof(no_growth_cases[0]); ++i) {
        const RawCase& c = no_growth_cases[i];
        int rc = compare_single_call(c.begin, c.end, c.cap, c.arg, 4u, false, 0u);
        if (rc != 0) {
            return 100 + static_cast<int>(i) * 10 + rc;
        }
    }

    // 4. Null-header growth cases: capacity_end - end in [-19, +19].
    const int32_t null_deltas[] = { -19, -10, -1, 0, 1, 10, 19 };
    for (unsigned i = 0; i < sizeof(null_deltas) / sizeof(null_deltas[0]); ++i) {
        const uint32_t cap = static_cast<uint32_t>(null_deltas[i]);
        int rc = compare_single_call(0u, 0u, cap, 0xfeedfaceu + i, 4u, true, 1u);
        if (rc != 0) {
            return 300 + static_cast<int>(i) * 10 + rc;
        }
    }

    // 5. Normal full-capacity growth curve across live sizes 0..12.
    //    Covers grown < required (0,1), grown == required (2,3), and
    //    geometric 1.5x growth (4..12), plus refcount wraparound (0xffffffff).
    for (uint32_t count = 0u; count <= 12u; ++count) {
        const uint32_t end = old_base + count * 20u;
        const uint32_t exp_cap = expected_grown_capacity(count, count);
        const uint32_t ref_init = (count == 4u) ? 0xffffffffu : 4u;
        int rc = compare_single_call(old_base, end, end, end, ref_init, true, exp_cap);
        if (rc != 0) {
            return 400 + static_cast<int>(count) * 10 + rc;
        }
    }

    // 6. Sub-element slack boundary sweep around spare == 0:
    //    delta in {-21, -20, -19, -18, -10, -1, 0, +1, +10, +18, +19, +20, +21}
    //    for live counts 0, 1, 4, 5. Verifies both the [-19, +19] growth window
    //    and that capacity is derived from (capacity_end - begin) / 20 rather
    //    than (end - begin) / 20 (e.g., count=4, delta=-1 -> cap=3 -> grown=5).
    const int32_t deltas[] = { -21, -20, -19, -18, -10, -1, 0, 1, 10, 18, 19, 20, 21 };
    const uint32_t sweep_counts[] = { 0u, 1u, 4u, 5u };
    for (unsigned ci = 0; ci < sizeof(sweep_counts) / sizeof(sweep_counts[0]); ++ci) {
        const uint32_t count = sweep_counts[ci];
        const uint32_t end = old_base + count * 20u;
        for (unsigned di = 0; di < sizeof(deltas) / sizeof(deltas[0]); ++di) {
            const int32_t d = deltas[di];
            const uint32_t cap_end = end + static_cast<uint32_t>(d);
            const bool grows = (d / 20 == 0);
            const int32_t cap_slots =
                static_cast<int32_t>(cap_end - old_base) / 20;
            const uint32_t exp_cap =
                grows ? expected_grown_capacity(count, static_cast<uint32_t>(cap_slots))
                      : 0u;
            int rc = compare_single_call(
                old_base, end, cap_end, 0xabcdef00u + ci * 32u + di, 5u, grows, exp_cap);
            if (rc != 0) {
                return 600 + static_cast<int>(ci * 100u + di * 10u) + rc;
            }
        }
    }

    // 7. Unused stack argument independence on both growth and no-growth states.
    const uint32_t args[] = {
        0u, 1u, 2u, 0x100u, 0x7fffffffu, 0xffffffffu, old_base, addr_of(&ws.vec)
    };
    for (unsigned i = 0; i < sizeof(args) / sizeof(args[0]); ++i) {
        int rc1 = compare_single_call(
            old_base, old_base + 80u, old_base + 100u, args[i], 4u, false, 0u);
        if (rc1 != 0) {
            return 1200 + static_cast<int>(i) * 10 + rc1;
        }
        int rc2 = compare_single_call(
            old_base, old_base + 80u, old_base + 80u, args[i], 4u, true, 6u);
        if (rc2 != 0) {
            return 1300 + static_cast<int>(i) * 10 + rc2;
        }
    }

    // 8. Repeated push_back-style growth sequence (0 -> 1 -> 2 -> 3 -> 4 -> 6 -> 9 -> 13 -> 19 -> 28).
    {
        int rc = test_repeated_growth_sequence();
        if (rc != 0) {
            return 1400 + rc;
        }
    }

    if (test_get_fs_head() != kFsSentinel) {
        return 1500;
    }

    return 0;
}
