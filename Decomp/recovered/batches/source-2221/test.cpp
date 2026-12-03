#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

using riff::DecodeWorker;

// Accepted reference oracles placed at their original addresses by the
// trusted link stage: deleting wrapper 0x48d7d0 and cleanup 0x48d800.
extern "C" DecodeWorker* __attribute__((thiscall))
original_decode_worker_deleting_destructor(DecodeWorker*, uint32_t);
extern "C" void __attribute__((thiscall)) original_member_cleanup(DecodeWorker*);

extern "C" void test_write(const char*, unsigned);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// Exact 4096-byte PE IAT fixture at 0x92d000.  Only slots used by the accepted
// cleanup and the assigned wrapper are bound below.
unsigned char oracle_iat[4096]
    __attribute__((section(".oracle_iat"), used, aligned(4)));

struct Fixture {
    uint32_t before[2];
    DecodeWorker worker;
    uint32_t after[4];
};

struct Event {
    uint32_t kind;       // 1 wait, 2 reset, 3 set, 4 delete(this), 5 close, 6 delete(string)
    uint32_t arg;
    uint32_t timeout;
    uint32_t index;
    unsigned char snapshot[sizeof(DecodeWorker)];
};

static Fixture* active_fixture;
static Event* current_log;
static unsigned current_count;
static unsigned mutation_mode;
static uint32_t callback_result;
static Event original_events[8];
static Event recovered_events[8];

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i)
        d[i] = s[i];
}

static bool equal_bytes(const void* first, const void* second, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(first);
    const unsigned char* b = static_cast<const unsigned char*>(second);
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i])
            return false;
    return true;
}

static void record(uint32_t kind, uint32_t arg, uint32_t timeout) {
    if (!current_log || current_count >= 8)
        return;
    Event& event = current_log[current_count];
    event.kind = kind;
    event.arg = arg;
    event.timeout = timeout;
    event.index = current_count;
    copy_bytes(event.snapshot, &active_fixture->worker, sizeof(DecodeWorker));
    ++current_count;
}

static int32_t __attribute__((stdcall)) wait_cb(uint32_t handle, uint32_t timeout) {
    record(1, handle, timeout);
    if (mutation_mode == 3 && current_count == 1) {
        DecodeWorker* const w = &active_fixture->worker;
        w->idle_event ^= 0x00010000u;
        w->request_event ^= 0x00020000u;
        w->thread_handle ^= 0x00030000u;
        w->text_capacity = 0; // Suppress the optional string release later.
    }
    return static_cast<int32_t>(callback_result);
}

static int32_t __attribute__((stdcall)) reset_cb(uint32_t handle) {
    record(2, handle, 0);
    return static_cast<int32_t>(callback_result);
}

static int32_t __attribute__((stdcall)) set_cb(uint32_t handle) {
    record(3, handle, 0);
    return static_cast<int32_t>(callback_result);
}

static int32_t __attribute__((stdcall)) close_cb(uint32_t handle) {
    record(5, handle, 0);
    if (mutation_mode == 2) {
        DecodeWorker* const w = &active_fixture->worker;
        w->vtable_address = 0x44444444u;
        w->text_capacity = 0x55555555u;
        w->text_size = 0x66666666u;
    }
    return static_cast<int32_t>(callback_result);
}

static void __attribute__((cdecl)) delete_cb(void* pointer) {
    DecodeWorker* const w = &active_fixture->worker;
    const bool is_this = pointer == static_cast<void*>(w);
    // Normalize the this pointer so the two fixtures produce comparable logs;
    // classification itself already proves it is exactly the fixture object.
    record(is_this ? 4u : 6u,
           is_this ? 0xffffffffu
                   : static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer)), 0);
    if (mutation_mode == 1 && is_this) {
        w->vtable_address = 0x11111111u;
        w->priority = 0x22222222u;
        w->unknown_38 = 0x33333333u;
    } else if (mutation_mode == 4 && !is_this) {
        w->text_capacity = 0;
        w->text_size = 0x77777777u;
    }
}

template<class T>
static void bind_import(unsigned offset, T callback) {
    copy_bytes(oracle_iat + offset, &callback, sizeof(callback));
}

static void initialize(Fixture& fixture,
                       uint32_t capacity,
                       uint32_t thread_handle,
                       uint32_t request_event,
                       uint32_t idle_event,
                       uint32_t text_size,
                       uint32_t heap_pointer,
                       uint32_t seed) {
    unsigned char* const bytes = reinterpret_cast<unsigned char*>(&fixture);
    for (unsigned i = 0; i < sizeof(Fixture); ++i)
        bytes[i] = static_cast<unsigned char>(i * 29u + seed * 53u + 7u);

    fixture.before[0] = 0xa5a5a5a5u;
    fixture.before[1] = 0x5a5a5a5au;

    DecodeWorker& w = fixture.worker;
    w.vtable_address = 0xcafebabeu ^ seed;
    w.priority = 0x11223344u + seed;
    w.thread_handle = thread_handle;
    w.thread_id = 0xaabbccddu ^ (seed << 8);
    w.unknown_10 = static_cast<uint8_t>(0x80u + (seed & 0x7fu));
    w.unknown_11[0] = static_cast<uint8_t>(0x11u + seed);
    w.unknown_11[1] = static_cast<uint8_t>(0x22u + seed);
    w.unknown_11[2] = static_cast<uint8_t>(0x33u + seed);
    w.request_event = request_event;
    w.idle_event = idle_event;
    w.stop = static_cast<uint8_t>(0x40u + (seed & 0x3fu));
    w.unknown_1d[0] = static_cast<uint8_t>(0x51u + seed);
    w.unknown_1d[1] = static_cast<uint8_t>(0x62u + seed);
    w.unknown_1d[2] = static_cast<uint8_t>(0x73u + seed);

    if (capacity >= 16u) {
        w.text.heap = heap_pointer;
    } else {
        for (unsigned i = 0; i < 16; ++i)
            w.text.inline_bytes[i] = static_cast<uint8_t>(0x90u + i + seed);
    }

    w.text_size = text_size;
    w.text_capacity = capacity;
    w.unknown_38 = 0x38383838u + seed;
    w.unknown_3c = 0x3c3c3c3cu + seed;
    w.unknown_40 = 0x40404040u + seed;
    w.unknown_44 = 0x44444444u + seed;
    w.unknown_48 = 0x48484848u + seed;

    fixture.after[0] = 0xc0c0c0c0u;
    fixture.after[1] = 0xd1d1d1d1u;
    fixture.after[2] = 0xe2e2e2e2u;
    fixture.after[3] = 0xf3f3f3f3u;
}

static DecodeWorker* run_original(Fixture& fixture, uint32_t flags, unsigned& count) {
    active_fixture = &fixture;
    current_log = original_events;
    current_count = 0;
    DecodeWorker* const result =
        original_decode_worker_deleting_destructor(&fixture.worker, flags);
    count = current_count;
    return result;
}

static DecodeWorker* run_recovered(Fixture& fixture, uint32_t flags, unsigned& count) {
    active_fixture = &fixture;
    current_log = recovered_events;
    current_count = 0;
    DecodeWorker* const result = fixture.worker.scalar_deleting_destructor(flags);
    count = current_count;
    return result;
}

static bool same_logs(unsigned original_count, unsigned recovered_count) {
    if (original_count != recovered_count)
        return false;
    for (unsigned i = 0; i < original_count; ++i) {
        const Event& a = original_events[i];
        const Event& b = recovered_events[i];
        if (a.kind != b.kind || a.arg != b.arg || a.timeout != b.timeout ||
            a.index != b.index)
            return false;
        if (!equal_bytes(a.snapshot, b.snapshot, sizeof(DecodeWorker)))
            return false;
    }
    return true;
}

static bool check_mode_zero_state(const Fixture& initial,
                                  const Fixture& final_state,
                                  uint32_t capacity,
                                  uint32_t thread_handle,
                                  uint32_t request_event,
                                  uint32_t idle_event,
                                  uint32_t heap_pointer,
                                  DecodeWorker* result) {
    if (result != &final_state.worker)
        return false;
    if (final_state.before[0] != initial.before[0] ||
        final_state.before[1] != initial.before[1] ||
        final_state.after[0] != initial.after[0] ||
        final_state.after[1] != initial.after[1] ||
        final_state.after[2] != initial.after[2] ||
        final_state.after[3] != initial.after[3])
        return false;

    const DecodeWorker& a = initial.worker;
    const DecodeWorker& b = final_state.worker;
    if (b.vtable_address != 0x9fbe20u || b.stop != 1u ||
        b.text_capacity != 15u || b.text_size != 0u || b.text.inline_bytes[0] != 0u)
        return false;
    if (b.priority != a.priority || b.thread_handle != a.thread_handle ||
        b.thread_id != a.thread_id || b.unknown_10 != a.unknown_10 ||
        b.request_event != a.request_event || b.idle_event != a.idle_event)
        return false;
    for (unsigned i = 0; i < 3; ++i) {
        if (b.unknown_11[i] != a.unknown_11[i] ||
            b.unknown_1d[i] != a.unknown_1d[i])
            return false;
    }
    if (b.unknown_38 != a.unknown_38 || b.unknown_3c != a.unknown_3c ||
        b.unknown_40 != a.unknown_40 || b.unknown_44 != a.unknown_44 ||
        b.unknown_48 != a.unknown_48)
        return false;
    if (!equal_bytes(b.unknown_4c, a.unknown_4c, sizeof(a.unknown_4c)))
        return false;
    if (capacity < 16u) {
        for (unsigned i = 1; i < 16; ++i)
            if (b.text.inline_bytes[i] != a.text.inline_bytes[i])
                return false;
    } else if (b.text.heap != heap_pointer) {
        // Only byte zero of the heap union is reset after the string release.
        const uint32_t mask = 0xffffff00u;
        if ((b.text.heap & mask) != (heap_pointer & mask))
            return false;
    }

    // Independent callback arguments for the non-mutating case.
    if (original_events[0].kind != 1u || original_events[0].arg != idle_event ||
        original_events[0].timeout != 0xffffffffu)
        return false;
    if (original_events[1].kind != 2u || original_events[1].arg != idle_event)
        return false;
    if (original_events[2].kind != 3u || original_events[2].arg != request_event)
        return false;
    if (original_events[3].kind != 1u || original_events[3].arg != thread_handle ||
        original_events[3].timeout != 0xffffffffu)
        return false;
    unsigned position = 4;
    if (capacity >= 16u) {
        if (original_events[position].kind != 6u ||
            original_events[position].arg != heap_pointer)
            return false;
        ++position;
    }
    if (original_events[position].kind != 5u ||
        original_events[position].arg != thread_handle)
        return false;
    return true;
}

extern "C" int test_main() {
    static uint32_t fs_storage[8];
    fs_storage[0] = 0x13572468u;
    if (test_install_fs(fs_storage) != 0)
        return 100;
    if (test_get_fs_head() != fs_storage[0])
        return 101;

    bind_import(0x124, wait_cb);
    bind_import(0x104, reset_cb);
    bind_import(0x120, set_cb);
    bind_import(0x0d4, close_cb);
    bind_import(0x4b0, delete_cb);

    riff::decode_worker_cleanup = original_member_cleanup;
    riff::decode_worker_delete = delete_cb;

    const uint32_t capacities[] = {
        0u, 1u, 14u, 15u, 16u, 17u, 0x7fffffffu, 0x80000000u, 0xffffffffu
    };
    const uint32_t handles[] = {
        0u, 1u, 0x12345678u, 0x80000000u, 0xffffffffu
    };
    const uint32_t text_sizes[] = {
        0u, 1u, 15u, 0x7fffffffu, 0x80000000u, 0xffffffffu
    };

    uint32_t cases = 0;
    for (unsigned c = 0; c < sizeof(capacities) / sizeof(capacities[0]); ++c) {
        for (unsigned low = 0; low < 256; ++low) {
            for (unsigned mode = 0; mode < 5; ++mode) {
                const uint32_t capacity = capacities[c];
                const uint32_t thread_handle = handles[(c + low) % 5u];
                const uint32_t request_event = handles[(c + low + 1u) % 5u];
                const uint32_t idle_event = handles[(c + low + 2u) % 5u];
                const uint32_t text_size = text_sizes[(c + mode + low) % 6u];
                const uint32_t heap_pointer = 0x00123000u + (c << 8) + low;
                const uint32_t seed = (c * 37u + low * 3u + mode) & 0xffu;
                uint32_t flags = low;
                if (low & 2u)
                    flags |= 0xffffff00u;

                mutation_mode = mode;
                callback_result = (low & 1u) ? 0xffffffffu : 0u;

                Fixture initial_a;
                Fixture initial_b;
                Fixture a;
                Fixture b;
                initialize(initial_a, capacity, thread_handle, request_event,
                           idle_event, text_size, heap_pointer, seed);
                copy_bytes(&a, &initial_a, sizeof(Fixture));
                initialize(initial_b, capacity, thread_handle, request_event,
                           idle_event, text_size, heap_pointer, seed);
                copy_bytes(&b, &initial_b, sizeof(Fixture));

                unsigned original_count = 0;
                unsigned recovered_count = 0;
                DecodeWorker* const original_result = run_original(a, flags, original_count);
                if (test_get_fs_head() != fs_storage[0])
                    return 102;

                DecodeWorker* const recovered_result = run_recovered(b, flags, recovered_count);
                if (test_get_fs_head() != fs_storage[0])
                    return 103;

                if (original_result != &a.worker || recovered_result != &b.worker)
                    return 104;

                const unsigned expected_string_deletes =
                    (capacity >= 16u && mode != 3u) ? 1u : 0u;
                const unsigned expected_this_deletes = (flags & 1u) ? 1u : 0u;
                const unsigned expected_count =
                    5u + expected_string_deletes + expected_this_deletes;
                if (original_count != expected_count || recovered_count != expected_count)
                    return 105;

                if (original_events[0].kind != 1u || original_events[1].kind != 2u ||
                    original_events[2].kind != 3u || original_events[3].kind != 1u)
                    return 106;
                if (original_events[0].timeout != 0xffffffffu ||
                    original_events[3].timeout != 0xffffffffu)
                    return 107;

                unsigned position = 4;
                if (expected_string_deletes) {
                    if (original_events[position].kind != 6u ||
                        original_events[position].arg != heap_pointer)
                        return 108;
                    ++position;
                }
                if (original_events[position].kind != 5u)
                    return 109;
                ++position;
                if (expected_this_deletes) {
                    if (original_events[position].kind != 4u ||
                        original_events[position].arg != 0xffffffffu)
                        return 110;
                }

                if (mode == 0u &&
                    !check_mode_zero_state(initial_a, a, capacity, thread_handle,
                                           request_event, idle_event, heap_pointer,
                                           original_result))
                    return 111;

                if (!same_logs(original_count, recovered_count))
                    return 112;
                if (!equal_bytes(&a, &b, sizeof(Fixture)))
                    return 113;

                // The oracle and the recovered method must both leave the same
                // initial state untouched when no callback mutates it.
                if (mode == 0u) {
                    const unsigned char* before =
                        reinterpret_cast<const unsigned char*>(&initial_a);
                    const unsigned char* after =
                        reinterpret_cast<const unsigned char*>(&a);
                    for (unsigned i = 0; i < sizeof(Fixture); ++i) {
                        const bool guard_before = i < offsetof(Fixture, worker);
                        const bool guard_after =
                            i >= offsetof(Fixture, worker) + sizeof(DecodeWorker);
                        bool allowed = false;
                        if (!guard_before && !guard_after) {
                            const unsigned offset = i - offsetof(Fixture, worker);
                            allowed = offset < 4u || offset == 0x1cu ||
                                      offset == 0x20u ||
                                      (offset >= 0x30u && offset < 0x38u);
                        }
                        if (!allowed && after[i] != before[i])
                            return 114;
                    }
                }

                ++cases;
            }
        }
    }

    if (cases != 9u * 256u * 5u)
        return 115;
    test_write("decode-worker deleting destructor differential comparisons passed\n", 66);
    return 0;
}
