#include "worker.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using rr::recovered::InlineNarrowText;
using namespace rr::recovered::worker;

struct Vb0Pair {
    WorkerVb0Object obj{};
    WorkerReleaseOwner owner{};
    std::ptrdiff_t vbtable[2]{};

    void init(std::uint32_t refs,
              void (*release_cb)(WorkerReleaseOwner*, int, void*) = nullptr,
              void* user_data = nullptr) {
        vbtable[0] = 0;
        vbtable[1] = static_cast<std::ptrdiff_t>(
            reinterpret_cast<std::uint8_t*>(&owner) -
            reinterpret_cast<std::uint8_t*>(&obj));
        obj.vbtable = vbtable;
        owner.references = refs;
        owner.release = release_cb;
        owner.release_user_data = user_data;
    }
};

struct Vb4Pair {
    WorkerVb4Object obj{};
    WorkerReleaseOwner owner{};
    std::ptrdiff_t vbtable[2]{};

    void init(std::uint32_t refs,
              void (*release_cb)(WorkerReleaseOwner*, int, void*) = nullptr,
              void* user_data = nullptr) {
        vbtable[0] = 0;
        vbtable[1] = static_cast<std::ptrdiff_t>(
            reinterpret_cast<std::uint8_t*>(&owner) -
            reinterpret_cast<std::uint8_t*>(&obj.vbtable));
        obj.header = 0xdeadbeefu;
        obj.vbtable = vbtable;
        owner.references = refs;
        owner.release = release_cb;
        owner.release_user_data = user_data;
    }
};

// 1. worker-request (source-247, VA 0x4A1870)
void test_worker_request() {
    struct Env {
        WorkerThreadState* state = nullptr;
        std::vector<std::string> log;
        std::uint32_t switch_after_wait_all = 0xffffffffu;
        std::uint32_t switch_after_reset = 0xffffffffu;
        std::uint32_t switch_after_set = 0xffffffffu;
        std::uint8_t simulated_result = 0x7au;
        void* observed_payload = nullptr;
    };

    auto wait_multi = [](std::uint32_t count, const std::uint32_t* handles,
                         std::int32_t wait_all, std::uint32_t timeout, void* ud) -> std::uint32_t {
        auto* env = static_cast<Env*>(ud);
        assert(count == 2u);
        assert(wait_all == 1);
        assert(timeout == kWaitInfinite);
        assert(handles[0] == env->state->completion_events[0]);
        assert(handles[1] == env->state->completion_events[1]);
        assert(env->state->request_active == 0u);
        env->log.push_back("wait_multi");
        if (env->switch_after_wait_all != 0xffffffffu) {
            env->state->selected = env->switch_after_wait_all;
        }
        return 0x102u; // Ignored non-zero return value.
    };
    auto reset_ev = [](std::uint32_t handle, void* ud) -> std::int32_t {
        auto* env = static_cast<Env*>(ud);
        assert(env->state->request_active == 1u);
        assert(env->state->request_result == 0u);
        env->observed_payload = env->state->pending_request;
        env->log.push_back("reset:" + std::to_string(handle));
        if (env->switch_after_reset != 0xffffffffu) {
            env->state->selected = env->switch_after_reset;
        }
        return 0; // Ignored failure return.
    };
    auto set_ev = [](std::uint32_t handle, void* ud) -> std::int32_t {
        auto* env = static_cast<Env*>(ud);
        assert(env->state->request_active == 1u);
        env->log.push_back("set:" + std::to_string(handle));
        if (env->switch_after_set != 0xffffffffu) {
            env->state->selected = env->switch_after_set;
        }
        return 0;
    };
    auto wait_single = [](std::uint32_t handle, std::uint32_t timeout, void* ud) -> std::uint32_t {
        auto* env = static_cast<Env*>(ud);
        assert(timeout == kWaitInfinite);
        assert(env->state->request_active == 1u);
        env->log.push_back("wait_single:" + std::to_string(handle));
        env->state->request_result = env->simulated_result;
        return 0xffffffffu;
    };

    // Case A: shutting_down != 0 rejects immediately without calling hooks or mutating state.
    {
        WorkerThreadState st{};
        st.shutting_down = 1u;
        st.request_result = 0x55u;
        st.request_active = 0x22u;
        st.pending_request = reinterpret_cast<void*>(0x1234u);
        Env env{};
        env.state = &st;
        WorkerRequestHooks hooks{wait_multi, reset_ev, set_ev, wait_single, &env};
        std::uint8_t r = worker_request(st, reinterpret_cast<void*>(0x9999u), hooks);
        assert(r == 0u);
        assert(env.log.empty());
        assert(st.request_result == 0x55u);
        assert(st.request_active == 0x22u);
        assert(st.pending_request == reinterpret_cast<void*>(0x1234u));
    }

    // Case B: three distinct reads of `selected` across reset_event / set_event / wait_single.
    {
        WorkerThreadState st{};
        st.work_events[0] = 100u;
        st.work_events[1] = 101u;
        st.completion_events[0] = 200u;
        st.completion_events[1] = 201u;
        st.selected = 0u;
        st.request_result = 0xffu;

        int payload_token = 6;
        Env env{};
        env.state = &st;
        env.switch_after_wait_all = 1u; // reset uses 1 -> completion_events[1] = 201
        env.switch_after_reset = 0u;    // set uses 0 -> work_events[0] = 100
        env.switch_after_set = 1u;      // wait_single uses 1 -> completion_events[1] = 201
        env.simulated_result = 0xa9u;

        WorkerRequestHooks hooks{wait_multi, reset_ev, set_ev, wait_single, &env};
        std::uint8_t r = worker_request(st, &payload_token, hooks);
        assert(r == 0xa9u);
        assert(st.request_active == 0u);
        assert(st.pending_request == &payload_token);
        assert(env.observed_payload == &payload_token);
        assert(env.log.size() == 4u);
        assert(env.log[0] == "wait_multi");
        assert(env.log[1] == "reset:201");
        assert(env.log[2] == "set:100");
        assert(env.log[3] == "wait_single:201");
    }
}

// 2. worker-record-range-clear (source-1125, VA 0x49A940)
void test_clear_record_range() {
    struct Env {
        WorkerRecordRange* range = nullptr;
        RetainedWorkerRecord* shifted_begin = nullptr;
        std::vector<WorkerReleaseOwner*> released;
    };

    auto on_release = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* env = static_cast<Env*>(ud);
        assert(flags == 1);
        assert(owner->references == 0u);
        env->released.push_back(owner);
        if (env->shifted_begin != nullptr) {
            // Mutate range.begin mid-iteration to verify end is reloaded from begin after loop.
            env->range->begin = env->shifted_begin;
        }
    };

    // Empty range does nothing.
    {
        RetainedWorkerRecord recs[2]{};
        WorkerRecordRange range{recs, recs};
        Env env{&range, nullptr, {}};
        clear_record_range(range, WorkerReleaseHooks{on_release, &env});
        assert(range.begin == recs && range.end == recs);
        assert(env.released.empty());
    }

    // Mixed null, shared owners, 0->0xffffffff wraparound, and callback mutating begin.
    {
        Vb0Pair p0{}, p1{}, p2{};
        p0.init(1u);
        p1.init(2u);
        p2.init(0u); // Decrements to 0xffffffffu, must NOT release.

        RetainedWorkerRecord recs[6]{};
        recs[0].object = &p0.obj;
        recs[0].payload[0] = 0x11111111u;
        recs[1].object = nullptr;
        recs[2].object = &p1.obj;
        recs[3].object = &p2.obj;
        recs[4].object = &p1.obj; // Second decrement drops p1 to 0 -> releases.
        recs[5].object = nullptr;

        WorkerRecordRange range{recs, recs + 6};
        Env env{&range, recs + 2, {}};
        clear_record_range(range, WorkerReleaseHooks{on_release, &env});

        assert(p0.owner.references == 0u);
        assert(p1.owner.references == 0u);
        assert(p2.owner.references == 0xffffffffu);
        assert(env.released.size() == 2u);
        assert(env.released[0] == &p0.owner);
        assert(env.released[1] == &p1.owner);
        assert(range.begin == recs + 2);
        assert(range.end == recs + 2); // Reloaded from modified begin!
        assert(recs[0].payload[0] == 0x11111111u);
    }
}

// 3. worker-reference-range-clear (source-1163, VA 0x499710)
void test_clear_reference_range() {
    struct Env {
        WorkerReferenceRange* range = nullptr;
        WorkerVb4Object** new_begin = nullptr;
        std::vector<WorkerReleaseOwner*> released;
    };

    auto on_release = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* env = static_cast<Env*>(ud);
        assert(flags == 1);
        env->released.push_back(owner);
        if (env->new_begin) {
            env->range->begin = env->new_begin;
        }
    };

    Vb4Pair a{}, b{}, c{};
    a.init(1u);
    b.init(0u); // Wraps to 0xffffffffu.
    c.init(2u);

    WorkerVb4Object* slots[5] = {&a.obj, nullptr, &b.obj, &c.obj, &c.obj};
    WorkerReferenceRange range{slots, slots + 5, slots + 5};
    Env env{&range, slots + 1, {}};

    clear_reference_range(range, WorkerReleaseHooks{on_release, &env});
    assert(a.owner.references == 0u);
    assert(b.owner.references == 0xffffffffu);
    assert(c.owner.references == 0u);
    assert(env.released.size() == 2u);
    assert(env.released[0] == &a.owner);
    assert(env.released[1] == &c.owner);
    assert(range.begin == slots + 1);
    assert(range.end == slots + 1);
    assert(range.capacity_end == slots + 5);
}

// 4. worker-record-reset (source-1164, VA 0x4909E0)
void test_reset_worker_record() {
    struct Env {
        WorkerRecord* rec = nullptr;
        bool saw_callback = false;
    };

    auto on_release = [](WorkerReleaseOwner*, int flags, void* ud) {
        auto* env = static_cast<Env*>(ud);
        assert(flags == 1);
        // Cursors 1 & 2 MUST already be reset; cursors 3..6 and tail MUST NOT yet be reset.
        assert(env->rec->current_1 == env->rec->start_1);
        assert(env->rec->current_2 == env->rec->start_2);
        assert(env->rec->current_3 != env->rec->start_3);
        assert(env->rec->current_4 != env->rec->start_4);
        assert(env->rec->cleared_5f4 == 0x55555555u);
        assert(env->rec->value_600 == 0x11u);
        env->saw_callback = true;
    };

    WorkerRecord rec{};
    std::memset(rec.unknown_000, 0xaa, sizeof(rec.unknown_000));
    std::memset(rec.unknown_06c, 0xaa, sizeof(rec.unknown_06c));
    std::memset(rec.unknown_29d, 0xaa, sizeof(rec.unknown_29d));
    std::memset(rec.unknown_5fa, 0xaa, sizeof(rec.unknown_5fa));
    for (std::uint32_t& w : rec.cleared_28c) w = 0xaaaaaaaau;
    rec.start_1 = 10u;
    rec.current_1 = 99u;
    rec.start_2 = 20u;
    rec.current_2 = 88u;
    rec.start_3 = 30u;
    rec.current_3 = 77u;
    rec.start_4 = 40u;
    rec.current_4 = 66u;
    rec.start_5 = 50u;
    rec.current_5 = 55u;
    rec.start_6 = 60u;
    rec.current_6 = 44u;
    rec.cleared_5f4 = 0x55555555u;
    rec.cleared_5f8 = 0x1234u;
    rec.value_5f0 = 0x01020304u;
    rec.value_600 = 0x11u;
    rec.cleared_29c = 0x7fu;

    Vb4Pair ref{};
    ref.init(1u);
    WorkerVb4Object* ptrs[1] = {&ref.obj};
    rec.references = WorkerReferenceRange{ptrs, ptrs + 1, ptrs + 1};

    Env env{&rec, false};
    reset_worker_record(rec, WorkerReleaseHooks{on_release, &env});

    assert(env.saw_callback);
    assert(rec.current_1 == 10u);
    assert(rec.current_2 == 20u);
    assert(rec.references.end == rec.references.begin);
    assert(rec.current_3 == 30u);
    assert(rec.current_4 == 40u);
    assert(rec.current_5 == 50u);
    assert(rec.current_6 == 60u);
    assert(rec.cleared_5f8 == 0u);
    assert(rec.cleared_5f4 == 0u);
    assert(rec.value_5f0 == kUnitFloatBits);
    assert(rec.value_600 == kRecordResetByte600);
    for (std::uint32_t w : rec.cleared_28c) {
        assert(w == 0u);
    }
    assert(rec.cleared_29c == 0u);
    // Untouched bytes stay 0xaa.
    assert(rec.unknown_000[0] == 0xaa);
    assert(rec.unknown_06c[0] == 0xaa);
    assert(rec.unknown_29d[0] == 0xaa);
    assert(rec.unknown_5fa[5] == 0xaa);
}

// 5. worker-slot-reset (source-1147, VA 0x490D30)
void test_reset_worker_slot() {
    WorkerSlot slot{};
    std::memset(slot.unknown_09c, 0x5a, sizeof(slot.unknown_09c));
    slot.padding_1a5[0] = 0xc1u;
    slot.padding_1a5[1] = 0xc2u;
    slot.padding_1a5[2] = 0xc3u;

    WorkerRecord* dummy_ptrs[4]{};
    slot.record_ptrs = WorkerPointerVector{dummy_ptrs, dummy_ptrs + 3, dummy_ptrs + 4};
    for (std::size_t i = 0; i < kWorkerSlotTripleCount - 1u; ++i) {
        slot.extra_records[i].begin = 0x1000u + static_cast<std::uint32_t>(i) * 16u;
        slot.extra_records[i].end = slot.extra_records[i].begin + 8u;
        slot.extra_records[i].capacity_end = slot.extra_records[i].begin + 12u;
    }
    slot.unit_bits[0] = 1u;
    slot.unit_bits[1] = 2u;
    slot.unit_bits[2] = 3u;
    for (std::uint32_t& w : slot.state_prefix) w = 0xdeadbeefu;
    slot.state_90 = 0x11u;
    slot.flush = 1u;
    slot.flag1 = 2u;
    slot.flag2 = 3u;
    slot.state_suffix[0] = 0xfeedfaceu;
    slot.state_suffix[1] = 0xcafebabeu;
    slot.tail_19c = 9u;
    slot.tail_1a0 = 10u;
    slot.flag_1a4 = 11u;
    slot.tail_1a8 = 12u;

    reset_worker_slot(slot);

    assert(slot.record_ptrs.end == dummy_ptrs);
    assert(slot.record_ptrs.capacity == dummy_ptrs + 4);
    for (std::size_t i = 0; i < kWorkerSlotTripleCount - 1u; ++i) {
        assert(slot.extra_records[i].end == slot.extra_records[i].begin);
        assert(slot.extra_records[i].capacity_end == slot.extra_records[i].begin + 12u);
    }
    for (std::uint32_t bits : slot.unit_bits) assert(bits == kUnitFloatBits);
    for (std::uint32_t w : slot.state_prefix) assert(w == 0u);
    assert(slot.state_90 == 0u);
    assert(slot.flush == 0u);
    assert(slot.flag1 == 0u);
    assert(slot.flag2 == 0u);
    assert(slot.state_suffix[0] == 0u && slot.state_suffix[1] == 0u);
    assert(slot.tail_19c == 0u && slot.tail_1a0 == 0u);
    assert(slot.flag_1a4 == 0u && slot.tail_1a8 == 0u);
    for (std::uint8_t b : slot.unknown_09c) assert(b == 0x5au);
    assert(slot.padding_1a5[0] == 0xc1u && slot.padding_1a5[1] == 0xc2u && slot.padding_1a5[2] == 0xc3u);
}

// 6. worker-queue-record-dispatch (source-1243, VA 0x499120)
void test_dispatch_queue_record() {
    WorkerQueueContext ctx{};
    char buf0[64]{};
    char buf1[64]{};
    char buf2[64]{};
    ctx.text_buffers[0] = WorkerTextBuffer{buf0, 0u, 0x1111u};
    ctx.text_buffers[1] = WorkerTextBuffer{buf1, 4u, 0x2222u};
    ctx.text_buffers[2] = WorkerTextBuffer{buf2, 7u, 0x3333u};

    WorkerQueueRecord vec_storage[3][8]{};
    for (std::size_t i = 0; i < 3; ++i) {
        ctx.queue_vectors[i] = WorkerQueueRecordVector{
            vec_storage[i], vec_storage[i], vec_storage[i] + 8};
    }

    // Disabled (active != 0): returns immediately even with null text.
    ctx.active = 7u;
    ctx.record_index = 2u;
    dispatch_queue_record(ctx, 1u, nullptr, 2u, 0u);
    assert(ctx.text_buffers[2].used == 7u);
    assert(ctx.queue_vectors[0].end == ctx.queue_vectors[0].begin);

    // Enabled: copies string including NUL and appends record via explicit hook.
    ctx.active = 0u;
    ctx.record_index = 1u;
    struct HookEnv {
        int calls = 0;
        WorkerQueueRecord last{};
    } env{};
    auto append_cb = [](WorkerQueueRecordVector* vec, const WorkerQueueRecord* rec, void* ud) {
        auto* e = static_cast<HookEnv*>(ud);
        ++e->calls;
        e->last = *rec;
        *vec->end++ = *rec;
    };
    dispatch_queue_record(ctx, 0x12345678u, "hello", 0xfedcba98u, 2u,
                          WorkerDispatchHooks{append_cb, &env});
    assert(env.calls == 1);
    assert(ctx.text_buffers[1].used == 4u + 6u);
    assert(std::strcmp(buf1 + 4, "hello") == 0);
    assert(vec_storage[2][0].first == 0x12345678u);
    assert(vec_storage[2][0].second == 0xfedcba98u);
    assert(vec_storage[2][0].text == buf1 + 4);
    assert(ctx.queue_vectors[2].end == vec_storage[2] + 1);
}

// 7. worker-collect-slot (source-1988, VA 0x492610)
void test_collect_slot() {
    WorkerQueueContext ctx{};
    WorkerThreadState owner{};
    owner.completion_events[0] = 0x50u;
    owner.completion_events[1] = 0x51u;
    owner.results[0] = 0xaaa00001u;
    owner.results[1] = 0xbbb00002u;
    owner.shutting_down = 0u;

    WorkerRecord r0{}, r1{}, r2{};
    r0.start_1 = 1u; r0.current_1 = 9u;
    r1.start_1 = 2u; r1.current_1 = 8u;
    r2.start_1 = 3u; r2.current_1 = 7u;

    // Place records in slot 1; initial slot_index = 0, wait callback switches slot_index to 1!
    WorkerRecord* slot1_ptrs[4] = {&r0, &r1, nullptr, nullptr};
    ctx.slots[1].record_ptrs = WorkerPointerVector{slot1_ptrs, slot1_ptrs + 2, slot1_ptrs + 4};
    ctx.slots[1].flush = 1u;

    // Recycled vector starts full (cap 1) so ensure_spare must grow it.
    std::vector<WorkerRecord*> recycled_backing(1u, nullptr);
    ctx.recycled = WorkerPointerVector{
        recycled_backing.data(), recycled_backing.data() + 1, recycled_backing.data() + 1};

    struct CollectEnv {
        WorkerQueueContext* ctx = nullptr;
        WorkerRecord* extra_rec = nullptr;
        std::vector<WorkerRecord*>* backing = nullptr;
        std::vector<std::uint32_t> waited_handles;
        int ensure_spare_calls = 0;
        bool extended_once = false;
    } env{&ctx, &r2, &recycled_backing, {}, 0, false};

    auto wait_cb = [](std::uint32_t handle, std::uint32_t timeout, void* ud) -> std::uint32_t {
        auto* e = static_cast<CollectEnv*>(ud);
        assert(timeout == kWaitInfinite);
        e->waited_handles.push_back(handle);
        e->ctx->slot_index = 1u; // Mutate slot_index during wait!
        return 0u;
    };
    auto reset_rec_cb = [](WorkerRecord* rec, void* ud) {
        auto* e = static_cast<CollectEnv*>(ud);
        reset_worker_record(*rec);
        // Simulate callback extending slot record range during iteration.
        if (!e->extended_once) {
            e->extended_once = true;
            *e->ctx->current_slot->record_ptrs.end++ = e->extra_rec;
        }
    };
    auto ensure_spare_cb = [](WorkerPointerVector* vec, void* ud) {
        auto* e = static_cast<CollectEnv*>(ud);
        ++e->ensure_spare_calls;
        const std::size_t count = static_cast<std::size_t>(vec->end - vec->begin);
        e->backing->resize(count + 4u);
        vec->begin = e->backing->data();
        vec->end = vec->begin + count;
        vec->capacity = vec->begin + e->backing->size();
    };

    ctx.slot_index = 0u;
    WorkerCollectHooks hooks{};
    hooks.wait_for_single_object = wait_cb;
    hooks.reset_record = reset_rec_cb;
    hooks.ensure_spare = ensure_spare_cb;
    hooks.user_data = &env;

    std::uint32_t result = collect_slot(ctx, owner, hooks);
    // Result comes from pre-wait index 0, while selected slot comes from post-wait index 1.
    assert(result == 0xaaa00001u);
    assert(env.waited_handles.size() == 1u && env.waited_handles[0] == 0x50u);
    assert(ctx.current_slot == &ctx.slots[1]);
    assert(env.ensure_spare_calls == 1);
    assert(ctx.recycled.end - ctx.recycled.begin == 4); // 1 existing + 3 collected (r0, r1, r2)
    assert(ctx.recycled.begin[1] == &r0);
    assert(ctx.recycled.begin[2] == &r1);
    assert(ctx.recycled.begin[3] == &r2);
    assert(r0.current_1 == 1u && r1.current_1 == 2u && r2.current_1 == 3u);
    assert(ctx.slots[1].record_ptrs.end == ctx.slots[1].record_ptrs.begin);
    assert(ctx.slots[1].flush == 0u);
    assert(ctx.slots[1].unit_bits[0] == kUnitFloatBits);

    // When shutting_down != 0, wait is skipped.
    owner.shutting_down = 1u;
    env.waited_handles.clear();
    std::uint32_t res2 = collect_slot(ctx, owner, hooks);
    assert(res2 == 0xbbb00002u);
    assert(env.waited_handles.empty());
}

// 8. worker-flush-slot (source-1996, VA 0x492730)
void test_flush_slot() {
    WorkerQueueContext ctx{};
    WorkerThreadState events{};
    WorkerClock clock{};

    events.work_events[0] = 0x40u;
    events.work_events[1] = 0x41u;
    events.completion_events[0] = 0x50u;
    events.completion_events[1] = 0x51u;

    WorkerQueueRecord q0[4]{}, q1[4]{}, q2[4]{};
    ctx.queue_vectors[0] = WorkerQueueRecordVector{q0, q0 + 2, q0 + 4};
    ctx.queue_vectors[1] = WorkerQueueRecordVector{q1, q1 + 3, q1 + 4};
    ctx.queue_vectors[2] = WorkerQueueRecordVector{q2, q2 + 1, q2 + 4};
    ctx.cursor30 = 0x100u;
    ctx.cursor34 = 0x200u;
    ctx.flag1 = 0x34u;
    ctx.flag2 = 0x56u;
    ctx.text_buffers[0].used = 10u;
    ctx.text_buffers[1].used = 20u;
    ctx.text_buffers[2].used = 30u;

    Vb0Pair retained_obj{};
    retained_obj.init(1u);
    RetainedWorkerRecord retained[1]{};
    retained[0].object = &retained_obj.obj;
    ctx.retained_records = WorkerRecordRange{retained, retained + 1};

    struct FlushEnv {
        std::vector<std::string> log;
        int released = 0;
    } env{};
    auto on_release = [](WorkerReleaseOwner*, int flags, void* ud) {
        assert(flags == 1);
        auto* e = static_cast<FlushEnv*>(ud);
        ++e->released;
        e->log.push_back("release");
    };
    auto reset_ev = [](std::uint32_t h, void* ud) -> std::int32_t {
        static_cast<FlushEnv*>(ud)->log.push_back("reset:" + std::to_string(h));
        return 1;
    };
    auto set_ev = [](std::uint32_t h, void* ud) -> std::int32_t {
        static_cast<FlushEnv*>(ud)->log.push_back("set:" + std::to_string(h));
        return 1;
    };
    auto adv_clock = [](WorkerClock* c, void* ud) {
        static_cast<FlushEnv*>(ud)->log.push_back("clock:" + std::to_string(c->index));
    };

    WorkerFlushHooks hooks{};
    hooks.reset_event = reset_ev;
    hooks.set_event = set_ev;
    hooks.advance_clock = adv_clock;
    hooks.release_hooks = WorkerReleaseHooks{on_release, &env};
    hooks.user_data = &env;

    // First flush with flag == 0: does NOT clear retained_records or cursors.
    ctx.current_slot = &ctx.slots[0];
    ctx.slot_index = 0u;
    ctx.record_index = 2u; // Wraps to 0, clears text_buffers[0].used
    clock.index = 2u;      // Wraps to 0 before advance_clock
    flush_slot(ctx, events, clock, 0u, hooks);

    assert(ctx.slots[0].flush == 0u);
    assert(ctx.slots[0].flag1 == 0x34u && ctx.slots[0].flag2 == 0x56u);
    assert(ctx.cursor34 == 0x200u);
    assert(ctx.queue_vectors[0].end == q0 + 2);
    assert(env.released == 0);
    assert(events.published_slots[0] == &ctx.slots[0]);
    assert(ctx.current_slot == nullptr);
    assert(ctx.slot_index == 1u);
    assert(clock.index == 0u && ctx.clock_index == 0u);
    assert(ctx.record_index == 0u);
    assert(ctx.text_buffers[0].used == 0u && ctx.text_buffers[1].used == 20u);
    assert(ctx.flush_count == 1u);

    // Second flush with flag == 1: clears cursors, retained records, and queue_vectors[0..1] (leaves [2]).
    env.log.clear();
    ctx.current_slot = &ctx.slots[1];
    flush_slot(ctx, events, clock, 1u, hooks);

    assert(ctx.slots[1].flush == 1u);
    assert(ctx.cursor34 == 0x100u);
    assert(ctx.retained_records.end == ctx.retained_records.begin);
    assert(ctx.queue_vectors[0].end == q0);
    assert(ctx.queue_vectors[1].end == q1);
    assert(ctx.queue_vectors[2].end == q2 + 1); // Untouched by flush!
    assert(env.released == 1);
    assert(events.published_slots[1] == &ctx.slots[1]);
    assert(ctx.slot_index == 0u); // Wrapped 2 -> 0
    assert(ctx.record_index == 1u);
    assert(ctx.text_buffers[1].used == 0u);
    assert(ctx.flush_count == 2u);
    assert(env.log.size() == 4u);
    assert(env.log[0] == "release");
    assert(env.log[1] == "reset:81");
    assert(env.log[2] == "set:65");
    assert(env.log[3] == "clock:1");
}

// 9 & 10. Full linked pipeline: worker-stop-cleanup -> worker-prepare-cleanup ->
//         collect_slot + flush_slot + record/slot/reference/retained clears
//         (source-2005 VA 0x498F50, source-2013 VA 0x498E00).
void test_prepare_and_stop_cleanup_linked() {
    struct Env {
        WorkerQueueContext* ctx = nullptr;
        std::vector<std::string> log;
        WorkerResourceRegistry created_registry{};
        std::vector<WorkerResourceEntry*> marked_resources;
        int create_calls = 0;
    };

    auto wait_cb = [](std::uint32_t h, std::uint32_t timeout, void* ud) -> std::uint32_t {
        auto* e = static_cast<Env*>(ud);
        assert(timeout == kWaitInfinite);
        assert(e->ctx->cleaning == 0x7eu); // During prepare_cleanup, cleaning not yet set to 1.
        e->log.push_back("wait:" + std::to_string(h));
        return 0u;
    };
    auto set_cb = [](std::uint32_t h, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        assert(e->ctx->cleaning == 0x7eu);
        e->log.push_back("set:" + std::to_string(h));
        return 1;
    };
    auto reset_cb = [](std::uint32_t h, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        assert(e->ctx->cleaning == 0x7eu);
        e->log.push_back("reset:" + std::to_string(h));
        return 1;
    };
    auto adv_clock = [](WorkerClock* c, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(e->ctx->cleaning == 0x7eu);
        e->log.push_back("clock:" + std::to_string(c->index));
    };
    auto release_cb = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(flags == 1);
        assert(owner->references == 0u);
        e->log.push_back("release:" + std::to_string(e->ctx->cleaning));
    };
    auto create_reg_cb = [](void* ud) -> WorkerResourceRegistry* {
        auto* e = static_cast<Env*>(ud);
        assert(e->ctx->cleaning == 1u);
        ++e->create_calls;
        e->log.push_back("create_registry");
        return &e->created_registry;
    };
    auto mark_chain_cb = [](WorkerResourceEntry* res, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(e->ctx->cleaning == 1u);
        e->marked_resources.push_back(res);
        e->log.push_back("mark:" + std::to_string(res->pool_index));
    };

    // Scenario A: active worker (restarts after prepare), lazy null registry creation.
    {
        WorkerQueueContext ctx{};
        WorkerThreadState state{};
        WorkerClock clock{};
        state.work_events[0] = 0x40u;
        state.work_events[1] = 0x41u;
        state.completion_events[0] = 0x50u;
        state.completion_events[1] = 0x51u;
        state.shutting_down = 1u;

        ctx.event_c0 = 0x10u;
        ctx.event_c4 = 0x20u;
        ctx.event_c8 = 0x30u;
        ctx.saved_cc = 0x1357u;
        ctx.active = 1u;
        ctx.cleaning = 0x7eu;
        ctx.cursor30 = 0x1234u;
        ctx.cursor34 = 0x3456u;

        WorkerCleanupMarked mark_obj{};
        mark_obj.mark = 0x55u;
        WorkerCleanupMarked* mark_ptrs[1] = {&mark_obj};
        WorkerCleanupList mark_list{mark_ptrs, mark_ptrs + 1};
        WorkerCleanupList* mark_list_ptr = &mark_list;

        WorkerResourceRegistry* reg_ptr = nullptr;
        Env env{&ctx, {}, {}, {}, 0};

        WorkerStopCleanupHooks hooks{};
        hooks.registry = &reg_ptr;
        hooks.create_registry = create_reg_cb;
        hooks.mark_pool_chain = mark_chain_cb;
        hooks.release_hooks = WorkerReleaseHooks{release_cb, &env};
        hooks.user_data = &env;

        hooks.prepare_hooks.wait_for_single_object = wait_cb;
        hooks.prepare_hooks.set_event = set_cb;
        hooks.prepare_hooks.reset_event = reset_cb;
        hooks.prepare_hooks.cleanup_list = &mark_list_ptr;
        hooks.prepare_hooks.thread_state = &state;
        hooks.prepare_hooks.clock = &clock;
        hooks.prepare_hooks.flush_hooks.reset_event = reset_cb;
        hooks.prepare_hooks.flush_hooks.set_event = set_cb;
        hooks.prepare_hooks.flush_hooks.advance_clock = adv_clock;
        hooks.prepare_hooks.flush_hooks.release_hooks = hooks.release_hooks;
        hooks.prepare_hooks.flush_hooks.user_data = &env;
        hooks.prepare_hooks.release_hooks = hooks.release_hooks;
        hooks.prepare_hooks.user_data = &env;

        stop_cleanup(ctx, hooks);

        assert(ctx.cleaning == 0u);
        assert(ctx.active == 1u);          // Restarted because saved_cc != 0!
        assert(ctx.saved_cc == 0x1357u);
        assert(mark_obj.mark == 1u);
        assert(ctx.cursor34 == 0x1234u);
        assert(ctx.flush_count == 2u);
        assert(env.create_calls == 1);
        assert(reg_ptr == &env.created_registry);
        // Verify active pause sequence + 2 flushes + restart set_event(c0) + lazy registry creation.
        assert(env.log.size() == 12u);
        assert(env.log[0] == "wait:48");   // event_c8 = 0x30
        assert(env.log[1] == "set:16");    // event_c0 = 0x10
        assert(env.log[2] == "wait:32");   // event_c4 = 0x20
        assert(env.log[3] == "reset:48");  // event_c8 = 0x30
        assert(env.log[10] == "set:16");   // restart set_event(c0)
        assert(env.log[11] == "create_registry");
    }

    // Scenario B: populated registry with retained & non-retained groups, null entries,
    //             shared refcounts, and inactive worker (no pause/restart).
    {
        WorkerQueueContext ctx{};
        WorkerThreadState state{};
        WorkerClock clock{};
        state.shutting_down = 1u;
        ctx.active = 0u;
        ctx.cleaning = 0x7eu;

        Vb4Pair p0{}, p1{}, p2{};
        p0.init(1u); // Releases when group 0 runs
        p1.init(2u); // Decrements to 1, does not release
        p2.init(1u); // In retained group 1 -> must NOT be touched

        WorkerResourceEntry res[4]{};
        res[0] = WorkerResourceEntry{0u, &p0.obj};
        res[1] = WorkerResourceEntry{1u, &p1.obj};
        res[2] = WorkerResourceEntry{2u, &p2.obj};
        res[3] = WorkerResourceEntry{3u, nullptr}; // Null reference, still marked!

        WorkerResourceEntry* entries[5] = {&res[0], nullptr, &res[1], &res[2], &res[3]};
        WorkerResourceGroup groups[3]{};
        groups[0] = WorkerResourceGroup{entries + 0, entries + 3, 0u}; // res[0], null, res[1]
        groups[1] = WorkerResourceGroup{entries + 3, entries + 4, 1u}; // retained!
        groups[2] = WorkerResourceGroup{entries + 4, entries + 5, 0u}; // res[3]
        WorkerResourceGroup* group_ptrs[3] = {&groups[0], &groups[1], &groups[2]};

        WorkerResourceRegistry reg{group_ptrs, group_ptrs + 3, group_ptrs + 3};
        WorkerResourceRegistry* reg_ptr = &reg;

        Env env{&ctx, {}, {}, {}, 0};
        WorkerStopCleanupHooks hooks{};
        hooks.registry = &reg_ptr;
        hooks.create_registry = create_reg_cb;
        hooks.mark_pool_chain = mark_chain_cb;
        hooks.release_hooks = WorkerReleaseHooks{release_cb, &env};
        hooks.user_data = &env;
        hooks.prepare_hooks.thread_state = &state;
        hooks.prepare_hooks.clock = &clock;
        hooks.prepare_hooks.user_data = &env;

        stop_cleanup(ctx, hooks);

        assert(ctx.cleaning == 0u);
        assert(env.create_calls == 0); // Existing registry reused.
        assert(res[0].reference == nullptr);
        assert(res[1].reference == nullptr);
        assert(res[2].reference == &p2.obj); // Retained group untouched!
        assert(p0.owner.references == 0u);
        assert(p1.owner.references == 1u);
        assert(p2.owner.references == 1u);
        assert(env.marked_resources.size() == 3u);
        assert(env.marked_resources[0] == &res[0]);
        assert(env.marked_resources[1] == &res[1]);
        assert(env.marked_resources[2] == &res[3]);
    }
}

// 11. worker-dispatch (source-237, VA 0x48DC50)
void test_worker_dispatch() {
    class MockWorker final : public WorkerRunnable {
    public:
        std::uint32_t expected_return = 0;
        int run_calls = 0;
        WorkerRunnable* deleting_wrapper(std::uint32_t) override { return this; }
        bool start(bool) override { return true; }
        std::uint32_t run() override {
            ++run_calls;
            return expected_return;
        }
    };

    const std::uint32_t codes[] = {0u, 1u, 0x12345678u, 0xffffffffu};
    for (std::uint32_t code : codes) {
        MockWorker mock{};
        mock.expected_return = code;
        const std::uint32_t result = worker_dispatch(static_cast<WorkerRunnable*>(&mock));
        assert(result == code);
        assert(mock.run_calls == 1);
    }
}

// 12 & 13. worker-destroy (source-238, VA 0x48DBB0) & worker-delete (source-240, VA 0x48DB80)
void test_destroy_and_delete_worker_thread() {
    struct Env {
        WorkerThreadBase* worker = nullptr;
        std::vector<std::string> log;
        std::uint32_t closed_handle = 0;
        void* deleted_ptr = nullptr;
    };

    auto close_cb = [](std::uint32_t handle, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        // vtable must already be reset to kWorkerBaseVtable before CloseHandle.
        assert(e->worker->vtable == kWorkerBaseVtable);
        e->closed_handle = handle;
        e->log.push_back("close:" + std::to_string(handle));
        // Mutating worker.handle inside callback proves original snapshotted handle before reset.
        return 0;
    };
    auto delete_cb = [](void* ptr, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->deleted_ptr = ptr;
        e->log.push_back("delete");
    };

    // destroy_worker_thread never calls delete_storage and never clears handle/priority/thread_id.
    {
        WorkerThreadBase w{0x12345678u, 2u, 0x4444u, 0x9999u};
        Env env{&w, {}, 0u, nullptr};
        destroy_worker_thread(w, WorkerLifecycleHooks{close_cb, delete_cb, &env});
        assert(w.vtable == kWorkerBaseVtable);
        assert(w.priority_mode == 2u);
        assert(w.handle == 0x4444u);
        assert(w.thread_id == 0x9999u);
        assert(env.closed_handle == 0x4444u);
        assert(env.deleted_ptr == nullptr);
        assert(env.log.size() == 1u && env.log[0] == "close:17476");
    }

    // delete_worker_thread: flags even (bit 0 == 0) does NOT delete; flags odd (bit 0 == 1) deletes.
    for (std::uint32_t flags : {0u, 2u, 0xfffffffeu, 1u, 3u, 0xffffffffu}) {
        WorkerThreadBase w{0xdeadbeefu, 1u, 0x7777u, 0x8888u};
        Env env{&w, {}, 0u, nullptr};
        WorkerThreadBase* ret =
            delete_worker_thread(w, flags, WorkerLifecycleHooks{close_cb, delete_cb, &env});
        assert(ret == &w);
        assert(w.vtable == kWorkerBaseVtable);
        assert(w.handle == 0x7777u);
        assert(env.closed_handle == 0x7777u);
        if ((flags & 1u) != 0u) {
            assert(env.deleted_ptr == &w);
            assert(env.log.size() == 2u && env.log[1] == "delete");
        } else {
            assert(env.deleted_ptr == nullptr);
            assert(env.log.size() == 1u);
        }
    }
}

// 14. worker-start (source-242, VA 0x48DBC0)
void test_start_worker_thread() {
    struct Env {
        std::uint32_t next_handle = 0;
        std::uint32_t next_tid = 0x5555u;
        std::uint32_t mutate_priority_mode = 0xffffffffu;
        std::uint32_t observed_initflag = 0;
        WorkerThreadEntryFn observed_entry = nullptr;
        void* observed_arglist = nullptr;
        int set_priority_calls = 0;
        std::int32_t observed_priority = 99;
    };

    auto begin_cb = [](void* sec, std::uint32_t stack, WorkerThreadEntryFn entry,
                       void* arglist, std::uint32_t initflag, std::uint32_t* tid,
                       void* ud) -> std::uint32_t {
        auto* e = static_cast<Env*>(ud);
        assert(sec == nullptr && stack == 0u);
        e->observed_entry = entry;
        e->observed_arglist = arglist;
        e->observed_initflag = initflag;
        *tid = e->next_tid;
        if (e->mutate_priority_mode != 0xffffffffu) {
            static_cast<WorkerThreadBase*>(arglist)->priority_mode = e->mutate_priority_mode;
        }
        return e->next_handle;
    };
    auto prio_cb = [](std::uint32_t, std::int32_t prio, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        ++e->set_priority_calls;
        e->observed_priority = prio;
        return 0; // Ignored failure return!
    };

    // Case A: -1 sentinel returns false and skips SetThreadPriority.
    {
        WorkerThreadBase w{kWorkerBaseVtable, 2u, 0x1111u, 0u};
        Env env{};
        env.next_handle = kInvalidThreadHandle;
        env.next_tid = 0xaaaa1111u;
        WorkerStartHooks hooks{begin_cb, prio_cb, &worker_dispatch, &env};
        assert(!start_worker_thread(w, true, hooks));
        assert(w.handle == kInvalidThreadHandle);
        assert(w.thread_id == 0xaaaa1111u);
        assert(env.observed_initflag == kCreateSuspendedFlag);
        assert(env.observed_entry == &worker_dispatch);
        assert(env.observed_arglist == &w);
        assert(env.set_priority_calls == 0);
    }

    // Case B: handle == 0 is treated as success; priority_mode mapping 0->-1, 1->0, 2->+1, 7->0.
    const std::pair<std::uint32_t, std::int32_t> modes[] = {
        {0u, -1}, {1u, 0}, {2u, 1}, {7u, 0},
    };
    for (const auto& mp : modes) {
        WorkerThreadBase w{kWorkerBaseVtable, 99u, 0x1111u, 0u};
        Env env{};
        env.next_handle = 0u; // Zero handle still succeeds!
        env.mutate_priority_mode = mp.first;
        WorkerStartHooks hooks{begin_cb, prio_cb, &worker_dispatch, &env};
        assert(start_worker_thread(w, false, hooks));
        assert(w.handle == 0u);
        assert(env.observed_initflag == 0u);
        assert(env.set_priority_calls == 1);
        assert(env.observed_priority == mp.second);
    }
}

// 15. worker-thread-create (source-1972, VA 0x528120)
void test_create_application_worker() {
    struct Env {
        std::vector<std::string> log;
        std::uint32_t next_events[2]{0x101u, 0x102u};
        std::size_t event_idx = 0;
        std::uint32_t next_handle = 0x201u;
        std::uint32_t mutate_priority = 0xffffffffu;
        std::int32_t observed_priority = 99;
        void* observed_arglist = nullptr;
    };

    auto create_ev = [](void* sec, std::int32_t manual, std::int32_t initial,
                        const char* name, void* ud) -> std::uint32_t {
        auto* e = static_cast<Env*>(ud);
        assert(sec == nullptr && manual == 1 && initial == 0 && name == nullptr);
        const std::uint32_t h = e->next_events[e->event_idx++];
        e->log.push_back("create_event:" + std::to_string(h));
        return h;
    };
    auto begin_cb = [](void* sec, std::uint32_t stack, WorkerThreadEntryFn entry,
                       void* arglist, std::uint32_t initflag, std::uint32_t* tid,
                       void* ud) -> std::uint32_t {
        auto* e = static_cast<Env*>(ud);
        assert(sec == nullptr && stack == 0u && initflag == 0u && entry == &worker_dispatch);
        e->observed_arglist = arglist;
        *tid = 0x3333u;
        if (e->mutate_priority != 0xffffffffu) {
            static_cast<WorkerThreadBase*>(arglist)->priority_mode = e->mutate_priority;
        }
        e->log.push_back("begin_thread");
        return e->next_handle;
    };
    auto prio_cb = [](std::uint32_t h, std::int32_t prio, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        e->observed_priority = prio;
        e->log.push_back("set_priority:" + std::to_string(h) + ":" + std::to_string(prio));
        return 1;
    };
    auto wait_cb = [](std::uint32_t h, std::uint32_t timeout, void* ud) -> std::uint32_t {
        auto* e = static_cast<Env*>(ud);
        assert(timeout == kWaitInfinite);
        e->log.push_back("wait:" + std::to_string(h));
        return 0u;
    };

    // Case A: normal start, verify order, embedded &worker.thread arg, untouched fields.
    {
        ApplicationWorker w{};
        w.field_20 = 0x11223344u;
        w.field_24 = 0x55667788u;
        w.stop = 0xffu;
        w.padding[0] = 0xa1u;
        w.padding[1] = 0xa2u;
        w.padding[2] = 0xa3u;

        Env env{};
        env.mutate_priority = 2u; // high -> +1
        ApplicationWorkerHooks hooks{create_ev, begin_cb, prio_cb, wait_cb, &worker_dispatch, &env};
        ApplicationWorker* ret = create_application_worker(w, 0xfedcba98u, hooks);
        assert(ret == &w);
        assert(w.outer_vtable == kAppWorkerOuterVtable);
        assert(w.owner == 0xfedcba98u);
        assert(w.thread.vtable == kAppWorkerInnerVtable);
        assert(w.thread.priority_mode == 2u);
        assert(w.thread.handle == 0x201u);
        assert(w.thread.thread_id == 0x3333u);
        assert(w.completion_event == 0x101u);
        assert(w.request_event == 0x102u);
        assert(w.stop == 0u);
        assert(w.field_20 == 0x11223344u);
        assert(w.field_24 == 0x55667788u);
        assert(w.padding[0] == 0xa1u && w.padding[1] == 0xa2u && w.padding[2] == 0xa3u);
        assert(env.observed_arglist == &w.thread);
        assert(env.log.size() == 5u);
        assert(env.log[0] == "create_event:257");
        assert(env.log[1] == "create_event:258");
        assert(env.log[2] == "begin_thread");
        assert(env.log[3] == "set_priority:513:1");
        assert(env.log[4] == "wait:257");
    }

    // Case B: thread_handle == -1 skips set_priority but STILL waits on completion_event.
    {
        ApplicationWorker w{};
        Env env{};
        env.next_handle = kInvalidThreadHandle;
        ApplicationWorkerHooks hooks{create_ev, begin_cb, prio_cb, wait_cb, &worker_dispatch, &env};
        create_application_worker(w, 0u, hooks);
        assert(env.log.size() == 4u);
        assert(env.log[2] == "begin_thread");
        assert(env.log[3] == "wait:257");
    }
}

// 16. worker-state-construct (source-410, VA 0x4242E0)
void test_construct_worker_state() {
    WorkerState st{};
    std::memset(static_cast<void*>(&st), 0xcd, sizeof(st));
    WorkerState* ret = construct_worker_state(st);
    assert(ret == &st);
    for (std::size_t i = 0; i < 24u; ++i) {
        std::uint32_t bits = 0u;
        std::memcpy(&bits, &st.values[i], sizeof(bits));
        assert(bits == 0x3f19999au); // Exact IEEE binary32 0.6f
        assert(st.zero_words_a[i] == 0u);
        assert(st.zero_words_b[i] == 0u);
        assert(st.state_words[i] == 2u);
    }
    for (std::uint8_t b : st.flag_bytes) {
        assert(b == 0u);
    }
    for (const WorkerStateRecord& r : st.records) {
        assert(r.words[0] == 0u && r.words[1] == 0u && r.words[2] == 0u);
    }
}

// 17. worker-embedded-construct (source-2000, VA 0x482BC0)
void test_construct_worker_embedded() {
    WorkerEmbedded emb{};
    std::memset(static_cast<void*>(&emb), 0xaa, sizeof(emb));
    emb.untouched_62 = 0xbeefu;

    WorkerEmbedded* backing[4]{};
    WorkerEmbeddedManager mgr{};
    mgr.workers = WorkerEmbeddedVector{backing, backing, backing + 4};

    struct Env {
        WorkerEmbeddedManager* mgr = nullptr;
        int get_calls = 0;
        int append_calls = 0;
    } env{&mgr, 0, 0};

    auto get_mgr = [](void* ud) -> WorkerEmbeddedManager* {
        auto* e = static_cast<Env*>(ud);
        ++e->get_calls;
        return e->mgr;
    };
    auto append_cb = [](WorkerEmbeddedVector* vec, WorkerEmbedded* w, void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->append_calls;
        assert(w->vtable == kWorkerEmbeddedVtable);
        *vec->end++ = w;
    };

    WorkerEmbedded* ret = construct_worker_embedded(
        emb, WorkerEmbeddedHooks{get_mgr, append_cb, &env});
    assert(ret == &emb);
    assert(emb.vtable == kWorkerEmbeddedVtable);
    for (std::size_t i = 0; i < 12u; ++i) {
        assert(emb.transform.values[i] == ((i == 0u || i == 4u || i == 8u) ? 1.0f : 0.0f));
    }
    for (std::uint32_t w : emb.unknown_34) assert(w == 0u);
    assert(emb.unknown_50 == 10.0f);
    for (std::uint32_t w : emb.unknown_54) assert(w == 0u);
    assert(emb.flags_60 == 1u);
    assert(emb.untouched_62 == 0xbeefu); // Preserved!
    for (std::uint32_t w : emb.unknown_64) assert(w == 0u);
    assert(env.get_calls == 1 && env.append_calls == 1);
    assert(mgr.workers.end == backing + 1 && backing[0] == &emb);
}

// 18. worker-resource-name-handle-construct (source-1710, VA 0x418010)
void test_construct_resource_name_handle() {
    struct Env {
        WorkerResourceNamePool* pool = nullptr;
        std::vector<std::string> log;
        std::int32_t lookup_result = -1;
        std::int32_t insert_result = 0;
        std::uint32_t temp_capacity = 15u;
        char heap_buf[64]{};
        void* released_ptr = nullptr;
        int normalize_calls = 0;
    };

    auto normalize_cb = [](rr::recovered::InlineNarrowText* out, const char* name, void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->normalize_calls;
        e->log.push_back(std::string("norm:") + name);
        const std::size_t len = std::strlen(name);
        out->length = static_cast<std::uint32_t>(len);
        out->capacity = e->temp_capacity;
        if (e->temp_capacity >= 16u) {
            std::memcpy(e->heap_buf, name, len + 1u);
            char* ptr = e->heap_buf;
            std::memcpy(out->buffer, &ptr, sizeof(ptr));
        } else {
            std::memcpy(out->buffer, name, len + 1u);
        }
    };
    auto lookup_cb = [](const char* norm, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        e->log.push_back(std::string("lookup:") + norm);
        return e->lookup_result;
    };
    auto insert_cb = [](const char* norm, void* ud) -> std::int32_t {
        auto* e = static_cast<Env*>(ud);
        e->log.push_back(std::string("insert:") + norm);
        return e->insert_result;
    };
    auto get_pool_cb = [](void* ud) -> WorkerResourceNamePool* {
        auto* e = static_cast<Env*>(ud);
        e->log.push_back("get_pool");
        return e->pool;
    };
    auto release_cb = [](void* ptr, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->released_ptr = ptr;
        e->log.push_back("release_temp");
    };

    std::int16_t map_storage[8] = {-1, 0, 1, 2, 0, 0, 0, 0};
    WorkerResourceNameRecord rec_storage[6]{};
    rec_storage[0].references = 10u; // slot -1 (when records = &rec_storage[1])
    rec_storage[1].references = 5u;  // slot 0
    rec_storage[2].references = 0xffffffffu; // slot 1 (tests wraparound -> 0)
    rec_storage[3].references = 2u;  // slot 2

    WorkerResourceNamePool pool{};
    pool.index_map = &map_storage[1]; // Allows index -1 safely!
    pool.records = &rec_storage[1];   // Allows slot -1 safely!

    // Case A: null and empty names return early with index = -1 and zero callbacks.
    {
        Env env{&pool, {}, 0, 0, 15u, {}, nullptr, 0};
        WorkerResourceNameHandleHooks hooks{
            normalize_cb, lookup_cb, insert_cb, get_pool_cb, release_cb, &env};
        WorkerResourceNameHandle h1{42};
        assert(construct_resource_name_handle(h1, nullptr, hooks) == &h1);
        assert(h1.index == -1);
        WorkerResourceNameHandle h2{99};
        assert(construct_resource_name_handle(h2, "", hooks) == &h2);
        assert(h2.index == -1);
        assert(env.normalize_calls == 0 && env.log.empty());
    }

    // Case B: lookup hit with SSO (capacity == 15 -> NO release_temp), wraparound refcount.
    {
        Env env{&pool, {}, 1, 99, 15u, {}, nullptr, 0};
        WorkerResourceNameHandleHooks hooks{
            normalize_cb, lookup_cb, insert_cb, get_pool_cb, release_cb, &env};
        WorkerResourceNameHandle h{-9};
        construct_resource_name_handle(h, "short_name", hooks);
        assert(h.index == 1);
        assert(rec_storage[2].references == 0u); // 0xffffffff + 1 wraps to 0
        assert(env.released_ptr == nullptr);
        assert(env.log.size() == 3u);
        assert(env.log[0] == "norm:short_name");
        assert(env.log[1] == "lookup:short_name");
        assert(env.log[2] == "get_pool");
    }

    // Case C: lookup miss (< 0, e.g. -5) falls through to insert, heap temporary (capacity == 16) released.
    {
        Env env{&pool, {}, -5, 2, 16u, {}, nullptr, 0};
        WorkerResourceNameHandleHooks hooks{
            normalize_cb, lookup_cb, insert_cb, get_pool_cb, release_cb, &env};
        WorkerResourceNameHandle h{};
        construct_resource_name_handle(h, "longer_resource_name_0123", hooks);
        assert(h.index == 2);
        assert(rec_storage[3].references == 3u);
        assert(env.released_ptr == env.heap_buf);
        assert(env.log.size() == 5u);
        assert(env.log[2] == "insert:longer_resource_name_0123");
        assert(env.log[3] == "get_pool");
        assert(env.log[4] == "release_temp");
    }

    // Case D: negative insert result (-1) and negative int16 slot (-1) handled portably.
    {
        Env env{&pool, {}, -1, -1, 15u, {}, nullptr, 0};
        WorkerResourceNameHandleHooks hooks{
            normalize_cb, lookup_cb, insert_cb, get_pool_cb, release_cb, &env};
        WorkerResourceNameHandle h{};
        construct_resource_name_handle(h, "neg", hooks);
        assert(h.index == -1);
        assert(rec_storage[0].references == 11u);
    }
}

// 19. worker-resource-handle-set (source-1903, VA 0x43F140)
void test_set_worker_resource_handle() {
    struct Env {
        WorkerResourceNamePool* pool = nullptr;
        WorkerManagedResource* resource = nullptr;
        WorkerResourceNameHandle* source = nullptr;
        int get_calls = 0;
        int remove_calls = 0;
        std::int32_t removed_handle = -999;
        int mark_calls = 0;
        bool mutate_source_in_remove = false;
        std::int32_t mutated_source_value = -1;
    };

    auto get_pool_cb = [](void* ud) -> WorkerResourceNamePool* {
        auto* e = static_cast<Env*>(ud);
        ++e->get_calls;
        return e->pool;
    };
    auto remove_cb = [](WorkerResourceNamePool*, std::int32_t h, void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->remove_calls;
        e->removed_handle = h;
        if (e->mutate_source_in_remove) {
            e->source->index = e->mutated_source_value;
        }
    };
    auto mark_cb = [](WorkerManagedResource* res, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(res == e->resource);
        ++e->mark_calls;
    };

    std::int16_t map[4] = {0, 1, 2, 3};
    WorkerResourceNameRecord recs[4]{};
    WorkerResourceNamePool pool{};
    pool.index_map = map;
    pool.records = recs;

    // Case A: unchanged handle -> zero pool calls, still calls mark_chain once.
    {
        WorkerManagedResource res{};
        res.handle = 1;
        recs[1].references = 3u;
        WorkerResourceNameHandle src{1};
        Env env{&pool, &res, &src, 0, 0, -999, 0, false, -1};
        set_worker_resource_handle(
            res, src, WorkerResourceHandleSetHooks{get_pool_cb, remove_cb, mark_cb, &env});
        assert(env.get_calls == 0 && env.remove_calls == 0 && env.mark_calls == 1);
        assert(recs[1].references == 3u);
    }

    // Case B: old drops 1->0 triggers remove_handle (2nd get_pool), remove mutates source to handle 2 (3rd get_pool).
    {
        WorkerManagedResource res{};
        res.handle = 0;
        recs[0].references = 1u;
        recs[1].references = 5u;
        recs[2].references = 7u;
        WorkerResourceNameHandle src{1};
        Env env{&pool, &res, &src, 0, 0, -999, 0, true, 2};
        set_worker_resource_handle(
            res, src, WorkerResourceHandleSetHooks{get_pool_cb, remove_cb, mark_cb, &env});
        assert(env.get_calls == 3);
        assert(env.remove_calls == 1 && env.removed_handle == 0);
        assert(env.mark_calls == 1);
        assert(res.handle == 2); // Reloaded mutated source!
        assert(recs[0].references == 0u);
        assert(recs[1].references == 5u);
        assert(recs[2].references == 8u);
    }

    // Case C: wraparound 0 -> 0xffffffff does NOT trigger remove_handle; negative new handle skips retain.
    {
        WorkerManagedResource res{};
        res.handle = 0;
        recs[0].references = 0u;
        WorkerResourceNameHandle src{-1};
        Env env{&pool, &res, &src, 0, 0, -999, 0, false, -1};
        set_worker_resource_handle(
            res, src, WorkerResourceHandleSetHooks{get_pool_cb, remove_cb, mark_cb, &env});
        assert(env.get_calls == 1 && env.remove_calls == 0 && env.mark_calls == 1);
        assert(res.handle == -1);
        assert(recs[0].references == 0xffffffffu);
    }
}

// 20. worker-resource-state-update (source-1712, VA 0x59EFD0 + VA 0x5C1060)
void test_update_worker_resource_states() {
    struct ItemBehavior {
        std::int32_t query_ret = 0;
        std::int32_t poll_ret = 0;
        std::int32_t result_ret = 0;
        int query_calls = 0;
        int poll_calls = 0;
        int result_calls = 0;
        AsyncWorkerResourceList* list_to_grow = nullptr;
        AsyncWorkerResource* extra_item = nullptr;
    };

    auto query_fn = [](AsyncResourceInterface*, void* ud) -> std::int32_t {
        auto* b = static_cast<ItemBehavior*>(ud);
        ++b->query_calls;
        return b->query_ret;
    };
    auto poll_fn = [](AsyncResourceInterface*, std::int32_t arg, void* ud) -> std::int32_t {
        assert(arg == 0);
        auto* b = static_cast<ItemBehavior*>(ud);
        ++b->poll_calls;
        if (b->list_to_grow && b->extra_item) {
            *b->list_to_grow->end++ = b->extra_item;
            b->extra_item = nullptr;
        }
        return b->poll_ret;
    };
    auto result_fn = [](AsyncResourceInterface*, void* ud) -> std::int32_t {
        auto* b = static_cast<ItemBehavior*>(ud);
        ++b->result_calls;
        return b->result_ret;
    };

    const AsyncResourceInterfaceVtable vtbl{query_fn, poll_fn, result_fn};

    struct HooksEnv {
        std::vector<std::string> log;
    } henv{};

    auto begin_cb = [](AsyncWorkerResource* r, void* ud) {
        // Must still be state 1 during begin_transfer; caller sets state = 2 afterward!
        assert(r->state == 1);
        static_cast<HooksEnv*>(ud)->log.push_back("begin_transfer");
    };
    auto cont_cb = [](AsyncWorkerResource* r, void* ud) {
        assert(r->state == 2);
        r->state = 42; // Helper owns state transition.
        static_cast<HooksEnv*>(ud)->log.push_back("continue_transfer");
    };

    // Empty list does nothing.
    {
        AsyncWorkerResource* arr[1]{};
        AsyncWorkerResourceList empty{kWorkerResourceListVtable, arr, arr, arr + 1};
        update_worker_resource_states(
            empty, WorkerResourceStateUpdateHooks{begin_cb, cont_cb, &henv});
        assert(henv.log.empty());
    }

    // Exercise all transitions + dynamic growth during iteration.
    AsyncWorkerResource items[7]{};
    ItemBehavior beh[7]{};
    for (std::size_t i = 0; i < 7u; ++i) {
        items[i].interface.vtable = &vtbl;
        items[i].interface.user_data = &beh[i];
        items[i].result_source = 0x100u + static_cast<std::uint32_t>(i);
    }

    // 0: state 1, query 1 -> stays state 1, untouched
    items[0].state = 1;
    beh[0].query_ret = 1;
    // 1: state 1, query 3 -> begin_transfer, then state = 2
    items[1].state = 1;
    beh[1].query_ret = 3;
    // 2: state 1, query 0 (other) -> result_code (-7) + commit_result -> state 0
    items[2].state = 1;
    beh[2].query_ret = 0;
    beh[2].result_ret = -7;
    // 3: state 2, poll 2 -> result_code (123) + commit_result -> state 0; also appends item[6]!
    items[3].state = 2;
    beh[3].poll_ret = 2;
    beh[3].result_ret = 123;
    // 4: state 2, poll 1 -> continue_transfer (sets state = 42)
    items[4].state = 2;
    beh[4].poll_ret = 1;
    // 5: state 99 -> ignored
    items[5].state = 99;
    // 6: dynamically appended during item[3] poll; state 2, poll 9 -> unchanged
    items[6].state = 2;
    beh[6].poll_ret = 9;

    AsyncWorkerResource* ptrs[8] = {
        &items[0], &items[1], &items[2], &items[3], &items[4], &items[5], nullptr, nullptr};
    AsyncWorkerResourceList list{kWorkerResourceListVtable, ptrs, ptrs + 6, ptrs + 8};
    beh[3].list_to_grow = &list;
    beh[3].extra_item = &items[6];

    update_worker_resource_states(list, WorkerResourceStateUpdateHooks{begin_cb, cont_cb, &henv});

    assert(list.end == ptrs + 7);
    assert(items[0].state == 1 && items[0].completed == 0u && beh[0].query_calls == 1);
    assert(items[1].state == 2 && items[1].completed == 0u && beh[1].query_calls == 1);
    assert(items[2].state == 0 && items[2].completed == 1u && items[2].result == -7 &&
           items[2].saved_result == 0x102u);
    assert(items[3].state == 0 && items[3].completed == 1u && items[3].result == 123 &&
           items[3].saved_result == 0x103u);
    assert(items[4].state == 42 && items[4].completed == 0u);
    assert(items[5].state == 99 && beh[5].query_calls == 0 && beh[5].poll_calls == 0);
    assert(items[6].state == 2 && beh[6].poll_calls == 1 && items[6].completed == 0u);
    assert(henv.log.size() == 2u);
    assert(henv.log[0] == "begin_transfer");
    assert(henv.log[1] == "continue_transfer");
}

std::uint32_t float_bits(float v) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// 19. worker-view-construct (source-2205, VA 0x454790)
void test_construct_worker_view() {
    struct Env {
        std::vector<std::string> log;
        std::int32_t display_return = 0;
        float sin_return = 0.5f;
        float cos_return = 0.8660254f;
    };

    auto sin_cb = [](float angle, void* ud) -> float {
        auto* env = static_cast<Env*>(ud);
        assert(float_bits(angle) == 0x3f060a92u);
        env->log.push_back("sin");
        return env->sin_return;
    };
    auto cos_cb = [](float angle, void* ud) -> float {
        auto* env = static_cast<Env*>(ud);
        assert(float_bits(angle) == 0x3f060a92u);
        env->log.push_back("cos");
        return env->cos_return;
    };
    auto disp_cb = [](std::int32_t arg, void* ud) -> std::int32_t {
        auto* env = static_cast<Env*>(ud);
        assert(arg == 0);
        env->log.push_back("display");
        return env->display_return;
    };

    // Case A: initialize_virtual_base = 1, 16:9 widescreen (display_query returns 0).
    {
        WorkerView view{};
        view.aspect = -1.0f;
        view.near_value = -2.0f;
        view.far_value = -3.0f;
        for (std::size_t i = 0; i < 12u; ++i) {
            view.unknown_10_3c[i] = 0xa5a5a5a5u;
        }
        view.untouched_40 = 0x13579bdfu;
        for (std::size_t m = 0; m < 3u; ++m) {
            for (std::size_t i = 0; i < 12u; ++i) {
                view.transforms[m].values[i] = 99.0f;
            }
        }
        view.parameter_d4 = -4.0f;
        view.sine_d8 = -5.0f;
        view.cosine_dc = -6.0f;
        view.parameter_e0 = -7.0f;
        view.parameter_e4 = -8.0f;
        view.scale_e8 = -9.0f;
        view.flag_ec = 0xffu;
        view.untouched_ed_ef[0] = 0x11u;
        view.untouched_ed_ef[1] = 0x22u;
        view.untouched_ed_ef[2] = 0x33u;
        view.scale_f0 = -10.0f;
        view.virtual_vtable = 0x55555555u;
        view.virtual_count = 0x66666666u;

        Env env{};
        env.display_return = 0;
        WorkerView* ret = construct_worker_view(
            view, 1, WorkerViewConstructHooks{sin_cb, cos_cb, disp_cb, &env});
        assert(ret == &view);
        assert(view.vbtable != nullptr);
        assert(view.virtual_vtable == kWorkerViewVirtualVtable);
        assert(view.virtual_count == 0u);
        assert(float_bits(view.near_value) == 0x3dcccccdU);
        assert(float_bits(view.far_value) == 0x44480000U);
        assert(float_bits(view.parameter_d4) == 0x42700000U);
        assert(float_bits(view.parameter_e0) == 0x42700000U);
        assert(float_bits(view.parameter_e4) == 0x42700000U);
        assert(float_bits(view.scale_e8) == 0x3f800000U);
        assert(float_bits(view.scale_f0) == 0x3f800000U);
        assert(view.flag_ec == 0u);
        assert(view.untouched_40 == 0x13579bdfu);
        assert(view.untouched_ed_ef[0] == 0x11u && view.untouched_ed_ef[1] == 0x22u &&
               view.untouched_ed_ef[2] == 0x33u);
        for (std::size_t i = 0; i < 12u; ++i) {
            assert(view.unknown_10_3c[i] == 0u);
        }
        for (std::size_t m = 0; m < 3u; ++m) {
            for (std::size_t i = 0; i < 12u; ++i) {
                const float expected = (i == 0u || i == 4u || i == 8u) ? 1.0f : 0.0f;
                assert(view.transforms[m].values[i] == expected);
            }
        }
        assert(view.sine_d8 == 0.5f);
        assert(view.cosine_dc == 0.8660254f);
        assert(float_bits(view.aspect) == 0x3fe38e39u); // 16:9
        assert(env.log.size() == 3u && env.log[0] == "sin" && env.log[1] == "cos" &&
               env.log[2] == "display");
    }

    // Case B: initialize_virtual_base = 0 with custom vbtable displacement + 4:3 (negative return).
    {
        WorkerView view{};
        const std::ptrdiff_t custom_vb[2] = {
            0,
            static_cast<std::ptrdiff_t>(offsetof(WorkerView, untouched_40)),
        };
        view.vbtable = custom_vb;
        view.untouched_40 = 0xdeadbeefu;
        view.virtual_vtable = 0x77777777u;
        view.virtual_count = 42u;

        Env env{};
        env.display_return = -1;
        construct_worker_view(
            view, 0, WorkerViewConstructHooks{sin_cb, cos_cb, disp_cb, &env});
        assert(view.vbtable == custom_vb);
        assert(view.untouched_40 == kWorkerViewVirtualVtable);
        assert(view.virtual_vtable == 0x77777777u);
        assert(view.virtual_count == 42u);
        assert(float_bits(view.aspect) == 0x3faaaaabu); // 4:3
    }

    // Case C: default hooks fallback to std::sin/std::cos and 16:9.
    {
        WorkerView view{};
        construct_worker_view(view, 1);
        assert(std::fabs(view.sine_d8 - std::sin(kWorkerViewHalfFovAngle)) < 1e-6f);
        assert(std::fabs(view.cosine_dc - std::cos(kWorkerViewHalfFovAngle)) < 1e-6f);
        assert(float_bits(view.aspect) == 0x3fe38e39u);
    }
}

// 20. worker-view-release (source-2216, VA 0x421E00)
void test_release_worker_view() {
    struct Env {
        WorkerViewBinding* view = nullptr;
        std::vector<std::pair<WorkerVb0Object*, WorkerVb0Object*>> removed;
        std::vector<WorkerReleaseOwner*> released;
        WorkerVb0Object* observed_resource_on_release = nullptr;
        bool clear_resource_on_slot = false;
    };

    auto remove_cb = [](WorkerVb0Object* res, WorkerVb0Object* slot, void* ud) {
        auto* env = static_cast<Env*>(ud);
        env->removed.push_back({res, slot});
        if (env->clear_resource_on_slot) {
            env->view->resource = nullptr;
        }
    };
    auto release_cb = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* env = static_cast<Env*>(ud);
        assert(flags == 1);
        assert(owner->references == 0u);
        // Resource must still be live when release callback executes.
        env->observed_resource_on_release = env->view->resource;
        env->released.push_back(owner);
    };

    // Case A: null resource does nothing.
    {
        Vb0Pair s0{};
        s0.init(1u);
        WorkerViewBinding view{};
        view.unknown[0] = 0x11223344u;
        view.resource = nullptr;
        view.slots[0] = &s0.obj;
        Env env{&view, {}, {}, nullptr, false};
        release_worker_view(view, WorkerViewReleaseHooks{remove_cb, {release_cb, &env}, &env});
        assert(env.removed.empty());
        assert(env.released.empty());
        assert(view.slots[0] == &s0.obj);
        assert(view.unknown[0] == 0x11223344u);
    }

    // Case B: sparse slots detached in order, final release observes live resource, then clears it.
    {
        Vb0Pair res{}, s0{}, s2{}, s3{};
        res.init(1u);
        s0.init(5u);
        s2.init(6u);
        s3.init(7u);

        WorkerViewBinding view{};
        view.unknown[4] = 0xabcdef01u;
        view.resource = &res.obj;
        view.slots[0] = &s0.obj;
        view.slots[1] = nullptr;
        view.slots[2] = &s2.obj;
        view.slots[3] = &s3.obj;

        Env env{&view, {}, {}, nullptr, false};
        release_worker_view(view, WorkerViewReleaseHooks{remove_cb, {release_cb, &env}, &env});
        assert(env.removed.size() == 3u);
        assert(env.removed[0].first == &res.obj && env.removed[0].second == &s0.obj);
        assert(env.removed[1].first == &res.obj && env.removed[1].second == &s2.obj);
        assert(env.removed[2].first == &res.obj && env.removed[2].second == &s3.obj);
        assert(env.released.size() == 1u && env.released[0] == &res.owner);
        assert(env.observed_resource_on_release == &res.obj);
        assert(view.resource == nullptr);
        assert(view.slots[0] == &s0.obj && view.slots[2] == &s2.obj && view.slots[3] == &s3.obj);
        assert(view.unknown[4] == 0xabcdef01u);
    }

    // Case C: remove_slot clears view.resource -> post-loop reload skips release.
    {
        Vb0Pair res{}, s0{}, s1{};
        res.init(1u);
        s0.init(1u);
        s1.init(1u);
        WorkerViewBinding view{};
        view.resource = &res.obj;
        view.slots[0] = &s0.obj;
        view.slots[1] = &s1.obj;
        Env env{&view, {}, {}, nullptr, true};
        release_worker_view(view, WorkerViewReleaseHooks{remove_cb, {release_cb, &env}, &env});
        assert(env.removed.size() == 2u);
        assert(env.removed[0].first == &res.obj);
        assert(env.removed[1].first == nullptr); // Reloaded after first callback cleared it.
        assert(env.released.empty());
        assert(res.owner.references == 1u);
    }

    // Case D: zero refcount wraps to 0xffffffff without releasing, clears resource.
    {
        Vb0Pair res{};
        res.init(0u);
        WorkerViewBinding view{};
        view.resource = &res.obj;
        Env env{&view, {}, {}, nullptr, false};
        release_worker_view(view, WorkerViewReleaseHooks{remove_cb, {release_cb, &env}, &env});
        assert(res.owner.references == 0xffffffffu);
        assert(env.released.empty());
        assert(view.resource == nullptr);
    }
}

// 21 & 22. worker-ref-pointer-range-copy (source-1509) and
//          worker-view-pointer-range-destroy (source-1525)
void test_copy_and_destroy_worker_view_pointer_range() {
    Vb0Pair a{}, b{}, c{};
    a.init(1u);
    b.init(0xffffffffu); // Wraps to 0 on copy!
    c.init(0u);          // Wraps to 0xffffffff on destroy!

    WorkerVb0Object* src[5] = {&a.obj, nullptr, &b.obj, &a.obj, &c.obj};
    WorkerVb0Object* dst[5]{};

    // Empty range returns output unchanged.
    assert(copy_worker_view_pointer_range(src, src, dst) == dst);

    // Null-output single-element address advancement without dereference/increment.
    WorkerVb0Object** null_adv = copy_worker_view_pointer_range(src, src + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_adv) == sizeof(WorkerVb0Object*));
    assert(a.owner.references == 1u);

    // Full copy retains non-null entries with 32-bit wraparound.
    WorkerVb0Object** out_end = copy_worker_view_pointer_range(src, src + 5, dst);
    assert(out_end == dst + 5);
    for (std::size_t i = 0; i < 5u; ++i) {
        assert(dst[i] == src[i]);
    }
    assert(a.owner.references == 3u);
    assert(b.owner.references == 0u);
    assert(c.owner.references == 1u);

    // Destroy range decrements non-null entries and calls release(owner, 1) on zero.
    std::vector<WorkerReleaseOwner*> released;
    auto on_release = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        assert(flags == 1);
        assert(owner->references == 0u);
        static_cast<std::vector<WorkerReleaseOwner*>*>(ud)->push_back(owner);
    };
    b.owner.references = 1u;
    c.owner.references = 0u; // Will wrap to 0xffffffff (no release).
    a.owner.references = 2u; // Two entries in dst -> hits 0 on second!
    destroy_worker_view_pointer_range(dst, dst + 5, WorkerReleaseHooks{on_release, &released});
    assert(a.owner.references == 0u);
    assert(b.owner.references == 0u);
    assert(c.owner.references == 0xffffffffu);
    assert(released.size() == 2u);
    assert(released[0] == &b.owner);
    assert(released[1] == &a.owner);
    // Pointer slots themselves are preserved.
    for (std::size_t i = 0; i < 5u; ++i) {
        assert(dst[i] == src[i]);
    }
}

// 23 & 24. worker-view-pointer-vector-reallocate (source-1981) and
//          worker-reference-vector-storage-release (source-2223)
void test_worker_view_pointer_vector_reallocate_and_release() {
    struct AllocEnv {
        WorkerViewPointerVector* vec = nullptr;
        bool fail_alloc = false;
        int bad_alloc_calls = 0;
        std::vector<std::size_t> alloc_sizes;
        std::vector<void*> dealloc_ptrs;
        std::vector<WorkerReleaseOwner*> released;
        WorkerReleaseOwner* decrement_in_alloc = nullptr;
        WorkerVb0Object** mutate_begin_on_release = nullptr;
        bool set_begin_null_on_release = false;
        bool mutate_fields_in_dealloc = false;
    };

    auto alloc_cb = [](std::size_t bytes, void* ud) -> void* {
        auto* env = static_cast<AllocEnv*>(ud);
        env->alloc_sizes.push_back(bytes);
        if (env->decrement_in_alloc != nullptr) {
            --env->decrement_in_alloc->references;
        }
        if (env->fail_alloc) {
            return nullptr;
        }
        return std::malloc(bytes);
    };
    auto dealloc_cb = [](void* ptr, void* ud) {
        auto* env = static_cast<AllocEnv*>(ud);
        env->dealloc_ptrs.push_back(ptr);
        if (env->mutate_fields_in_dealloc && env->vec != nullptr) {
            env->vec->begin = reinterpret_cast<WorkerVb0Object**>(0x100u);
            env->vec->end = reinterpret_cast<WorkerVb0Object**>(0x200u);
            env->vec->capacity_end = reinterpret_cast<WorkerVb0Object**>(0x300u);
        }
        std::free(ptr);
    };
    auto bad_alloc_cb = [](void* ud) { ++static_cast<AllocEnv*>(ud)->bad_alloc_calls; };
    auto release_cb = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* env = static_cast<AllocEnv*>(ud);
        assert(flags == 1);
        env->released.push_back(owner);
        if (env->set_begin_null_on_release && env->vec != nullptr) {
            env->vec->begin = nullptr;
        } else if (env->mutate_begin_on_release != nullptr && env->vec != nullptr) {
            env->vec->begin = env->mutate_begin_on_release;
        }
    };

    // Case A: capacity overflow and allocation failure invoke on_bad_alloc without mutating vector.
    {
        WorkerViewPointerVector vec{};
        AllocEnv env{};
        env.vec = &vec;
        WorkerViewVectorHooks hooks{alloc_cb, dealloc_cb, bad_alloc_cb, {release_cb, &env}, &env};

        assert(!reallocate_worker_view_pointer_vector(vec, kWorkerViewVectorMaxCapacity + 1u, hooks));
        assert(env.bad_alloc_calls == 1);
        assert(env.alloc_sizes.empty());
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

        env.fail_alloc = true;
        assert(!reallocate_worker_view_pointer_vector(vec, 4u, hooks));
        assert(env.bad_alloc_calls == 2);
        assert(env.alloc_sizes.size() == 1u &&
               env.alloc_sizes[0] == 4u * sizeof(WorkerVb0Object*));
        assert(vec.begin == nullptr);
    }

    // Case B: grow, populate, reallocate with alloc-side refcount drop triggering destroy, shrink to 0.
    {
        Vb0Pair a{}, b{};
        a.init(1u);
        b.init(2u);

        WorkerViewPointerVector vec{};
        AllocEnv env{};
        env.vec = &vec;
        WorkerViewVectorHooks hooks{alloc_cb, dealloc_cb, bad_alloc_cb, {release_cb, &env}, &env};

        assert(reallocate_worker_view_pointer_vector(vec, 3u, hooks));
        assert(vec.begin != nullptr && vec.end == vec.begin && vec.capacity_end == vec.begin + 3);
        vec.begin[0] = &a.obj;
        vec.begin[1] = nullptr;
        vec.begin[2] = &b.obj;
        vec.end = vec.begin + 3;

        // During next reallocate, alloc_cb drops a's refcount by 1 (1 -> 0 -> copy +1 -> destroy -1 => 0!).
        WorkerVb0Object** old_buf = vec.begin;
        env.decrement_in_alloc = &a.owner;
        assert(reallocate_worker_view_pointer_vector(vec, 6u, hooks));
        env.decrement_in_alloc = nullptr;
        assert(vec.begin != old_buf);
        assert(vec.end == vec.begin + 3);
        assert(vec.capacity_end == vec.begin + 6);
        assert(vec.begin[0] == &a.obj && vec.begin[1] == nullptr && vec.begin[2] == &b.obj);
        assert(a.owner.references == 0u);
        assert(b.owner.references == 2u);
        assert(env.released.size() == 1u && env.released[0] == &a.owner);
        assert(env.dealloc_ptrs.size() == 1u && env.dealloc_ptrs[0] == old_buf);

        // Shrink empty vector to capacity 0.
        a.owner.references = 1u;
        vec.end = vec.begin;
        WorkerVb0Object** buf2 = vec.begin;
        assert(reallocate_worker_view_pointer_vector(vec, 0u, hooks));
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
        assert(env.dealloc_ptrs.size() == 2u && env.dealloc_ptrs[1] == buf2);
    }

    // Case C: release_worker_view_pointer_vector_storage edge cases (source-2223).
    {
        // Null begin leaves end/capacity_end untouched and never calls deallocate.
        WorkerViewPointerVector vec{};
        vec.begin = nullptr;
        vec.end = reinterpret_cast<WorkerVb0Object**>(0x1230u);
        vec.capacity_end = reinterpret_cast<WorkerVb0Object**>(0x4560u);
        AllocEnv env{};
        env.vec = &vec;
        WorkerViewVectorHooks hooks{alloc_cb, dealloc_cb, bad_alloc_cb, {release_cb, &env}, &env};
        release_worker_view_pointer_vector_storage(vec, hooks);
        assert(env.dealloc_ptrs.empty());
        assert(vec.end == reinterpret_cast<WorkerVb0Object**>(0x1230u));
        assert(vec.capacity_end == reinterpret_cast<WorkerVb0Object**>(0x4560u));

        // Destroy callback mutates vec.begin to nullptr; deallocate receives nullptr;
        // deallocate mutates vec fields; release clears all 3 to nullptr afterwards.
        Vb0Pair x{};
        x.init(1u);
        WorkerVb0Object* backing[2] = {&x.obj, nullptr};
        vec.begin = backing;
        vec.end = backing + 2;
        vec.capacity_end = backing + 1; // Intentionally before end; capacity is ignored!
        env.set_begin_null_on_release = true;
        env.mutate_fields_in_dealloc = true;
        release_worker_view_pointer_vector_storage(vec, hooks);
        assert(env.released.size() == 1u && env.released[0] == &x.owner);
        assert(env.dealloc_ptrs.size() == 1u && env.dealloc_ptrs[0] == nullptr);
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    }

    // Case D: default hooks (::operator new / ::operator delete) end-to-end.
    {
        Vb0Pair v{};
        v.init(1u);
        WorkerViewPointerVector vec{};
        assert(reallocate_worker_view_pointer_vector(vec, 2u));
        vec.begin[0] = &v.obj;
        vec.end = vec.begin + 1;
        assert(reallocate_worker_view_pointer_vector(vec, 4u));
        assert(vec.end - vec.begin == 1 && vec.capacity_end - vec.begin == 4);
        assert(v.owner.references == 1u);
        release_worker_view_pointer_vector_storage(vec);
        assert(v.owner.references == 0u);
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    }
}

// 25. worker-view-pivot-order (source-1553, VA 0x42C5C0)
void test_worker_view_pivot_order() {
    constexpr std::int32_t kMin = std::numeric_limits<std::int32_t>::min();
    constexpr std::int32_t kMax = std::numeric_limits<std::int32_t>::max();

    // Span == 40 (41 elements): only first, middle, last are ordered.
    {
        std::vector<WorkerViewSortItem> items(41u);
        std::vector<WorkerViewSortItem*> ptrs(41u);
        for (std::size_t i = 0; i < 41u; ++i) {
            items[i].opaque[0] = static_cast<std::uint8_t>(i);
            items[i].priority = static_cast<std::int32_t>(100 - i);
            ptrs[i] = &items[i];
        }
        items[0].priority = kMax;
        items[20].priority = 0;
        items[40].priority = kMin;

        worker_view_pivot_order(ptrs.data(), ptrs.data() + 20, ptrs.data() + 40);
        assert(ptrs[0]->priority == kMin);
        assert(ptrs[20]->priority == 0);
        assert(ptrs[40]->priority == kMax);
        // Non-sampled index 5 must remain untouched at span == 40.
        assert(ptrs[5] == &items[5] && items[5].opaque[0] == 5u);
    }

    // Span == 41 (42 elements): Tukey's ninther with step = (41 + 1) / 8 = 5.
    {
        std::vector<WorkerViewSortItem> items(42u);
        std::vector<WorkerViewSortItem*> ptrs(42u);
        for (std::size_t i = 0; i < 42u; ++i) {
            items[i].opaque[0x187] = static_cast<std::uint8_t>(i ^ 0x5au);
            items[i].priority = static_cast<std::int32_t>(42 - i);
            ptrs[i] = &items[i];
        }
        worker_view_pivot_order(ptrs.data(), ptrs.data() + 21, ptrs.data() + 41);
        // After ninther: each triple is sorted and (first+5, mid, last-5) are sorted.
        assert(ptrs[0]->priority <= ptrs[10]->priority);
        assert(ptrs[5]->priority <= ptrs[21]->priority);
        assert(ptrs[21]->priority <= ptrs[36]->priority);
        // Unsampled index 1 remains untouched.
        assert(ptrs[1] == &items[1] && items[1].opaque[0x187] == (1u ^ 0x5au));
    }
}

// 26..30. worker-view-heap-push (source-1542), worker-view-heap-sift (source-1547),
//         worker-view-heap-prepare (source-1549), worker-view-heap-finish (source-1546),
//         and worker-view-pointer-small-sort (source-1535)
void test_worker_view_heap_and_small_sort() {
    constexpr std::int32_t kMin = std::numeric_limits<std::int32_t>::min();
    constexpr std::int32_t kMax = std::numeric_limits<std::int32_t>::max();

    // A. worker_view_heap_push with separate value slot and heap-aliased value slot.
    {
        WorkerViewSortItem items[5]{};
        items[0].priority = 50;
        items[1].priority = 30;
        items[2].priority = 40;
        items[3].priority = 10;
        items[4].priority = 45;

        WorkerViewSortItem* heap[4] = {&items[0], &items[1], &items[2], &items[3]};
        WorkerViewSortItem* val = &items[4];
        worker_view_heap_push(heap, 3, 0, &val);
        // 45 rises past parent 30 (idx 1), stops below 50 (idx 0).
        assert(heap[0] == &items[0] && heap[1] == &items[4] && heap[3] == &items[1]);

        // Equal priority stops without moving parent.
        WorkerViewSortItem eq{};
        eq.priority = 50;
        WorkerViewSortItem* eq_ptr = &eq;
        worker_view_heap_push(heap, 1, 0, &eq_ptr);
        assert(heap[0] == &items[0] && heap[1] == &eq);

        // Aliased value slot: value points to heap[3], which gets overwritten on first move!
        items[0].priority = 10;
        items[1].priority = 20;
        items[2].priority = 5;
        items[3].priority = 30;
        WorkerViewSortItem* aliased[4] = {&items[0], &items[1], &items[2], &items[3]};
        // First step: parent=1 (20 < 30), writes aliased[3]=items[1](20), hole=1.
        // Second step reloads *value == aliased[3] == items[1](20): parent=0 (10 < 20),
        // writes aliased[1]=items[0](10), hole=0, then writes aliased[0]=*value (items[1]).
        worker_view_heap_push(aliased, 3, 0, &aliased[3]);
        assert(aliased[0] == &items[1]);
        assert(aliased[1] == &items[0]);
        assert(aliased[3] == &items[1]);
    }

    // B. worker_view_heap_sift chooses right child on equal priorities and handles child == length.
    {
        WorkerViewSortItem root{}, left{}, right{}, val_item{};
        root.priority = 100;
        left.priority = 50;
        right.priority = 50;
        val_item.priority = 10;

        WorkerViewSortItem* heap[3] = {&root, &left, &right};
        WorkerViewSortItem* val = &val_item;
        worker_view_heap_sift(heap, 0, 3, &val);
        // Equal children -> right child (idx 2) moves to root, val_item lands at idx 2.
        assert(heap[0] == &right && heap[1] == &left && heap[2] == &val_item);

        // Even length (2): child == length -> single left child moves up.
        WorkerViewSortItem* heap2[2] = {&root, &left};
        worker_view_heap_sift(heap2, 0, 2, &val);
        assert(heap2[0] == &left && heap2[1] == &val_item);
    }

    // C. worker_view_heap_prepare + worker_view_heap_finish across sizes 0..37 with extremes/dups.
    {
        std::uint32_t rng = 0x12345678u;
        auto next_key = [&rng]() -> std::int32_t {
            rng = rng * 1664525u + 1013904223u;
            switch (rng & 7u) {
            case 0u:
                return kMin;
            case 1u:
                return kMax;
            case 2u:
                return 0;
            case 3u:
                return -1;
            default:
                return static_cast<std::int32_t>(rng) >> 24;
            }
        };

        for (std::size_t n = 0; n <= 37u; ++n) {
            std::vector<WorkerViewSortItem> items(n);
            std::vector<WorkerViewSortItem*> ptrs(n);
            for (std::size_t i = 0; i < n; ++i) {
                items[i].opaque[0] = static_cast<std::uint8_t>(i);
                items[i].priority = next_key();
                ptrs[i] = &items[i];
            }
            worker_view_heap_prepare(ptrs.data(), ptrs.data() + n);
            for (std::size_t i = 1; i < n; ++i) {
                assert(ptrs[(i - 1u) / 2u]->priority >= ptrs[i]->priority);
            }
            worker_view_heap_finish(ptrs.data(), ptrs.data() + n, 0xdeadbeefu);
            for (std::size_t i = 1; i < n; ++i) {
                assert(ptrs[i - 1u]->priority <= ptrs[i]->priority);
            }
            for (std::size_t i = 0; i < n; ++i) {
                assert(items[i].opaque[0] == static_cast<std::uint8_t>(i));
            }
        }
    }

    // D. worker_view_pointer_small_sort: empty, prepend-below-first, stability, signed extremes.
    {
        worker_view_pointer_small_sort(nullptr, nullptr);

        WorkerViewSortItem items[8]{};
        const std::int32_t keys[8] = {5, 1, 5, kMin, 0, 1, kMax, -1};
        WorkerViewSortItem* ptrs[8]{};
        for (std::size_t i = 0; i < 8u; ++i) {
            items[i].opaque[0] = static_cast<std::uint8_t>(i);
            items[i].priority = keys[i];
            ptrs[i] = &items[i];
        }
        worker_view_pointer_small_sort(ptrs, ptrs + 8);
        // Expected stable order: kMin(3), -1(7), 0(4), 1(1), 1(5), 5(0), 5(2), kMax(6).
        const std::size_t expected_idx[8] = {3u, 7u, 4u, 1u, 5u, 0u, 2u, 6u};
        for (std::size_t i = 0; i < 8u; ++i) {
            assert(ptrs[i] == &items[expected_idx[i]]);
            assert(ptrs[i]->opaque[0] == static_cast<std::uint8_t>(expected_idx[i]));
        }
    }
}

// 25. worker-byte-vector-reallocate, ensure-spare, append
//     (source-1910 VA 0x51A450, source-1216 VA 0x519D50, source-1210 VA 0x5C20E0)
void test_worker_byte_vector_lifecycle() {
    // A. reallocate_worker_byte_vector: call order, zero-byte move, reload end during move, bad alloc.
    {
        struct Env {
            WorkerByteVector* vec = nullptr;
            std::vector<std::string> log;
            std::size_t alloc_bytes = 0u;
            void* freed_ptr = nullptr;
            bool fail_alloc = false;
            bool mutate_end_in_move = false;
        };
        auto alloc_fn = [](std::size_t bytes, void* ud) -> void* {
            auto* env = static_cast<Env*>(ud);
            env->alloc_bytes = bytes;
            env->log.push_back("alloc:" + std::to_string(bytes));
            if (env->fail_alloc) {
                return nullptr;
            }
            return std::malloc(bytes);
        };
        auto free_fn = [](void* ptr, void* ud) {
            auto* env = static_cast<Env*>(ud);
            env->freed_ptr = ptr;
            env->log.push_back("free");
            std::free(ptr);
        };
        auto move_fn = [](void* dst, const void* src, std::size_t bytes, void* ud) -> void* {
            auto* env = static_cast<Env*>(ud);
            env->log.push_back("move:" + std::to_string(bytes));
            if (bytes != 0u) {
                std::memmove(dst, src, bytes);
            }
            if (env->mutate_end_in_move && env->vec != nullptr) {
                env->vec->end = env->vec->begin + 2;
            }
            return dst;
        };
        auto bad_alloc_fn = [](void* ud) {
            static_cast<Env*>(ud)->log.push_back("bad_alloc");
        };

        // Empty null -> 0 capacity still calls move_bytes(0), skips alloc & free.
        WorkerByteVector v{};
        Env env{&v, {}, 0u, nullptr, false, false};
        WorkerByteVectorHooks hooks{alloc_fn, free_fn, move_fn, bad_alloc_fn, nullptr, nullptr, nullptr, &env};
        assert(reallocate_worker_byte_vector(v, 0u, hooks));
        assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);
        assert(env.log.size() == 1u && env.log[0] == "move:0");

        // Allocation failure returns false and leaves vector intact.
        env.log.clear();
        env.fail_alloc = true;
        assert(!reallocate_worker_byte_vector(v, 8u, hooks));
        assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);
        assert(env.log.size() == 2u && env.log[0] == "alloc:8" && env.log[1] == "bad_alloc");

        // Populated reallocation with move callback shrinking end (verifies reload of end).
        env.log.clear();
        env.fail_alloc = false;
        auto* initial = static_cast<std::uint8_t*>(std::malloc(4u));
        initial[0] = 0x11u;
        initial[1] = 0x22u;
        initial[2] = 0x33u;
        initial[3] = 0x44u;
        v.begin = initial;
        v.end = initial + 4;
        v.capacity_end = initial + 4;
        env.mutate_end_in_move = true;
        assert(reallocate_worker_byte_vector(v, 10u, hooks));
        assert(env.freed_ptr == initial);
        assert(v.begin != nullptr && v.begin != initial);
        assert(v.end - v.begin == 2); // Reloaded end after move callback!
        assert(v.capacity_end - v.begin == 10);
        assert(v.begin[0] == 0x11u && v.begin[1] == 0x22u);
        assert(env.log.size() == 3u && env.log[0] == "alloc:10" && env.log[1] == "move:4" &&
               env.log[2] == "free");

        // Reallocate to 0 frees old block and clears pointers.
        env.log.clear();
        env.mutate_end_in_move = false;
        v.end = v.begin;
        assert(reallocate_worker_byte_vector(v, 0u, hooks));
        assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);
        assert(env.log.size() == 2u && env.log[0] == "move:0" && env.log[1] == "free");
    }

    // B. ensure_worker_byte_vector_spare: sufficient spare, 1.5x growth, required > 1.5x,
    //    1.5x overflow clamp, and length error.
    {
        struct Env {
            std::uint32_t last_cap = 0u;
            int realloc_calls = 0;
            std::string error_msg;
        };
        auto realloc_override = [](WorkerByteVector*, std::uint32_t cap, void* ud) {
            auto* env = static_cast<Env*>(ud);
            ++env->realloc_calls;
            env->last_cap = cap;
        };
        auto length_err = [](const char* msg, void* ud) {
            static_cast<Env*>(ud)->error_msg = msg;
        };

        Env env{};
        WorkerByteVectorHooks hooks{};
        hooks.reallocate_override = realloc_override;
        hooks.on_length_error = length_err;
        hooks.user_data = &env;

        // Already sufficient spare -> no reallocation.
        WorkerByteVector v{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0x1004u),
            reinterpret_cast<std::uint8_t*>(0x100au),
        };
        assert(ensure_worker_byte_vector_spare(v, 0u, hooks));
        assert(ensure_worker_byte_vector_spare(v, 6u, hooks));
        assert(env.realloc_calls == 0);

        // 1.5x growth wins over required (cap=10, size=10, count=1 -> grown=15).
        v.end = v.capacity_end;
        assert(ensure_worker_byte_vector_spare(v, 1u, hooks));
        assert(env.realloc_calls == 1 && env.last_cap == 15u);

        // Required wins over 1.5x (cap=10, size=10, count=20 -> required=30).
        assert(ensure_worker_byte_vector_spare(v, 20u, hooks));
        assert(env.realloc_calls == 2 && env.last_cap == 30u);

        // 1.5x overflow clamps grown to 0 -> uses required (cap=0xc0000000, size=0xc0000000, count=5).
        WorkerByteVector huge{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0xc0001000u),
            reinterpret_cast<std::uint8_t*>(0xc0001000u),
        };
        assert(ensure_worker_byte_vector_spare(huge, 5u, hooks));
        assert(env.realloc_calls == 3 && env.last_cap == 0xc0000005u);

        // Length error when 0xffffffff - size < count.
        assert(!ensure_worker_byte_vector_spare(huge, 0x40000000u, hooks));
        assert(env.error_msg == kWorkerVectorTooLongMessage);
        assert(env.realloc_calls == 3);
    }

    // C. append_worker_byte_vector: full integrated chain, internal aliasing across relocation,
    //    and null-destination advancement.
    {
        WorkerByteVector v{};
        const std::uint8_t seed[4] = {0x41u, 0x42u, 0x43u, 0x44u};
        for (std::uint8_t b : seed) {
            assert(append_worker_byte_vector(v, &b));
        }
        assert(v.end - v.begin == 4);
        assert(v.begin[0] == 0x41u && v.begin[1] == 0x42u && v.begin[2] == 0x43u &&
               v.begin[3] == 0x44u);

        // Force exact capacity == size so next append relocates, passing internal pointer &v.begin[2].
        assert(reallocate_worker_byte_vector(v, 4u));
        std::uint8_t* const before_ptr = v.begin;
        assert(v.end == v.capacity_end);
        assert(append_worker_byte_vector(v, v.begin + 2));
        assert(v.begin != before_ptr);
        assert(v.end - v.begin == 5);
        assert(v.begin[4] == 0x43u); // Preserved internal offset across reallocation!

        // Append trailing NUL byte (as at caller 0x5c1de6).
        const std::uint8_t nul = 0u;
        assert(append_worker_byte_vector(v, &nul));
        assert(v.end - v.begin == 6 && v.begin[5] == 0u);

        // Clean up allocated storage.
        v.end = v.begin;
        assert(reallocate_worker_byte_vector(v, 0u));
        assert(v.begin == nullptr);

        // Null destination after no-op ensure_spare_override still advances end to 1 without deref.
        struct NoOpEnv {
            int calls = 0;
            std::uint32_t last_count = 0u;
        } noop{};
        WorkerByteVectorHooks hooks{};
        hooks.ensure_spare_override = [](WorkerByteVector*, std::uint32_t c, void* ud) {
            auto* e = static_cast<NoOpEnv*>(ud);
            ++e->calls;
            e->last_count = c;
        };
        hooks.user_data = &noop;
        WorkerByteVector null_vec{};
        const std::uint8_t x = 0x5au;
        assert(append_worker_byte_vector(null_vec, &x, hooks));
        assert(noop.calls == 1 && noop.last_count == 1u);
        assert(reinterpret_cast<std::uintptr_t>(null_vec.end) == 1u);
    }
}

// 26. worker-empty-string-construct, worker-string-compose, worker-narrow-range-replace
//     (source-1508 VA 0x4571B0, source-1268 VA 0x5C21D0, source-1292 VA 0x5C2140)
void test_worker_narrow_string_helpers() {
    // A. construct_worker_empty_string
    {
        InlineNarrowText text{};
        std::memset(text.buffer, 0xaau, sizeof(text.buffer));
        text.length = 0x12345678u;
        text.capacity = 0xdeadbeefu;

        InlineNarrowText* ret = construct_worker_empty_string(&text);
        assert(ret == &text);
        assert(text.capacity == 15u);
        assert(text.length == 0u);
        assert(text.buffer[0] == 0u);
        for (std::size_t i = 1; i < sizeof(text.buffer); ++i) {
            assert(text.buffer[i] == 0xaau); // Tail bytes untouched.
        }
    }

    // B. compose_worker_string
    {
        struct Env {
            InlineNarrowText* alt_return = nullptr;
            InlineNarrowText* move_ret = nullptr;
            std::vector<std::string> log;
            InlineNarrowText* seen_move_src = nullptr;
        };
        auto append_fn = [](InlineNarrowText* target,
                            const InlineNarrowText* source,
                            std::uint32_t offset,
                            std::uint32_t count,
                            void* ud) -> InlineNarrowText* {
            auto* env = static_cast<Env*>(ud);
            assert(offset == 0u);
            assert(count == 0xffffffffu);
            assert(target != nullptr && source != nullptr);
            env->log.push_back("append");
            return env->alt_return;
        };
        auto move_fn = [](InlineNarrowText* output,
                          InlineNarrowText* source,
                          void* ud) -> InlineNarrowText* {
            auto* env = static_cast<Env*>(ud);
            env->seen_move_src = source;
            env->log.push_back("move");
            assert(output != nullptr);
            return env->move_ret;
        };

        InlineNarrowText output{}, left{}, right{}, alt{}, dummy{};
        Env env{&alt, &dummy, {}, nullptr};
        WorkerStringComposeHooks hooks{append_fn, move_fn, &env};
        InlineNarrowText* ret = compose_worker_string(&output, &left, &right, hooks);
        assert(ret == &output);
        assert(env.log.size() == 2u && env.log[0] == "append" && env.log[1] == "move");
        assert(env.seen_move_src == &alt); // Passes append's return value, not blindly left!
    }

    // C. replace_worker_narrow_range
    {
        struct Env {
            int erase_calls = 0;
            int replace_calls = 0;
            std::uint32_t offset = 0u;
            std::uint32_t count = 0u;
            const char* src = nullptr;
            std::uint32_t src_count = 0u;
        };
        auto erase_fn = [](InlineNarrowText* t, std::uint32_t off, std::uint32_t cnt, void* ud) {
            auto* e = static_cast<Env*>(ud);
            ++e->erase_calls;
            e->offset = off;
            e->count = cnt;
            return t;
        };
        auto replace_fn = [](InlineNarrowText* t,
                             std::uint32_t off,
                             std::uint32_t cnt,
                             const char* src,
                             std::uint32_t src_cnt,
                             void* ud) {
            auto* e = static_cast<Env*>(ud);
            ++e->replace_calls;
            e->offset = off;
            e->count = cnt;
            e->src = src;
            e->src_count = src_cnt;
            return t;
        };

        // Inline storage (capacity < 16): erase and replace.
        InlineNarrowText inline_text{};
        std::memcpy(inline_text.buffer, "abcdefgh", 9u);
        inline_text.length = 8u;
        inline_text.capacity = 15u;
        const char* const ibase = reinterpret_cast<const char*>(inline_text.buffer);

        Env env{};
        WorkerNarrowRangeReplaceHooks hooks{erase_fn, replace_fn, &env};
        const char src_buf[] = "XYZ";
        assert(replace_worker_narrow_range(inline_text, ibase + 2, ibase + 5, src_buf, src_buf, hooks) ==
               &inline_text);
        assert(env.erase_calls == 1 && env.replace_calls == 0);
        assert(env.offset == 2u && env.count == 3u);

        assert(replace_worker_narrow_range(inline_text, ibase + 1, ibase + 6, src_buf, src_buf + 3, hooks) ==
               &inline_text);
        assert(env.erase_calls == 1 && env.replace_calls == 1);
        assert(env.offset == 1u && env.count == 5u && env.src == src_buf && env.src_count == 3u);

        // Heap storage (capacity >= 16) + null first / null last rules.
        char heap_buf[] = "0123456789abcdef!";
        const char* heap_ptr = heap_buf;
        InlineNarrowText heap_text{};
        std::memcpy(heap_text.buffer, &heap_ptr, sizeof(heap_ptr));
        heap_text.length = 17u;
        heap_text.capacity = 31u;

        assert(replace_worker_narrow_range(heap_text, heap_buf + 4, heap_buf + 10, src_buf, src_buf + 2, hooks) ==
               &heap_text);
        assert(env.replace_calls == 2 && env.offset == 4u && env.count == 6u && env.src_count == 2u);

        // first == nullptr -> offset == 0; last == nullptr -> count == 0.
        assert(replace_worker_narrow_range(heap_text, nullptr, nullptr, src_buf, src_buf, hooks) ==
               &heap_text);
        assert(env.erase_calls == 2 && env.offset == 0u && env.count == 0u);

        // first == nullptr, last != nullptr -> offset == 0, count == (uint32_t)(uintptr_t)last.
        const char* const synthetic_last = reinterpret_cast<const char*>(0x2au);
        assert(replace_worker_narrow_range(heap_text, nullptr, synthetic_last, src_buf, src_buf, hooks) ==
               &heap_text);
        assert(env.erase_calls == 3 && env.offset == 0u && env.count == 0x2au);
    }
}

// 27. worker-record12-destroy-one, worker-record12-range-destroy, worker-record12-reallocate
//     (source-1964 VA 0x41DDE0, source-2020 VA 0x41DB40, source-1984 VA 0x41DA10)
void test_worker_record12_lifecycle() {
    struct PoolEnv {
        WorkerResourceNamePool pool{};
        std::int16_t index_map[8]{};
        WorkerResourceNameRecord records[8]{};
        std::vector<std::int32_t> removed_handles;
        std::vector<WorkerReleaseOwner*> released_owners;
        int get_pool_calls = 0;
        WorkerRecord12* mutate_record = nullptr;
        std::int32_t mutate_handle_to = -1;

        void init() {
            for (int i = 0; i < 8; ++i) {
                index_map[i] = static_cast<std::int16_t>(7 - i);
                records[7 - i].pool_offset = i * 16;
                records[7 - i].references = static_cast<std::uint32_t>(i + 1);
            }
            pool.index_map = index_map;
            pool.records = records;
            removed_handles.clear();
            released_owners.clear();
            get_pool_calls = 0;
            mutate_record = nullptr;
        }
    };

    auto get_pool_fn = [](void* ud) -> WorkerResourceNamePool* {
        auto* e = static_cast<PoolEnv*>(ud);
        ++e->get_pool_calls;
        return &e->pool;
    };
    auto remove_handle_fn = [](WorkerResourceNamePool* p, std::int32_t h, void* ud) {
        auto* e = static_cast<PoolEnv*>(ud);
        assert(p == &e->pool);
        e->removed_handles.push_back(h);
    };
    auto release_owner_fn = [](WorkerReleaseOwner* owner, int flags, void* ud) {
        auto* e = static_cast<PoolEnv*>(ud);
        assert(flags == 1);
        assert(owner->references == 0u);
        e->released_owners.push_back(owner);
        if (e->mutate_record != nullptr) {
            e->mutate_record->handle = e->mutate_handle_to;
        }
    };

    // A. destroy_worker_record12: callback mutating handle, wraparound refcount, opaque/object preserved.
    {
        PoolEnv penv{};
        penv.init();
        Vb4Pair obj_release{}, obj_wrap{};
        obj_release.init(1u);
        obj_wrap.init(0u); // Wraps to 0xffffffffu, must not release.

        WorkerRecord12DestroyHooks dhooks{
            get_pool_fn,
            remove_handle_fn,
            WorkerReleaseHooks{release_owner_fn, &penv},
            &penv,
        };

        // Release callback mutates handle from -5 to 0 (whose refcount is 1 -> removed!).
        WorkerRecord12 rec{0x12345678u, -5, &obj_release.obj};
        penv.mutate_record = &rec;
        penv.mutate_handle_to = 0;
        destroy_worker_record12(rec, dhooks);
        assert(rec.opaque == 0x12345678u);
        assert(rec.object == &obj_release.obj);
        assert(rec.handle == -1);
        assert(penv.released_owners.size() == 1u && penv.released_owners[0] == &obj_release.owner);
        assert(penv.removed_handles.size() == 1u && penv.removed_handles[0] == 0);
        assert(penv.get_pool_calls == 2); // Once for decrement, once reloaded for remove.
        assert(penv.records[penv.index_map[0]].references == 0u);

        // Wrapping refcount + negative handle does not release or touch pool.
        penv.mutate_record = nullptr;
        WorkerRecord12 rec2{0x99u, -2, &obj_wrap.obj};
        destroy_worker_record12(rec2, dhooks);
        assert(obj_wrap.owner.references == 0xffffffffu);
        assert(rec2.handle == -2); // Negative handle stays untouched.
        assert(penv.released_owners.size() == 1u);
        assert(penv.get_pool_calls == 2);
    }

    // B. destroy_worker_record12_range: empty and multi-element range.
    {
        PoolEnv penv{};
        penv.init();
        WorkerRecord12DestroyHooks dhooks{
            get_pool_fn,
            remove_handle_fn,
            WorkerReleaseHooks{release_owner_fn, &penv},
            &penv,
        };

        WorkerRecord12 empty[1]{};
        destroy_worker_record12_range(empty, empty, dhooks);
        assert(penv.get_pool_calls == 0 && penv.released_owners.empty());

        Vb4Pair a{}, b{};
        a.init(1u);
        b.init(2u);
        WorkerRecord12 arr[3]{
            {1u, 0, &a.obj},    // handle 0 has refs=1 -> removed; a releases
            {2u, -3, nullptr},  // untouched
            {3u, 1, &b.obj},    // handle 1 has refs=2 -> becomes 1, not removed; b becomes 1
        };
        destroy_worker_record12_range(arr, arr + 3, dhooks);
        assert(arr[0].handle == -1 && arr[1].handle == -3 && arr[2].handle == -1);
        assert(a.owner.references == 0u && b.owner.references == 1u);
        assert(penv.released_owners.size() == 1u && penv.released_owners[0] == &a.owner);
        assert(penv.removed_handles.size() == 1u && penv.removed_handles[0] == 0);
        assert(penv.records[penv.index_map[1]].references == 1u);
    }

    // C. reallocate_worker_record12_vector: integrated retain/destroy, overflow, bad alloc, exception rollback.
    {
        PoolEnv penv{};
        penv.init();
        Vb4Pair r0{}, r1{};
        r0.init(5u);
        r1.init(7u);

        WorkerRecord12DestroyHooks dhooks{
            get_pool_fn,
            remove_handle_fn,
            WorkerReleaseHooks{release_owner_fn, &penv},
            &penv,
        };

        struct VecEnv {
            int allocs = 0;
            int frees = 0;
            int bad_allocs = 0;
            bool fail_alloc = false;
            bool throw_on_copy = false;
            void* last_freed = nullptr;
        } venv{};

        WorkerRecord12VectorHooks vhooks{};
        vhooks.allocate = [](std::size_t bytes, void* ud) -> void* {
            auto* e = static_cast<VecEnv*>(ud);
            ++e->allocs;
            return e->fail_alloc ? nullptr : std::malloc(bytes);
        };
        vhooks.deallocate = [](void* ptr, void* ud) {
            auto* e = static_cast<VecEnv*>(ud);
            ++e->frees;
            e->last_freed = ptr;
            std::free(ptr);
        };
        vhooks.on_bad_alloc = [](void* ud) { ++static_cast<VecEnv*>(ud)->bad_allocs; };
        vhooks.destroy_hooks = dhooks;
        vhooks.user_data = &venv;

        // Overflow guard (> 0x15555555) and allocation failure.
        WorkerRecord12Vector vec{};
        assert(!reallocate_worker_record12_vector(vec, kWorkerRecord12VectorMaxCapacity + 1u, vhooks));
        assert(venv.bad_allocs == 1 && venv.allocs == 0);
        venv.fail_alloc = true;
        assert(!reallocate_worker_record12_vector(vec, 4u, vhooks));
        assert(venv.bad_allocs == 2 && venv.allocs == 1);
        venv.fail_alloc = false;

        // Populate initial storage and reallocate to larger capacity -> refcounts remain balanced!
        auto* initial = static_cast<WorkerRecord12*>(std::malloc(2u * sizeof(WorkerRecord12)));
        initial[0] = WorkerRecord12{0xaau, 2, &r0.obj};
        initial[1] = WorkerRecord12{0xbbu, -1, &r1.obj};
        vec.begin = initial;
        vec.end = initial + 2;
        vec.capacity_end = initial + 2;

        const std::uint32_t h2_refs_before = penv.records[penv.index_map[2]].references;
        assert(reallocate_worker_record12_vector(vec, 6u, vhooks));
        assert(venv.last_freed == initial && venv.frees == 1);
        assert(vec.begin != nullptr && vec.begin != initial);
        assert(vec.end - vec.begin == 2 && vec.capacity_end - vec.begin == 6);
        assert(vec.begin[0].opaque == 0xaau && vec.begin[0].handle == 2 &&
               vec.begin[0].object == &r0.obj);
        assert(vec.begin[1].opaque == 0xbbu && vec.begin[1].handle == -1 &&
               vec.begin[1].object == &r1.obj);
        assert(r0.owner.references == 5u && r1.owner.references == 7u);
        assert(penv.records[penv.index_map[2]].references == h2_refs_before);

        // Exception during copy_construct frees replacement and preserves vector.
        WorkerRecord12* const saved_begin = vec.begin;
        vhooks.copy_construct = [](WorkerRecord12*, WorkerRecord12*, WorkerRecord12*, std::uint32_t, void*) {
            throw 42;
        };
        bool caught = false;
        try {
            (void)reallocate_worker_record12_vector(vec, 12u, vhooks);
        } catch (int code) {
            caught = (code == 42);
        }
        assert(caught);
        assert(venv.frees == 2); // Replacement was freed on unwind.
        assert(vec.begin == saved_begin);

        // Clean up live vector storage.
        vhooks.copy_construct = nullptr;
        destroy_worker_record12_range(vec.begin, vec.end, dhooks);
        vec.end = vec.begin;
        assert(reallocate_worker_record12_vector(vec, 0u, vhooks));
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
        assert(r0.owner.references == 4u && r1.owner.references == 6u);
        assert(penv.records[penv.index_map[2]].references == h2_refs_before - 1u);
    }
}

// 28. worker-pair-vector-reallocate (source-1982 VA 0x41C5E0)
void test_worker_pair_vector_reallocate() {
    // Build a small pool buffer with 4-byte headers before each C-string at pool_base + offset + 4.
    std::uint8_t pool_buf[128]{};
    std::memcpy(pool_buf + 0 + 4, "alpha", 6u);
    std::memcpy(pool_buf + 32 + 4, "beta", 5u);
    std::memcpy(pool_buf + 64 + 4, "gamma", 6u);

    struct Env {
        std::vector<std::string> events;
        int bad_allocs = 0;
        bool fail_alloc = false;
        int throw_on_construct = -1;
        int construct_count = 0;
        void* last_freed = nullptr;
    };

    auto alloc_fn = [](std::size_t bytes, void* ud) -> void* {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back("alloc:" + std::to_string(bytes));
        return e->fail_alloc ? nullptr : std::malloc(bytes);
    };
    auto free_fn = [](void* ptr, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->last_freed = ptr;
        e->events.push_back("free");
        std::free(ptr);
    };
    auto bad_alloc_fn = [](void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->bad_allocs;
        e->events.push_back("bad_alloc");
    };
    auto construct_name_fn = [](std::uint32_t* slot, const char* text, void* ud) {
        auto* e = static_cast<Env*>(ud);
        if (e->throw_on_construct == e->construct_count) {
            throw 99;
        }
        ++e->construct_count;
        e->events.push_back(std::string("construct:") + text);
        *slot = static_cast<std::uint32_t>(1000u + e->construct_count);
    };
    auto release_name_fn = [](std::uint32_t* slot, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back("release:" + std::to_string(*slot));
        *slot = 0u;
    };

    Env env{};
    WorkerPairVectorHooks hooks{
        pool_buf, alloc_fn, free_fn, bad_alloc_fn, construct_name_fn, release_name_fn, &env};

    // Overflow guard (> 0x1fffffff) and null allocation.
    WorkerPairVector vec{};
    assert(!reallocate_worker_pair_vector(vec, kWorkerPairVectorMaxCapacity + 1u, hooks));
    assert(env.bad_allocs == 1);
    env.fail_alloc = true;
    assert(!reallocate_worker_pair_vector(vec, 3u, hooks));
    assert(env.bad_allocs == 2);
    env.fail_alloc = false;

    // Populated reallocation verifies exact call order: alloc -> constructs -> releases -> free.
    auto* initial = static_cast<WorkerPair*>(std::malloc(3u * sizeof(WorkerPair)));
    initial[0] = WorkerPair{0u, 0x84000000u};
    initial[1] = WorkerPair{32u, 0x84010101u};
    initial[2] = WorkerPair{64u, 0x84020202u};
    vec.begin = initial;
    vec.end = initial + 3;
    vec.capacity_end = initial + 3;

    env.events.clear();
    env.construct_count = 0;
    assert(reallocate_worker_pair_vector(vec, 5u, hooks));
    assert(env.last_freed == initial);
    assert(vec.begin != nullptr && vec.begin != initial);
    assert(vec.end - vec.begin == 3 && vec.capacity_end - vec.begin == 5);
    assert(vec.begin[0].name_offset == 1001u && vec.begin[0].value == 0x84000000u);
    assert(vec.begin[1].name_offset == 1002u && vec.begin[1].value == 0x84010101u);
    assert(vec.begin[2].name_offset == 1003u && vec.begin[2].value == 0x84020202u);
    assert(env.events.size() == 8u);
    assert(env.events[0] == "alloc:40");
    assert(env.events[1] == "construct:alpha");
    assert(env.events[2] == "construct:beta");
    assert(env.events[3] == "construct:gamma");
    assert(env.events[4] == "release:0");
    assert(env.events[5] == "release:32");
    assert(env.events[6] == "release:64");
    assert(env.events[7] == "free");

    // Exception rollback on 3rd element releases the 2 constructed names and frees replacement.
    vec.begin[0].name_offset = 0u;
    vec.begin[1].name_offset = 32u;
    vec.begin[2].name_offset = 64u;
    WorkerPair* const saved_begin = vec.begin;
    env.events.clear();
    env.construct_count = 0;
    env.throw_on_construct = 2;
    bool caught = false;
    try {
        (void)reallocate_worker_pair_vector(vec, 8u, hooks);
    } catch (int code) {
        caught = (code == 99);
    }
    assert(caught);
    assert(vec.begin == saved_begin);
    assert(env.events.size() == 6u);
    assert(env.events[0] == "alloc:64");
    assert(env.events[1] == "construct:alpha");
    assert(env.events[2] == "construct:beta");
    assert(env.events[3] == "release:1001");
    assert(env.events[4] == "release:1002");
    assert(env.events[5] == "free");

    // Clean up storage via 0-capacity reallocate.
    env.throw_on_construct = -1;
    vec.end = vec.begin;
    assert(reallocate_worker_pair_vector(vec, 0u, hooks));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
}

// 29. Fixed-stride opaque worker record range transfer/construction helpers:
//     record32-copy-construct-range   (source-736,  VA 0x520C40)
//     worker-record40-range-transfer  (source-1341, VA 0x520A60)
//     record56-range-transfer         (source-1332, VA 0x520AD0)
//     worker-record64-range-construct (source-1325, VA 0x520B60)
//     worker-record84-move-range      (source-1318, VA 0x520BB0)
void test_worker_opaque_record_ranges() {
    auto fill_pattern = [](std::uint8_t* buf, std::size_t n, std::uint32_t mul, std::uint32_t add) {
        for (std::size_t i = 0u; i < n; ++i) {
            buf[i] = static_cast<std::uint8_t>(i * mul + add);
        }
    };

    // A. copy_worker_record32_range (VA 0x520C40, source-736)
    {
        std::uint8_t buf[512]{};
        std::uint8_t ref[512]{};
        fill_pattern(buf, sizeof(buf), 73u, 19u);
        std::memcpy(ref, buf, sizeof(buf));

        // Empty range and null destination.
        assert(copy_worker_record32_range(buf + 16, buf + 16, buf + 200) == buf + 200);
        assert(std::memcmp(buf, ref, sizeof(buf)) == 0);
        assert(copy_worker_record32_range(nullptr, nullptr, reinterpret_cast<void*>(7u)) ==
               reinterpret_cast<void*>(7u));
        assert(copy_worker_record32_range(buf, buf + 32, nullptr) ==
               reinterpret_cast<void*>(32u));

        // Unaligned disjoint 3 records.
        void* end_ptr = copy_worker_record32_range(buf + 13, buf + 13 + 3u * 32u, buf + 257);
        assert(end_ptr == buf + 257 + 3u * 32u);
        assert(std::memcmp(buf + 257, ref + 13, 3u * 32u) == 0);
        assert(std::memcmp(buf, ref, 257u) == 0);
        assert(std::memcmp(buf + 257 + 3u * 32u, ref + 257 + 3u * 32u,
                           sizeof(buf) - (257u + 3u * 32u)) == 0);

        // Forward overlap by 1 byte checks exact 16-byte then four 4-byte snapshots.
        fill_pattern(buf, sizeof(buf), 37u, 11u);
        std::memcpy(ref, buf, sizeof(buf));
        void* ov = copy_worker_record32_range(buf + 80, buf + 80 + 32u, buf + 81);
        assert(ov == buf + 81 + 32u);
        // [81..96] gets original [80..95] (16-byte snapshot).
        assert(std::memcmp(buf + 81, ref + 80, 16u) == 0);
        // Next 4-byte word reads [96..99]: byte 96 was overwritten by ref[95]!
        assert(buf[97] == ref[95]);
        assert(buf[98] == ref[97] && buf[99] == ref[98] && buf[100] == ref[99]);
        // Subsequent 4-byte word reads [100..103]: byte 100 was just overwritten by ref[99].
        assert(buf[101] == ref[99]);
    }

    // B. transfer_worker_record40_range (VA 0x520A60, source-1341)
    {
        std::uint8_t buf[512]{};
        std::uint8_t ref[512]{};
        fill_pattern(buf, sizeof(buf), 73u, 19u);
        std::memcpy(ref, buf, sizeof(buf));

        assert(transfer_worker_record40_range(buf + 40, buf + 40, buf + 200) == buf + 200);
        assert(transfer_worker_record40_range(nullptr, nullptr, reinterpret_cast<void*>(7u)) ==
               reinterpret_cast<void*>(7u));
        assert(transfer_worker_record40_range(buf, buf + 40, nullptr) ==
               reinterpret_cast<void*>(40u));

        void* end_ptr = transfer_worker_record40_range(buf + 41, buf + 41 + 3u * 40u, buf + 250);
        assert(end_ptr == buf + 250 + 3u * 40u);
        assert(std::memcmp(buf + 250, ref + 41, 3u * 40u) == 0);
        assert(std::memcmp(buf, ref, 250u) == 0);

        // Forward overlap by 16 bytes: bytes [96..111] become original [80..95],
        // so the six trailing 4-byte words read [96..119] observing the updated [96..111].
        fill_pattern(buf, sizeof(buf), 53u, 5u);
        std::memcpy(ref, buf, sizeof(buf));
        void* ov = transfer_worker_record40_range(buf + 80, buf + 120, buf + 96);
        assert(ov == buf + 136);
        assert(std::memcmp(buf + 96, ref + 80, 16u) == 0);
        assert(std::memcmp(buf + 112, ref + 80, 16u) == 0);
        assert(std::memcmp(buf + 128, ref + 80, 8u) == 0);
    }

    // C. transfer_worker_record56_range (VA 0x520AD0, source-1332)
    {
        std::uint8_t src[56u * 3u + 16u]{};
        std::uint8_t dst[56u * 3u + 16u]{};
        std::uint8_t dst_init[56u * 3u + 16u]{};
        fill_pattern(src, sizeof(src), 37u, 9u);
        fill_pattern(dst, sizeof(dst), 19u, 0x63u);
        std::memcpy(dst_init, dst, sizeof(dst));

        assert(transfer_worker_record56_range(src, src, dst) == dst);
        assert(transfer_worker_record56_range(src, src + 56, nullptr) ==
               reinterpret_cast<void*>(56u));

        void* end_ptr = transfer_worker_record56_range(src + 5, src + 5 + 3u * 56u, dst + 7);
        assert(end_ptr == dst + 7 + 3u * 56u);
        for (std::size_t r = 0u; r < 3u; ++r) {
            // Bytes [0..53] copied; trailing padding [54..55] preserved untouched.
            assert(std::memcmp(dst + 7 + r * 56u, src + 5 + r * 56u, 54u) == 0);
            assert(dst[7 + r * 56u + 54u] == dst_init[7 + r * 56u + 54u]);
            assert(dst[7 + r * 56u + 55u] == dst_init[7 + r * 56u + 55u]);
        }
        assert(std::memcmp(dst, dst_init, 7u) == 0);
    }

    // D. construct_worker_record64_range (VA 0x520B60, source-1325)
    {
        std::uint8_t buf[640]{};
        std::uint8_t ref[640]{};
        fill_pattern(buf, sizeof(buf), 37u, 19u);
        std::memcpy(ref, buf, sizeof(buf));

        assert(construct_worker_record64_range(buf, buf, nullptr) == nullptr);
        assert(construct_worker_record64_range(buf, buf + 64, nullptr) ==
               reinterpret_cast<void*>(64u));

        // Disjoint 2 records.
        void* end_ptr = construct_worker_record64_range(buf + 128, buf + 128 + 128u, buf + 300);
        assert(end_ptr == buf + 428);
        assert(std::memcmp(buf + 300, ref + 128, 128u) == 0);

        // Backward overlap (from = buf + 144, to = buf + 128):
        // 1. to[0..15] (buf[128..143]) = old from[0..15] (ref[144..159])
        // 2. to[16..63] (buf[144..191]) zeroed -> zeroes from[0..47] (buf[144..191])!
        // 3. Three 16-byte tail snapshots read from[16..31]=0, from[32..47]=0, from[48..63]=ref[192..207].
        fill_pattern(buf, sizeof(buf), 37u, 19u);
        std::memcpy(ref, buf, sizeof(buf));
        void* ov_back = construct_worker_record64_range(buf + 144, buf + 208, buf + 128);
        assert(ov_back == buf + 192);
        assert(std::memcmp(buf + 128, ref + 144, 16u) == 0);
        for (std::size_t i = 144u; i < 176u; ++i) {
            assert(buf[i] == 0u);
        }
        assert(std::memcmp(buf + 176, ref + 192, 16u) == 0);

        // Forward overlap (from = buf + 128, to = buf + 144):
        // 1. to[0..15] (buf[144..159]) = ref[128..143]
        // 2. to[16..63] (buf[160..207]) zeroed
        // 3. Snapshots cascade ref[128..143] across buf[160..175], [176..191], [192..207]!
        fill_pattern(buf, sizeof(buf), 37u, 19u);
        std::memcpy(ref, buf, sizeof(buf));
        void* ov_fwd = construct_worker_record64_range(buf + 128, buf + 192, buf + 144);
        assert(ov_fwd == buf + 208);
        assert(std::memcmp(buf + 144, ref + 128, 16u) == 0);
        assert(std::memcmp(buf + 160, ref + 128, 16u) == 0);
        assert(std::memcmp(buf + 176, ref + 128, 16u) == 0);
        assert(std::memcmp(buf + 192, ref + 128, 16u) == 0);
    }

    // E. move_worker_record84_range (VA 0x520BB0, source-1318)
    {
        std::uint8_t buf[600]{};
        std::uint8_t ref[600]{};
        fill_pattern(buf, sizeof(buf), 73u, 19u);
        std::memcpy(ref, buf, sizeof(buf));

        assert(move_worker_record84_range(buf, buf, nullptr) == nullptr);
        assert(move_worker_record84_range(buf, buf + 84, nullptr) ==
               reinterpret_cast<void*>(84u));

        void* end_ptr = move_worker_record84_range(buf + 7, buf + 7 + 3u * 84u, buf + 300);
        assert(end_ptr == buf + 300 + 3u * 84u);
        assert(std::memcmp(buf + 300, ref + 7, 3u * 84u) == 0);
        assert(std::memcmp(buf, ref, 300u) == 0);

        // Forward overlap by 16 bytes: three 16-byte chunks propagate ref[20..35] through [36..83],
        // and the nine 4-byte words continue from offset 48 (buf[68..103]).
        fill_pattern(buf, sizeof(buf), 29u, 3u);
        std::memcpy(ref, buf, sizeof(buf));
        void* ov = move_worker_record84_range(buf + 20, buf + 104, buf + 36);
        assert(ov == buf + 120);
        assert(std::memcmp(buf + 36, ref + 20, 16u) == 0);
        assert(std::memcmp(buf + 52, ref + 20, 16u) == 0);
        assert(std::memcmp(buf + 68, ref + 20, 16u) == 0);
        // Word at offset 48 reads buf[68..71] (= ref[20..23]) and writes buf[84..87].
        assert(std::memcmp(buf + 84, ref + 20, 4u) == 0);
    }
}

// 30. Fixed-stride opaque worker record vector reallocations:
//     worker-record32-reallocate (source-1916, VA 0x520080)
//     worker-record40-reallocate (source-1951, VA 0x51FC10)
//     worker-record56-reallocate (source-1969, VA 0x51FD40)
//     worker-record84-reallocate (source-1947, VA 0x51FF50)
void test_worker_opaque_record_reallocations() {
    struct Env {
        std::uint8_t* new_buf = nullptr;
        std::uint8_t* old_buf = nullptr;
        std::uint8_t* const* vec_begin = nullptr;
        std::uint8_t* const* vec_end = nullptr;
        std::uint8_t* const* vec_cap = nullptr;
        std::uint8_t* expected_begin = nullptr;
        std::uint8_t* expected_end = nullptr;
        std::uint8_t* expected_cap = nullptr;
        std::size_t expected_copied_bytes = 0u;
        std::size_t copied_stride = 0u;
        std::size_t copied_active = 0u;
        bool fail_alloc = false;
        std::uint32_t last_alloc_bytes = 0u;
        void* last_freed = nullptr;
        int alloc_calls = 0;
        int free_calls = 0;
        int bad_alloc_calls = 0;
        std::vector<int> events;
    };

    auto alloc_fn = [](std::uint32_t bytes, void* ud) -> void* {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back(1);
        ++e->alloc_calls;
        e->last_alloc_bytes = bytes;
        assert(*e->vec_begin == e->expected_begin);
        assert(*e->vec_end == e->expected_end);
        assert(*e->vec_cap == e->expected_cap);
        return e->fail_alloc ? nullptr : e->new_buf;
    };
    auto free_fn = [](void* ptr, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back(3);
        ++e->free_calls;
        e->last_freed = ptr;
        // Container pointers must still hold the old values during deallocate,
        // and copied bytes must already be visible in the replacement buffer.
        assert(*e->vec_begin == e->expected_begin);
        assert(*e->vec_end == e->expected_end);
        assert(*e->vec_cap == e->expected_cap);
        if (e->alloc_calls > 0 && !e->fail_alloc && e->expected_copied_bytes > 0u) {
            for (std::size_t off = 0u; off < e->expected_copied_bytes; off += e->copied_stride) {
                assert(std::memcmp(e->new_buf + off, e->old_buf + off, e->copied_active) == 0);
            }
        }
    };
    auto bad_alloc_fn = [](void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back(2);
        ++e->bad_alloc_calls;
        assert(*e->vec_begin == e->expected_begin);
        assert(*e->vec_end == e->expected_end);
        assert(*e->vec_cap == e->expected_cap);
    };

    // A. WorkerRecord32Vector (VA 0x520080, source-1916)
    {
        std::uint8_t old_buf[256]{};
        std::uint8_t new_buf[256]{};
        for (std::size_t i = 0u; i < 256u; ++i) {
            old_buf[i] = static_cast<std::uint8_t>(i * 37u + 19u);
            new_buf[i] = static_cast<std::uint8_t>(i * 11u + 0x53u);
        }

        WorkerRecord32Vector vec{old_buf, old_buf + 2u * 32u, old_buf + 5u * 32u};
        Env env{};
        env.new_buf = new_buf;
        env.old_buf = old_buf;
        env.vec_begin = &vec.begin;
        env.vec_end = &vec.end;
        env.vec_cap = &vec.capacity_end;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 2u * 32u;
        env.copied_stride = 32u;
        env.copied_active = 32u;
        WorkerRecordVectorHooks hooks{alloc_fn, free_fn, bad_alloc_fn, &env};

        // Overflow guard (> 0x07ffffff) and max-capacity null allocation.
        assert(!reallocate_worker_record32_vector(vec, kWorkerRecord32VectorMaxCapacity + 1u, hooks));
        assert(env.alloc_calls == 0 && env.bad_alloc_calls == 1 && env.free_calls == 0);
        assert(vec.begin == old_buf);

        env.fail_alloc = true;
        assert(!reallocate_worker_record32_vector(vec, kWorkerRecord32VectorMaxCapacity, hooks));
        assert(env.alloc_calls == 1 && env.last_alloc_bytes == kWorkerRecord32VectorMaxCapacity * 32u);
        assert(env.bad_alloc_calls == 2 && env.free_calls == 0);
        assert(vec.begin == old_buf);

        // Normal growth: 2 records -> capacity 4.
        env.fail_alloc = false;
        env.events.clear();
        assert(reallocate_worker_record32_vector(vec, 4u, hooks));
        assert(env.events.size() == 2u && env.events[0] == 1 && env.events[1] == 3);
        assert(env.last_alloc_bytes == 4u * 32u && env.last_freed == old_buf);
        assert(vec.begin == new_buf && vec.end == new_buf + 2u * 32u &&
               vec.capacity_end == new_buf + 4u * 32u);
        assert(std::memcmp(new_buf, old_buf, 2u * 32u) == 0);
        // Untouched tail in new_buf.
        for (std::size_t i = 2u * 32u; i < 256u; ++i) {
            assert(new_buf[i] == static_cast<std::uint8_t>(i * 11u + 0x53u));
        }

        // Zero capacity on empty vector frees old storage and zeroes pointers.
        vec.end = vec.begin;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 0u;
        env.events.clear();
        assert(reallocate_worker_record32_vector(vec, 0u, hooks));
        assert(env.events.size() == 1u && env.events[0] == 3 && env.last_freed == new_buf);
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

        // Default allocator path (null hooks).
        WorkerRecord32Vector heap_vec{};
        assert(reallocate_worker_record32_vector(heap_vec, 2u));
        assert(heap_vec.begin != nullptr && heap_vec.end == heap_vec.begin &&
               heap_vec.capacity_end == heap_vec.begin + 64u);
        assert(reallocate_worker_record32_vector(heap_vec, 0u));
        assert(heap_vec.begin == nullptr && heap_vec.end == nullptr && heap_vec.capacity_end == nullptr);
    }

    // B. WorkerRecord40Vector (VA 0x51FC10, source-1951)
    {
        std::uint8_t old_buf[256]{};
        std::uint8_t new_buf[320]{};
        for (std::size_t i = 0u; i < 256u; ++i) {
            old_buf[i] = static_cast<std::uint8_t>(i * 37u + 11u);
        }
        for (std::size_t i = 0u; i < 320u; ++i) {
            new_buf[i] = static_cast<std::uint8_t>(i * 19u + 7u);
        }

        WorkerRecord40Vector vec{old_buf + 8, old_buf + 8 + 3u * 40u, old_buf + 8 + 6u * 40u};
        Env env{};
        env.new_buf = new_buf + 8;
        env.old_buf = old_buf + 8;
        env.vec_begin = &vec.begin;
        env.vec_end = &vec.end;
        env.vec_cap = &vec.capacity_end;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 3u * 40u;
        env.copied_stride = 40u;
        env.copied_active = 40u;
        WorkerRecordVectorHooks hooks{alloc_fn, free_fn, bad_alloc_fn, &env};

        assert(!reallocate_worker_record40_vector(vec, kWorkerRecord40VectorMaxCapacity + 1u, hooks));
        assert(env.alloc_calls == 0 && env.bad_alloc_calls == 1);
        env.fail_alloc = true;
        assert(!reallocate_worker_record40_vector(vec, kWorkerRecord40VectorMaxCapacity, hooks));
        assert(env.alloc_calls == 1 && env.last_alloc_bytes == kWorkerRecord40VectorMaxCapacity * 40u);
        assert(env.bad_alloc_calls == 2);

        env.fail_alloc = false;
        env.events.clear();
        assert(reallocate_worker_record40_vector(vec, 5u, hooks));
        assert(env.events.size() == 2u && env.events[0] == 1 && env.events[1] == 3);
        assert(env.last_alloc_bytes == 5u * 40u && env.last_freed == old_buf + 8);
        assert(vec.begin == new_buf + 8 && vec.end == new_buf + 8 + 3u * 40u &&
               vec.capacity_end == new_buf + 8 + 5u * 40u);
        assert(std::memcmp(new_buf + 8, old_buf + 8, 3u * 40u) == 0);
        // Leading and trailing guard regions untouched.
        for (std::size_t i = 0u; i < 8u; ++i) {
            assert(new_buf[i] == static_cast<std::uint8_t>(i * 19u + 7u));
        }
        for (std::size_t i = 8u + 3u * 40u; i < 320u; ++i) {
            assert(new_buf[i] == static_cast<std::uint8_t>(i * 19u + 7u));
        }

        // Single-record zero-capacity probe skips null write and advances end by 40.
        vec.end = vec.begin + 40u;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 0u;
        assert(reallocate_worker_record40_vector(vec, 0u, hooks));
        assert(vec.begin == nullptr && vec.capacity_end == nullptr &&
               reinterpret_cast<std::uintptr_t>(vec.end) == 40u);
    }

    // C. WorkerRecord56Vector (VA 0x51FD40, source-1969)
    {
        std::uint8_t old_buf[56u * 4u + 16u]{};
        std::uint8_t new_buf[56u * 5u + 32u]{};
        for (std::size_t i = 0u; i < sizeof(old_buf); ++i) {
            old_buf[i] = static_cast<std::uint8_t>(i * 37u + 9u);
        }
        for (std::size_t i = 0u; i < sizeof(new_buf); ++i) {
            new_buf[i] = static_cast<std::uint8_t>(i * 19u + 0x63u);
        }

        WorkerRecord56Vector vec{old_buf, old_buf + 3u * 56u, old_buf + 4u * 56u};
        Env env{};
        env.new_buf = new_buf;
        env.old_buf = old_buf;
        env.vec_begin = &vec.begin;
        env.vec_end = &vec.end;
        env.vec_cap = &vec.capacity_end;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 3u * 56u;
        env.copied_stride = 56u;
        env.copied_active = 54u; // Bytes [54..55] padding left untouched.
        WorkerRecordVectorHooks hooks{alloc_fn, free_fn, bad_alloc_fn, &env};

        assert(!reallocate_worker_record56_vector(vec, kWorkerRecord56VectorMaxCapacity + 1u, hooks));
        assert(env.alloc_calls == 0 && env.bad_alloc_calls == 1);
        env.fail_alloc = true;
        assert(!reallocate_worker_record56_vector(vec, kWorkerRecord56VectorMaxCapacity, hooks));
        assert(env.alloc_calls == 1 && env.last_alloc_bytes == kWorkerRecord56VectorMaxCapacity * 56u);
        assert(env.bad_alloc_calls == 2);

        env.fail_alloc = false;
        env.events.clear();
        assert(reallocate_worker_record56_vector(vec, 4u, hooks));
        assert(env.events.size() == 2u && env.events[0] == 1 && env.events[1] == 3);
        assert(env.last_alloc_bytes == 4u * 56u && env.last_freed == old_buf);
        assert(vec.begin == new_buf && vec.end == new_buf + 3u * 56u &&
               vec.capacity_end == new_buf + 4u * 56u);
        for (std::size_t r = 0u; r < 3u; ++r) {
            assert(std::memcmp(new_buf + r * 56u, old_buf + r * 56u, 54u) == 0);
            assert(new_buf[r * 56u + 54u] == static_cast<std::uint8_t>((r * 56u + 54u) * 19u + 0x63u));
            assert(new_buf[r * 56u + 55u] == static_cast<std::uint8_t>((r * 56u + 55u) * 19u + 0x63u));
        }
    }

    // D. WorkerRecord84Vector (VA 0x51FF50, source-1947)
    {
        std::uint8_t old_buf[512]{};
        std::uint8_t new_buf[512]{};
        for (std::size_t i = 0u; i < 512u; ++i) {
            old_buf[i] = static_cast<std::uint8_t>(i * 37u + 19u);
            new_buf[i] = static_cast<std::uint8_t>(i * 11u + 0x53u);
        }

        WorkerRecord84Vector vec{old_buf, old_buf + 4u * 84u, old_buf + 5u * 84u};
        Env env{};
        env.new_buf = new_buf;
        env.old_buf = old_buf;
        env.vec_begin = &vec.begin;
        env.vec_end = &vec.end;
        env.vec_cap = &vec.capacity_end;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 4u * 84u;
        env.copied_stride = 84u;
        env.copied_active = 84u;
        WorkerRecordVectorHooks hooks{alloc_fn, free_fn, bad_alloc_fn, &env};

        assert(!reallocate_worker_record84_vector(vec, kWorkerRecord84VectorMaxCapacity + 1u, hooks));
        assert(env.alloc_calls == 0 && env.bad_alloc_calls == 1);
        env.fail_alloc = true;
        assert(!reallocate_worker_record84_vector(vec, kWorkerRecord84VectorMaxCapacity, hooks));
        assert(env.alloc_calls == 1 && env.last_alloc_bytes == kWorkerRecord84VectorMaxCapacity * 84u);
        assert(env.bad_alloc_calls == 2);

        env.fail_alloc = false;
        env.events.clear();
        assert(reallocate_worker_record84_vector(vec, 4u, hooks));
        assert(env.events.size() == 2u && env.events[0] == 1 && env.events[1] == 3);
        assert(env.last_alloc_bytes == 4u * 84u && env.last_freed == old_buf);
        assert(vec.begin == new_buf && vec.end == new_buf + 4u * 84u &&
               vec.capacity_end == new_buf + 4u * 84u);
        assert(std::memcmp(new_buf, old_buf, 4u * 84u) == 0);
        for (std::size_t i = 4u * 84u; i < 512u; ++i) {
            assert(new_buf[i] == static_cast<std::uint8_t>(i * 11u + 0x53u));
        }

        // Single-record zero-capacity probe skips null write and advances end by 84.
        vec.end = vec.begin + 84u;
        env.expected_begin = vec.begin;
        env.expected_end = vec.end;
        env.expected_cap = vec.capacity_end;
        env.expected_copied_bytes = 0u;
        assert(reallocate_worker_record84_vector(vec, 0u, hooks));
        assert(vec.begin == nullptr && vec.capacity_end == nullptr &&
               reinterpret_cast<std::uintptr_t>(vec.end) == 84u);
    }
}

// 31. record12-default-initialize & record12-zero-initialize
//     (source-534 VA 0x41DB10, source-554 VA 0x437ED0)
void test_record12_initializers() {
    // Null and invalid non-null pointers with count 0, plus null with count 1 (no-op).
    record12_default_initialize(nullptr, 0u);
    record12_default_initialize(nullptr, 1u);
    record12_default_initialize(reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1000u)), 0u);
    record12_zero_initialize(nullptr, 0u);
    record12_zero_initialize(nullptr, 1u);
    record12_zero_initialize(reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1000u)), 0u);

    constexpr std::size_t kTotal = 8u;
    OpaqueRecord12 buf[kTotal]{};
    auto seed = [&buf](std::uint32_t salt) {
        for (std::size_t i = 0u; i < kTotal; ++i) {
            buf[i].words[0] = 0x11110000u ^ salt ^ static_cast<std::uint32_t>(i * 3u);
            buf[i].words[1] = 0x22220000u ^ salt ^ static_cast<std::uint32_t>(i * 5u);
            buf[i].words[2] = 0x33330000u ^ salt ^ static_cast<std::uint32_t>(i * 7u);
        }
    };

    for (std::uint32_t count = 0u; count <= 6u; ++count) {
        // Default-initialize: {0, 0xffffffff, 0} on [1..1+count), guards untouched.
        seed(0xa5a5u + count);
        OpaqueRecord12 snapshot[kTotal]{};
        std::memcpy(snapshot, buf, sizeof(buf));
        record12_default_initialize(&buf[1], count);
        assert(std::memcmp(&buf[0], &snapshot[0], sizeof(OpaqueRecord12)) == 0);
        for (std::uint32_t i = 0u; i < count; ++i) {
            assert(buf[1u + i].words[0] == 0u);
            assert(buf[1u + i].words[1] == 0xffffffffu);
            assert(buf[1u + i].words[2] == 0u);
        }
        for (std::size_t i = 1u + count; i < kTotal; ++i) {
            assert(std::memcmp(&buf[i], &snapshot[i], sizeof(OpaqueRecord12)) == 0);
        }

        // Zero-initialize: {0, 0, 0} on [1..1+count), guards untouched.
        seed(0x5a5au + count);
        std::memcpy(snapshot, buf, sizeof(buf));
        record12_zero_initialize(&buf[1], count);
        assert(std::memcmp(&buf[0], &snapshot[0], sizeof(OpaqueRecord12)) == 0);
        for (std::uint32_t i = 0u; i < count; ++i) {
            assert(buf[1u + i].words[0] == 0u);
            assert(buf[1u + i].words[1] == 0u);
            assert(buf[1u + i].words[2] == 0u);
        }
        for (std::size_t i = 1u + count; i < kTotal; ++i) {
            assert(std::memcmp(&buf[i], &snapshot[i], sizeof(OpaqueRecord12)) == 0);
        }
    }
}

// 32. record12-copy-assign-range, record12-range-copy-construct, record12-copy-range
//     (source-595 VA 0x43E7A0, source-639 VA 0x437FE0, source-967 VA 0x42BB40)
void test_record12_range_copies() {
    auto* fake_ptr = reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(0x1000u));

    // Empty ranges never dereference.
    assert(copy_assign_record12_range(nullptr, nullptr, fake_ptr) == fake_ptr);
    assert(copy_construct_record12_range(fake_ptr, fake_ptr, nullptr) == nullptr);
    assert(copy_record12_range(fake_ptr, fake_ptr, nullptr) == nullptr);

    // Single-record null destination skips source loads and advances cursor to 12.
    assert(reinterpret_cast<std::uintptr_t>(
               copy_construct_record12_range(fake_ptr, fake_ptr + 12u, nullptr)) == 12u);
    assert(reinterpret_cast<std::uintptr_t>(
               copy_record12_range(fake_ptr, fake_ptr + 12u, nullptr)) == 12u);

    // Disjoint, self-copy, forward record-aligned overlap, and backward overlap across all three.
    {
        std::uint8_t arena[96]{};
        auto fill = [&arena]() {
            for (std::size_t i = 0u; i < sizeof(arena); ++i) {
                arena[i] = static_cast<std::uint8_t>(i * 29u + 7u);
            }
        };

        // copy_assign_record12_range: disjoint 3 records.
        fill();
        void* end = copy_assign_record12_range(arena + 12u, arena + 48u, arena + 48u);
        assert(end == arena + 84u);
        assert(std::memcmp(arena + 48u, arena + 12u, 36u) == 0);
        // Guards untouched.
        for (std::size_t i = 0u; i < 12u; ++i) {
            assert(arena[i] == static_cast<std::uint8_t>(i * 29u + 7u));
        }
        for (std::size_t i = 84u; i < 96u; ++i) {
            assert(arena[i] == static_cast<std::uint8_t>(i * 29u + 7u));
        }

        // Forward record-aligned overlap propagates first record across range.
        fill();
        std::uint8_t first_rec[12]{};
        std::memcpy(first_rec, arena + 12u, 12u);
        end = copy_assign_record12_range(arena + 12u, arena + 48u, arena + 24u);
        assert(end == arena + 60u);
        assert(std::memcmp(arena + 24u, first_rec, 12u) == 0);
        assert(std::memcmp(arena + 36u, first_rec, 12u) == 0);
        assert(std::memcmp(arena + 48u, first_rec, 12u) == 0);

        // Sub-record overlap (+4 bytes): compare 8+4 snapshot (copy_record12_range /
        // copy_assign_record12_range) against 4+4+4 word copy (copy_construct_record12_range).
        // With src = [A0..A3, B0..B3, C0..C3] and dst = src + 4:
        // - 8+4: reads [A,B] snapshot, writes [A,B] at +4..+11 (overwriting C with B!),
        //        then reads +8..+11 (now B!) and writes B at +12..+15 -> [A, A, B, B].
        // - 4+4+4: word0 writes A at +4 (overwriting B!), word1 reads +4 (now A!) and
        //          writes A at +8 (overwriting C!), word2 reads +8 (now A!) and writes A at +12
        //          -> [A, A, A, A].
        std::uint8_t ov_84[16] = {
            0x10u, 0x11u, 0x12u, 0x13u,
            0x20u, 0x21u, 0x22u, 0x23u,
            0x30u, 0x31u, 0x32u, 0x33u,
            0x40u, 0x41u, 0x42u, 0x43u,
        };
        std::uint8_t ov_assign[16]{};
        std::uint8_t ov_444[16]{};
        std::memcpy(ov_assign, ov_84, 16u);
        std::memcpy(ov_444, ov_84, 16u);

        assert(copy_record12_range(ov_84, ov_84 + 12u, ov_84 + 4u) == ov_84 + 16u);
        assert(copy_assign_record12_range(ov_assign, ov_assign + 12u, ov_assign + 4u) ==
               ov_assign + 16u);
        assert(copy_construct_record12_range(ov_444, ov_444 + 12u, ov_444 + 4u) == ov_444 + 16u);

        const std::uint8_t expect_84[16] = {
            0x10u, 0x11u, 0x12u, 0x13u,
            0x10u, 0x11u, 0x12u, 0x13u,
            0x20u, 0x21u, 0x22u, 0x23u,
            0x20u, 0x21u, 0x22u, 0x23u,
        };
        const std::uint8_t expect_444[16] = {
            0x10u, 0x11u, 0x12u, 0x13u,
            0x10u, 0x11u, 0x12u, 0x13u,
            0x10u, 0x11u, 0x12u, 0x13u,
            0x10u, 0x11u, 0x12u, 0x13u,
        };
        assert(std::memcmp(ov_84, expect_84, 16u) == 0);
        assert(std::memcmp(ov_assign, expect_84, 16u) == 0);
        assert(std::memcmp(ov_444, expect_444, 16u) == 0);
    }
}

// 33. record12-capacity-growth, record12-vector-reallocate, record12-vector-ensure-spare
//     (source-1051 VA 0x5A95F0, source-1949 VA 0x429B50, source-1948 VA 0x429BE0)
void test_record12_growth_and_vector_lifecycle() {
    // A. select_record12_growth_capacity (VA 0x5A95F0, source-1051)
    {
        // Normal even/odd capacities and minimum selection.
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1000u}, 0u) == 0u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1000u}, 1u) == 1u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x100cu}, 1u) == 1u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1018u}, 1u) == 3u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1024u}, 1u) == 4u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1030u}, 1u) == 6u);
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1030u}, 9u) == 9u);

        // Partial byte delta truncates toward zero (23 / 12 == 1 -> grown = 1).
        assert(select_record12_growth_capacity({0x1000u, 0x1000u, 0x1017u}, 1u) == 1u);

        // Max positive signed 32-bit delta: 0x7fffffff / 12 = 0x0aaaaaaa -> 1.5x = 0x0fffffff.
        assert(select_record12_growth_capacity({0u, 0u, 0x7fffffffu}, 1u) == 0x0fffffffu);
        assert(select_record12_growth_capacity({0u, 0u, 0x7fffffffu}, 0x10000000u) == 0x10000000u);

        // Most-negative signed 32-bit delta (0x80000000 -> -0x0aaaaaaa = 0xf5555556u) triggers
        // the unsigned overflow guard (grown = 0) and returns minimum.
        assert(select_record12_growth_capacity({0u, 0u, 0x80000000u}, 7u) == 7u);

        // Negative signed byte difference (-12 -> 0xffffffffu) also clamps grown to 0 -> minimum.
        assert(select_record12_growth_capacity({0x2000u, 0x2000u, 0x1ff4u}, 5u) == 5u);
    }

    // B. reallocate_opaque_record12_vector (VA 0x429B50, source-1949)
    {
        struct Env {
            OpaqueRecord12Vector* vec = nullptr;
            std::uint8_t* new_buf = nullptr;
            std::uint8_t* expected_old_begin = nullptr;
            std::uint8_t* expected_old_end = nullptr;
            std::uint8_t* expected_old_cap = nullptr;
            std::vector<int> events;
            std::uint32_t last_alloc_bytes = 0u;
            void* last_freed = nullptr;
            bool fail_alloc = false;
            int alloc_calls = 0;
            int bad_alloc_calls = 0;
        };
        auto alloc_fn = [](std::uint32_t bytes, void* ud) -> void* {
            auto* e = static_cast<Env*>(ud);
            ++e->alloc_calls;
            e->last_alloc_bytes = bytes;
            e->events.push_back(1);
            if (e->fail_alloc) {
                return nullptr;
            }
            return e->new_buf;
        };
        auto free_fn = [](void* ptr, void* ud) {
            auto* e = static_cast<Env*>(ud);
            e->last_freed = ptr;
            e->events.push_back(2);
            // Deallocate must observe the old header pointers before replacement.
            assert(e->vec->begin == e->expected_old_begin);
            assert(e->vec->end == e->expected_old_end);
            assert(e->vec->capacity_end == e->expected_old_cap);
        };
        auto bad_alloc_fn = [](void* ud) {
            auto* e = static_cast<Env*>(ud);
            ++e->bad_alloc_calls;
            e->events.push_back(3);
        };

        std::uint8_t old_buf[96]{};
        std::uint8_t new_buf[144]{};
        for (std::size_t i = 0u; i < sizeof(old_buf); ++i) {
            old_buf[i] = static_cast<std::uint8_t>(i * 17u + 3u);
        }
        for (std::size_t i = 0u; i < sizeof(new_buf); ++i) {
            new_buf[i] = static_cast<std::uint8_t>(i * 13u + 0x55u);
        }

        OpaqueRecord12Vector vec{old_buf, old_buf + 4u * 12u, old_buf + 6u * 12u};
        Env env{};
        env.vec = &vec;
        env.new_buf = new_buf;
        env.expected_old_begin = vec.begin;
        env.expected_old_end = vec.end;
        env.expected_old_cap = vec.capacity_end;

        OpaqueRecord12VectorHooks hooks{};
        hooks.allocate = alloc_fn;
        hooks.deallocate = free_fn;
        hooks.on_bad_alloc = bad_alloc_fn;
        hooks.user_data = &env;

        // Capacity above 0x15555555 skips allocate and invokes on_bad_alloc.
        assert(!reallocate_opaque_record12_vector(vec, kWorkerRecord12VectorMaxCapacity + 1u, hooks));
        assert(env.alloc_calls == 0 && env.bad_alloc_calls == 1);
        assert(vec.begin == old_buf && vec.end == old_buf + 48u && vec.capacity_end == old_buf + 72u);

        // Allocation failure at max capacity invokes allocate(0xfffffffc) then on_bad_alloc.
        env.fail_alloc = true;
        assert(!reallocate_opaque_record12_vector(vec, kWorkerRecord12VectorMaxCapacity, hooks));
        assert(env.alloc_calls == 1 && env.last_alloc_bytes == kWorkerRecord12VectorMaxCapacity * 12u);
        assert(env.bad_alloc_calls == 2);

        // Normal grow copies 4 records, frees old_buf, and updates pointers.
        env.fail_alloc = false;
        env.events.clear();
        assert(reallocate_opaque_record12_vector(vec, 8u, hooks));
        assert(env.events.size() == 2u && env.events[0] == 1 && env.events[1] == 2);
        assert(env.last_alloc_bytes == 96u && env.last_freed == old_buf);
        assert(vec.begin == new_buf && vec.end == new_buf + 48u && vec.capacity_end == new_buf + 96u);
        assert(std::memcmp(new_buf, old_buf, 48u) == 0);
        for (std::size_t i = 48u; i < sizeof(new_buf); ++i) {
            assert(new_buf[i] == static_cast<std::uint8_t>(i * 13u + 0x55u));
        }

        // Single-record zero-capacity probe skips null write and sets end = 12.
        vec.end = vec.begin + 12u;
        env.expected_old_begin = vec.begin;
        env.expected_old_end = vec.end;
        env.expected_old_cap = vec.capacity_end;
        assert(reallocate_opaque_record12_vector(vec, 0u, hooks));
        assert(vec.begin == nullptr && vec.capacity_end == nullptr &&
               reinterpret_cast<std::uintptr_t>(vec.end) == 12u);
    }

    // C. ensure_opaque_record12_vector_spare (VA 0x429BE0, source-1948)
    {
        struct Env {
            int realloc_calls = 0;
            std::uint32_t last_cap = 0u;
            std::string error_msg;
        };
        auto realloc_override = [](OpaqueRecord12Vector*, std::uint32_t cap, void* ud) {
            auto* e = static_cast<Env*>(ud);
            ++e->realloc_calls;
            e->last_cap = cap;
        };
        auto length_err = [](const char* msg, void* ud) {
            static_cast<Env*>(ud)->error_msg = msg;
        };

        Env env{};
        OpaqueRecord12VectorHooks hooks{};
        hooks.reallocate_override = realloc_override;
        hooks.on_length_error = length_err;
        hooks.user_data = &env;

        // Sufficient spare (>= 12 bytes) -> no reallocation.
        OpaqueRecord12Vector v{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0x100cu),
            reinterpret_cast<std::uint8_t*>(0x1018u),
        };
        assert(ensure_opaque_record12_vector_spare(v, nullptr, hooks));
        assert(env.realloc_calls == 0);

        // Negative signed spare (capacity_end < end) wraps to large unsigned >= 1 -> early return.
        OpaqueRecord12Vector neg_spare{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0x1024u),
            reinterpret_cast<std::uint8_t*>(0x1018u),
        };
        assert(ensure_opaque_record12_vector_spare(neg_spare, nullptr, hooks));
        assert(env.realloc_calls == 0);

        // Partial byte spare (< 12 bytes -> 0 records spare) triggers reallocation.
        OpaqueRecord12Vector partial{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0x1030u), // size = 4
            reinterpret_cast<std::uint8_t*>(0x103bu), // cap = 4 (59 / 12 == 4), spare = 11 / 12 == 0
        };
        assert(ensure_opaque_record12_vector_spare(partial, nullptr, hooks));
        assert(env.realloc_calls == 1 && env.last_cap == 6u);

        // Empty null vector grows to minimum = 1.
        OpaqueRecord12Vector empty{};
        assert(ensure_opaque_record12_vector_spare(empty, nullptr, hooks));
        assert(env.realloc_calls == 2 && env.last_cap == 1u);

        // Max positive signed 32-bit span (0x7ffffffc -> 0x0aaaaaaa records) grows 1.5x to 0x0fffffff.
        OpaqueRecord12Vector max_pos{
            reinterpret_cast<std::uint8_t*>(0x1000u),
            reinterpret_cast<std::uint8_t*>(0x1000u + 0x7ffffffcu),
            reinterpret_cast<std::uint8_t*>(0x1000u + 0x7ffffffcu),
        };
        assert(ensure_opaque_record12_vector_spare(max_pos, nullptr, hooks));
        assert(env.realloc_calls == 3 && env.last_cap == 0x0fffffffu);

        // Wrapped negative span with zero spare (end == capacity_end == begin - 12):
        // size = 0xffffffff, minimum = 0, overflow guard clamps grown = 0 -> reallocate(0).
        OpaqueRecord12Vector wrapped_neg{
            reinterpret_cast<std::uint8_t*>(0x2000u),
            reinterpret_cast<std::uint8_t*>(0x1ff4u),
            reinterpret_cast<std::uint8_t*>(0x1ff4u),
        };
        assert(ensure_opaque_record12_vector_spare(wrapped_neg, nullptr, hooks));
        assert(env.realloc_calls == 4 && env.last_cap == 0u);
        assert(env.error_msg.empty());

        // Full integrated chain (no override): grows via reallocate_opaque_record12_vector
        // and preserves payload bytes across multiple growths.
        OpaqueRecord12Vector live{};
        for (std::uint32_t i = 0u; i < 6u; ++i) {
            assert(ensure_opaque_record12_vector_spare(live));
            assert(live.capacity_end - live.end >= 12);
            OpaqueRecord12 rec{{i + 1u, i * 10u + 2u, i * 100u + 3u}};
            std::memcpy(live.end, &rec, sizeof(rec));
            live.end += 12u;
        }
        assert(live.end - live.begin == 72);
        assert(live.capacity_end - live.begin == 72); // 0->1->2->3->4->6
        for (std::uint32_t i = 0u; i < 6u; ++i) {
            OpaqueRecord12 got{};
            std::memcpy(&got, live.begin + i * 12u, sizeof(got));
            assert(got.words[0] == i + 1u && got.words[1] == i * 10u + 2u &&
                   got.words[2] == i * 100u + 3u);
        }
        live.end = live.begin;
        assert(reallocate_opaque_record12_vector(live, 0u));
        assert(live.begin == nullptr && live.end == nullptr && live.capacity_end == nullptr);
    }
}

// 34. nested-vector12-range-assign & nested-record-pair-copy
//     (source-742 VA 0x43E7D0, source-504 VA 0x490E70)
void test_nested_vector12_and_pair_copy() {
    // A. assign_nested_vector12_range (VA 0x43E7D0, source-742)
    {
        struct Env {
            std::vector<std::pair<NestedVector12*, const NestedVector12*>> calls;
        };
        auto assign_fn = [](NestedVector12* dst, const NestedVector12* src, void* ud) {
            static_cast<Env*>(ud)->calls.push_back({dst, src});
            *dst = *src;
        };

        Env env{};
        NestedVector12AssignHooks hooks{assign_fn, &env};

        // Empty range never invokes hook.
        assert(assign_nested_vector12_range(nullptr, nullptr, nullptr, hooks) == nullptr);
        assert(env.calls.empty());

        // Forward sequential aliasing: dst = src + 1 propagates element 0 across all slots.
        std::uint32_t storage[8]{};
        NestedVector12 arr[4] = {
            {storage + 0, storage + 1, storage + 2},
            {storage + 2, storage + 3, storage + 4},
            {storage + 4, storage + 5, storage + 6},
            {storage + 6, storage + 7, storage + 8},
        };
        NestedVector12* end = assign_nested_vector12_range(&arr[0], &arr[3], &arr[1], hooks);
        assert(end == &arr[4]);
        assert(env.calls.size() == 3u);
        assert(env.calls[0].first == &arr[1] && env.calls[0].second == &arr[0]);
        assert(env.calls[1].first == &arr[2] && env.calls[1].second == &arr[1]);
        assert(env.calls[2].first == &arr[3] && env.calls[2].second == &arr[2]);
        for (std::size_t i = 0u; i < 4u; ++i) {
            assert(arr[i].begin == storage + 0 && arr[i].end == storage + 1 &&
                   arr[i].capacity_end == storage + 2);
        }

        // Default null hook performs shallow copy.
        NestedVector12 src[2] = {
            {storage + 1, storage + 2, storage + 3},
            {storage + 3, storage + 4, storage + 5},
        };
        NestedVector12 dst[2]{};
        assert(assign_nested_vector12_range(src, src + 2, dst) == dst + 2);
        assert(dst[0].begin == storage + 1 && dst[1].capacity_end == storage + 5);
    }

    // B. copy_nested_record12_pair (VA 0x490E70, source-504)
    {
        // Null nested returns false without touching outputs.
        NestedRecordPairOwner absent{};
        absent.nested = nullptr;
        assert(!copy_nested_record12_pair(absent, nullptr, nullptr));

        // Disjoint copy from nested+0x70 and nested+0x64.
        std::uint8_t buf_a[256]{};
        std::uint8_t buf_b[256]{};
        for (std::size_t i = 0u; i < 256u; ++i) {
            buf_a[i] = static_cast<std::uint8_t>(i * 37u + 11u);
            buf_b[i] = static_cast<std::uint8_t>(i * 53u + 29u);
        }

        NestedRecordPairOwner owner{};
        owner.nested = buf_a;
        std::uint8_t out_first[12]{};
        std::uint8_t out_second[12]{};
        assert(copy_nested_record12_pair(owner, out_first, out_second));
        assert(std::memcmp(out_first, buf_a + 0x70u, 12u) == 0);
        assert(std::memcmp(out_second, buf_a + 0x64u, 12u) == 0);

        // Overlapping first output (nested + 0x74) verifies ordered 8-byte then 4-byte transfer.
        std::uint8_t overlap_buf[256]{};
        std::memcpy(overlap_buf, buf_a, 256u);
        owner.nested = overlap_buf;
        std::uint8_t expected_first_8[8]{};
        std::memcpy(expected_first_8, overlap_buf + 0x70u, 8u);
        assert(copy_nested_record12_pair(owner, overlap_buf + 0x74u, out_second));
        // Bytes [0x74..0x7b] received [0x70..0x77]; then trailing 4 bytes read from [0x78..0x7b]
        // (which now equal original [0x74..0x77]!) and wrote to [0x7c..0x7f].
        assert(std::memcmp(overlap_buf + 0x74u, expected_first_8, 8u) == 0);
        assert(std::memcmp(overlap_buf + 0x7cu, expected_first_8 + 4u, 4u) == 0);
        assert(std::memcmp(out_second, overlap_buf + 0x64u, 12u) == 0);

        // Pointer-redirect aliasing: `first` writes directly over `owner.nested` (first 8 bytes)
        // plus 4 scratch bytes following it, redirecting `owner.nested` to `buf_b`.
        // Reloading `owner.nested` before the second copy must read `buf_b + 0x64..0x6f`.
        struct RedirectOwner {
            NestedRecordPairOwner owner{};
            std::uint8_t tail_pad[8]{};
        } redir{};
        std::uint8_t redirect_src[256]{};
        std::memcpy(redirect_src, buf_a, 256u);
        std::uint8_t* const replacement_ptr = buf_b;
        static_assert(sizeof(replacement_ptr) <= 8u, "pointer fits in first 8-byte store");
        std::memcpy(redirect_src + 0x70u, &replacement_ptr, sizeof(replacement_ptr));
        redir.owner.nested = redirect_src;

        std::uint8_t redirected_second[12]{};
        assert(copy_nested_record12_pair(redir.owner, &redir.owner.nested, redirected_second));
        assert(redir.owner.nested == buf_b);
        assert(std::memcmp(redirected_second, buf_b + 0x64u, 12u) == 0);
    }
}

// 34. worker-record64-reallocate and worker-reserve-record-vectors
//     (VA 0x51FE60, VA 0x51DB50; Decomp/native/worker_record64_reallocate.S,
//      Decomp/native/worker_reserve_record_vectors.S)
void test_worker_record64_and_bank_reserve() {
    // A. reallocate_worker_record64_vector
    {
        struct Env {
            int bad_allocs = 0;
            int frees = 0;
            bool fail_alloc = false;
            std::vector<std::uint32_t> alloc_sizes;
        } env{};

        WorkerRecordVectorHooks hooks{};
        hooks.allocate = [](std::uint32_t bytes, void* ud) -> void* {
            auto* e = static_cast<Env*>(ud);
            e->alloc_sizes.push_back(bytes);
            if (e->fail_alloc) {
                return nullptr;
            }
            return ::operator new(bytes, std::nothrow);
        };
        hooks.deallocate = [](void* ptr, void* ud) {
            ++static_cast<Env*>(ud)->frees;
            ::operator delete(ptr);
        };
        hooks.on_bad_alloc = [](void* ud) { ++static_cast<Env*>(ud)->bad_allocs; };
        hooks.user_data = &env;

        WorkerRecord64Vector vec{};
        // Overflow guard (> 0x03ffffff) does not call allocate.
        assert(!reallocate_worker_record64_vector(vec, kWorkerRecord64VectorMaxCapacity + 1u, hooks));
        assert(env.bad_allocs == 1 && env.alloc_sizes.empty());

        // Allocation failure calls on_bad_alloc and preserves vector.
        env.fail_alloc = true;
        assert(!reallocate_worker_record64_vector(vec, 2u, hooks));
        assert(env.bad_allocs == 2 && env.alloc_sizes.size() == 1u && env.alloc_sizes[0] == 128u);
        assert(vec.begin == nullptr);

        // Grow from empty -> 2 records, populate 2 records, grow -> 4 records.
        env.fail_alloc = false;
        assert(reallocate_worker_record64_vector(vec, 2u, hooks));
        assert(vec.begin != nullptr && vec.end == vec.begin && vec.capacity_end == vec.begin + 128u);
        for (std::size_t i = 0u; i < 128u; ++i) {
            vec.begin[i] = static_cast<std::uint8_t>(0x20u + i);
        }
        vec.end = vec.begin + 128u;

        assert(reallocate_worker_record64_vector(vec, 4u, hooks));
        assert(env.frees == 1);
        assert(vec.end - vec.begin == 128);
        assert(vec.capacity_end - vec.begin == 256);
        for (std::size_t i = 0u; i < 128u; ++i) {
            assert(vec.begin[i] == static_cast<std::uint8_t>(0x20u + i));
        }

        // Single-element shrink to 0 skips writes at null cursor and frees old buffer.
        vec.end = vec.begin + 64u;
        assert(reallocate_worker_record64_vector(vec, 0u, hooks));
        assert(env.frees == 2);
        assert(vec.begin == nullptr && vec.end == reinterpret_cast<std::uint8_t*>(64u) &&
               vec.capacity_end == nullptr);

        // Empty-vector reallocate to 0 nulls all three pointers cleanly.
        vec.end = nullptr;
        assert(reallocate_worker_record64_vector(vec, 1u, hooks));
        assert(reallocate_worker_record64_vector(vec, 0u, hooks));
        assert(env.frees == 3);
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    }

    // B. reserve_worker_record_vectors: hook call order, exact thresholds, and linked cleanup.
    {
        struct LogEntry {
            int stride = 0;
            std::uint32_t cap = 0u;
        };
        struct Env {
            std::vector<LogEntry> log;
            bool fail_on_64 = false;
        } env{};

        WorkerRecordVectorReserveHooks rhooks{};
        rhooks.reallocate_40 = [](WorkerRecord40Vector* v, std::uint32_t c, void* ud) {
            static_cast<Env*>(ud)->log.push_back({40, c});
            return reallocate_worker_record40_vector(*v, c);
        };
        rhooks.reallocate_56 = [](WorkerRecord56Vector* v, std::uint32_t c, void* ud) {
            static_cast<Env*>(ud)->log.push_back({56, c});
            return reallocate_worker_record56_vector(*v, c);
        };
        rhooks.reallocate_64 = [](WorkerRecord64Vector* v, std::uint32_t c, void* ud) {
            auto* e = static_cast<Env*>(ud);
            e->log.push_back({64, c});
            if (e->fail_on_64) {
                return false;
            }
            return reallocate_worker_record64_vector(*v, c);
        };
        rhooks.reallocate_84 = [](WorkerRecord84Vector* v, std::uint32_t c, void* ud) {
            static_cast<Env*>(ud)->log.push_back({84, c});
            return reallocate_worker_record84_vector(*v, c);
        };
        rhooks.reallocate_32 = [](WorkerRecord32Vector* v, std::uint32_t c, void* ud) {
            static_cast<Env*>(ud)->log.push_back({32, c});
            return reallocate_worker_record32_vector(*v, c);
        };
        rhooks.user_data = &env;

        WorkerRecordVectorBank bank{};
        assert(reserve_worker_record_vectors(bank, rhooks));
        assert(env.log.size() == 32u); // 4 buckets x 8 vectors
        const LogEntry expected_bucket[8] = {
            {40, 0x20u}, {40, 0x40u}, {56, 0x20u}, {56, 0x20u},
            {64, 0x20u}, {84, 0x20u}, {84, 0x20u}, {32, 0x20u},
        };
        for (std::size_t b = 0u; b < 4u; ++b) {
            for (std::size_t k = 0u; k < 8u; ++k) {
                assert(env.log[b * 8u + k].stride == expected_bucket[k].stride);
                assert(env.log[b * 8u + k].cap == expected_bucket[k].cap);
            }
            assert(bank.buckets[b].records40_a.capacity_end - bank.buckets[b].records40_a.begin == 0x20 * 40);
            assert(bank.buckets[b].records40_b.capacity_end - bank.buckets[b].records40_b.begin == 0x40 * 40);
            assert(bank.buckets[b].records56_a.capacity_end - bank.buckets[b].records56_a.begin == 0x20 * 56);
            assert(bank.buckets[b].records56_b.capacity_end - bank.buckets[b].records56_b.begin == 0x20 * 56);
            assert(bank.buckets[b].records64.capacity_end - bank.buckets[b].records64.begin == 0x20 * 64);
            assert(bank.buckets[b].records84_a.capacity_end - bank.buckets[b].records84_a.begin == 0x20 * 84);
            assert(bank.buckets[b].records84_b.capacity_end - bank.buckets[b].records84_b.begin == 0x20 * 84);
            assert(bank.buckets[b].records32.capacity_end - bank.buckets[b].records32.begin == 0x20 * 32);
        }

        // Calling again with sufficient capacities performs zero reallocations.
        env.log.clear();
        assert(reserve_worker_record_vectors(bank, rhooks));
        assert(env.log.empty());

        // Free all buffers and verify early failure propagation on records64.
        for (std::size_t b = 0u; b < 4u; ++b) {
            (void)reallocate_worker_record40_vector(bank.buckets[b].records40_a, 0u);
            (void)reallocate_worker_record40_vector(bank.buckets[b].records40_b, 0u);
            (void)reallocate_worker_record56_vector(bank.buckets[b].records56_a, 0u);
            (void)reallocate_worker_record56_vector(bank.buckets[b].records56_b, 0u);
            (void)reallocate_worker_record64_vector(bank.buckets[b].records64, 0u);
            (void)reallocate_worker_record84_vector(bank.buckets[b].records84_a, 0u);
            (void)reallocate_worker_record84_vector(bank.buckets[b].records84_b, 0u);
            (void)reallocate_worker_record32_vector(bank.buckets[b].records32, 0u);
        }
        env.fail_on_64 = true;
        assert(!reserve_worker_record_vectors(bank, rhooks));
        assert(env.log.size() == 5u && env.log[4].stride == 64);
        // Clean up the 4 vectors allocated before the simulated failure in bucket 0.
        (void)reallocate_worker_record40_vector(bank.buckets[0].records40_a, 0u);
        (void)reallocate_worker_record40_vector(bank.buckets[0].records40_b, 0u);
        (void)reallocate_worker_record56_vector(bank.buckets[0].records56_a, 0u);
        (void)reallocate_worker_record56_vector(bank.buckets[0].records56_b, 0u);
    }
}

// 35. worker-pair-copy-construct-range, worker-pair-vector-construct,
//     worker-pointer-ensure-spare, worker-pointer-vector-append, worker-quad-vector-reserve
//     (VAs 0x41C7C0, 0x42BFD0, 0x429CE0, 0x42C2A0, 0x440CC0)
void test_worker_pair_pointer_and_quad_vectors() {
    // A. copy_construct_worker_pair_range (normal, null-dest advancement, exception rollback)
    {
        alignas(4) std::uint8_t pool[64]{};
        std::memcpy(pool + 4u + 0u, "alpha", 6u);
        std::memcpy(pool + 4u + 16u, "beta", 5u);
        std::memcpy(pool + 4u + 32u, "boom", 5u);

        struct Env {
            std::vector<std::string> constructed;
            std::vector<std::uint32_t> released;
            bool throw_on_boom = false;
        } env{};

        WorkerPairVectorHooks phooks{};
        phooks.pool_base = pool;
        phooks.construct_name = [](std::uint32_t* slot, const char* text, void* ud) {
            auto* e = static_cast<Env*>(ud);
            if (e->throw_on_boom && std::strcmp(text, "boom") == 0) {
                throw 42;
            }
            e->constructed.emplace_back(text);
            *slot = static_cast<std::uint32_t>(e->constructed.size() * 100u);
        };
        phooks.release_name = [](std::uint32_t* slot, void* ud) {
            static_cast<Env*>(ud)->released.push_back(*slot);
        };
        phooks.user_data = &env;

        const WorkerPair src[3] = {{0u, 11u}, {16u, 22u}, {32u, 33u}};
        WorkerPair dst[3]{};

        WorkerPair* end = copy_construct_worker_pair_range(src, src + 2, dst, phooks);
        assert(end == dst + 2);
        assert(env.constructed.size() == 2u && env.constructed[0] == "alpha" &&
               env.constructed[1] == "beta");
        assert(dst[0].name_offset == 100u && dst[0].value == 11u);
        assert(dst[1].name_offset == 200u && dst[1].value == 22u);

        // Null destination single-element copy skips hooks and advances by sizeof(WorkerPair).
        WorkerPair* null_end = copy_construct_worker_pair_range(src, src + 1, nullptr, phooks);
        assert(reinterpret_cast<std::uintptr_t>(null_end) == sizeof(WorkerPair));
        assert(env.constructed.size() == 2u);

        // Exception on element 2 rolls back elements 0 and 1 in forward order.
        env.constructed.clear();
        env.released.clear();
        env.throw_on_boom = true;
        bool caught = false;
        try {
            (void)copy_construct_worker_pair_range(src, src + 3, dst, phooks);
        } catch (int code) {
            caught = (code == 42);
        }
        assert(caught);
        assert(env.released.size() == 2u && env.released[0] == 100u && env.released[1] == 200u);
    }

    // B. construct_worker_pair_vector, ensure_worker_pointer_vector_spare, append_worker_pointer_vector
    {
        WorkerPointerVectorPair pair{};
        int dummy_a = 1, dummy_b = 2;
        void* dirty[1] = {&dummy_a};
        pair.first = {dirty, dirty + 1, dirty + 1};
        pair.second = {dirty, dirty + 1, dirty + 1};

        WorkerPointerVectorPair* ret = construct_worker_pair_vector(pair);
        assert(ret == &pair);
        assert(pair.first.begin != nullptr && pair.first.end == pair.first.begin);
        assert(pair.first.capacity_end - pair.first.begin == 0x10);
        assert(pair.second.begin != nullptr && pair.second.end == pair.second.begin);
        assert(pair.second.capacity_end - pair.second.begin == 0x10);
        ::operator delete(pair.first.begin);
        ::operator delete(pair.second.begin);

        // ensure_worker_pointer_vector_spare: length error + 1.5x growth + alias-aware append.
        struct PtrEnv {
            int length_errors = 0;
            std::string last_error;
            std::vector<std::uint32_t> realloc_caps;
        } penv{};

        WorkerPointerVectorHooks hooks{};
        hooks.on_length_error = [](const char* msg, void* ud) {
            auto* e = static_cast<PtrEnv*>(ud);
            ++e->length_errors;
            e->last_error = msg;
        };
        hooks.user_data = &penv;

        // Length error when size == 0x3fffffff and spare == 0.
        void** const fake_base = reinterpret_cast<void**>(0x1000u);
        WorkerOpaquePointerVector max_vec{
            fake_base,
            fake_base + kWorkerPointerVectorMaxCapacity,
            fake_base + kWorkerPointerVectorMaxCapacity,
        };
        assert(!ensure_worker_pointer_vector_spare(max_vec, hooks));
        assert(penv.length_errors == 1 && penv.last_error == kWorkerVectorTooLongMessage);

        // External and internal-alias appends across growth boundaries (cap 0 -> 1 -> 2 -> 3 -> 4 -> 6).
        WorkerOpaquePointerVector vec{};
        void* p0 = &dummy_a;
        void* p1 = &dummy_b;
        assert(append_worker_pointer_vector(vec, &p0, hooks)); // cap 1
        assert(vec.end - vec.begin == 1 && vec.capacity_end - vec.begin == 1 && vec.begin[0] == &dummy_a);
        assert(append_worker_pointer_vector(vec, &p1, hooks)); // cap 2
        assert(vec.end - vec.begin == 2 && vec.capacity_end - vec.begin == 2 && vec.begin[1] == &dummy_b);
        // Self-aliasing append from vec.begin[0] triggers growth (cap 2 -> 3) and must reload!
        assert(append_worker_pointer_vector(vec, &vec.begin[0], hooks));
        assert(vec.end - vec.begin == 3 && vec.capacity_end - vec.begin == 3);
        assert(vec.begin[0] == &dummy_a && vec.begin[1] == &dummy_b && vec.begin[2] == &dummy_a);
        // Self-aliasing append from vec.begin[1] triggers growth (cap 3 -> 4).
        assert(append_worker_pointer_vector(vec, &vec.begin[1], hooks));
        assert(vec.end - vec.begin == 4 && vec.capacity_end - vec.begin == 4);
        assert(vec.begin[3] == &dummy_b);
        // Growth from cap 4 -> 6 (1.5x).
        assert(append_worker_pointer_vector(vec, &vec.begin[2], hooks));
        assert(vec.end - vec.begin == 5 && vec.capacity_end - vec.begin == 6);
        assert(vec.begin[4] == &dummy_a);
        ::operator delete(vec.begin);
    }

    // C. reserve_worker_quad_vectors: exact order (u16_0, u16_2, u16_1, pairs) and guards.
    {
        struct QuadEnv {
            WorkerQuadVectors* quad = nullptr;
            std::vector<int> order;
            int length_errors = 0;
        } qenv{};

        WorkerQuadVectors quad{};
        qenv.quad = &quad;

        WorkerQuadVectorReserveHooks qhooks{};
        qhooks.reallocate_u16 = [](WorkerU16Vector* v, std::uint32_t cap, void* ud) {
            auto* e = static_cast<QuadEnv*>(ud);
            if (v == &e->quad->u16_0) {
                e->order.push_back(0);
            } else if (v == &e->quad->u16_1) {
                e->order.push_back(1);
            } else if (v == &e->quad->u16_2) {
                e->order.push_back(2);
            }
            v->begin = static_cast<std::uint16_t*>(::operator new(cap * sizeof(std::uint16_t)));
            v->end = v->begin;
            v->capacity_end = v->begin + cap;
            return true;
        };
        qhooks.on_length_error = [](const char*, void* ud) {
            ++static_cast<QuadEnv*>(ud)->length_errors;
        };
        qhooks.user_data = &qenv;

        assert(reserve_worker_quad_vectors(quad, 8u, qhooks));
        assert(qenv.order.size() == 3u && qenv.order[0] == 0 && qenv.order[1] == 2 &&
               qenv.order[2] == 1);
        assert(quad.pairs.begin != nullptr && quad.pairs.capacity_end - quad.pairs.begin == 8);

        // Requesting <= 8 skips all four vectors.
        qenv.order.clear();
        assert(reserve_worker_quad_vectors(quad, 8u, qhooks));
        assert(qenv.order.empty());

        // Exceeding 0x7fffffff triggers length error on u16_0 immediately.
        assert(!reserve_worker_quad_vectors(quad, kWorkerU16VectorMaxCapacity + 1u, qhooks));
        assert(qenv.length_errors == 1 && qenv.order.empty());

        // Exceeding 0x1fffffff (but <= 0x7fffffff) fails on pairs when u16 vectors already large enough.
        WorkerQuadVectors pair_guard_quad{};
        std::uint16_t* const fake_u16 = reinterpret_cast<std::uint16_t*>(0x2000u);
        pair_guard_quad.u16_0 = {fake_u16, fake_u16, fake_u16 + kWorkerPairVectorMaxCapacity + 2u};
        pair_guard_quad.u16_1 = {fake_u16, fake_u16, fake_u16 + kWorkerPairVectorMaxCapacity + 2u};
        pair_guard_quad.u16_2 = {fake_u16, fake_u16, fake_u16 + kWorkerPairVectorMaxCapacity + 2u};
        assert(!reserve_worker_quad_vectors(
            pair_guard_quad, kWorkerPairVectorMaxCapacity + 1u, qhooks));
        assert(qenv.length_errors == 2);

        ::operator delete(quad.u16_0.begin);
        ::operator delete(quad.u16_1.begin);
        ::operator delete(quad.u16_2.begin);
        ::operator delete(quad.pairs.begin);
    }
}

// 36. worker-resource-parameter-update (VA 0x4248E0, Decomp/native/worker_resource_parameter_update.S)
void test_update_worker_resource_parameter() {
    auto float_to_bits = [](float f) -> std::uint32_t {
        std::uint32_t bits = 0u;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    };

    WorkerState state{};
    (void)construct_worker_state(state);

    // Channel 3: set current values [slot 6] = 0.25f, [slot 7] = 0.75f, modes = 2.
    state.zero_words_a[6] = float_to_bits(0.25f);
    state.zero_words_a[7] = float_to_bits(0.75f);

    // sub_index == 2 updates both sub-channels 0 and 1 with target 0.5f, duration 2.0f -> rate = 0.5f.
    // slot 6: current 0.25 < target 0.5 -> +0.5f; slot 7: current 0.75 > target 0.5 -> -0.5f.
    update_worker_resource_parameter(state, 0.5f, 2.0f, 5u, 3, 2);
    assert(state.values[6] == 0.5f);
    assert(state.values[7] == -0.5f);
    assert(state.zero_words_b[6] == float_to_bits(0.5f));
    assert(state.zero_words_b[7] == float_to_bits(0.5f));
    assert(state.state_words[6] == 5u && state.state_words[7] == 5u);
    assert(state.flag_bytes[9] == 1u && state.flag_bytes[10] == 1u && state.flag_bytes[11] == 1u);

    // Unchanged path: current == target && mode == state_words -> flags stay 0, target bits & rate still written.
    state.flag_bytes[9] = 0u;
    state.flag_bytes[11] = 0u;
    state.zero_words_a[6] = float_to_bits(0.0f);
    update_worker_resource_parameter(state, -0.0f, 4.0f, 5u, 3, 0);
    assert(state.flag_bytes[9] == 0u && state.flag_bytes[11] == 0u);
    assert(state.zero_words_b[6] == float_to_bits(-0.0f)); // Sign bit written even when +0.0 == -0.0!
    assert(state.values[6] == 0.25f);

    // Mode change with equal value takes .Lchange and sets dirty flags.
    update_worker_resource_parameter(state, 0.0f, 4.0f, 9u, 3, 0);
    assert(state.state_words[6] == 9u);
    assert(state.flag_bytes[9] == 1u && state.flag_bytes[11] == 1u);
    assert(state.values[6] == 0.25f);

    // NaN current takes .Lchange (unordered != equal) and keeps positive rate (unordered not > target).
    state.flag_bytes[12] = 0u;
    state.flag_bytes[14] = 0u;
    state.zero_words_a[8] = 0x7fc00000u; // quiet NaN
    state.state_words[8] = 2u;
    update_worker_resource_parameter(state, 1.0f, 2.0f, 2u, 4, 0);
    assert(state.flag_bytes[12] == 1u && state.flag_bytes[14] == 1u);
    assert(state.values[8] == 0.5f);

    // INT32_MAX sub_index exits immediately without modifying state.
    const float prev = state.values[0];
    update_worker_resource_parameter(state, 9.0f, 1.0f, 7u, 0, std::numeric_limits<std::int32_t>::max());
    assert(state.values[0] == prev);
}

// 37. worker-view-initialize (VA 0x421E50, Decomp/native/worker_view_initialize.S)
void test_initialize_worker_view_owner() {
    struct Env {
        std::vector<std::string> log;
        WorkerViewParent parent{};
        Vb0Pair view_node{};
        std::size_t parent_alloc_bytes = 0u;
        std::size_t view_alloc_bytes = 0u;
        int limit_arg = 0;
        std::uint32_t mode_arg = 0u;
        std::uint32_t arg5 = 0u;
        std::vector<WorkerVb0Object*> attached;
        std::vector<WorkerVb0Object*> removed;
        bool fail_parent = false;
        bool fail_view = false;
    } env{};

    static const std::ptrdiff_t kParentVb[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(WorkerViewParent, owner)),
    };

    Vb0Pair old_parent{};
    old_parent.init(1u);
    Vb0Pair slot0{}, slot2{};
    slot0.init(5u);
    slot2.init(5u);

    WorkerViewBinding binding{};
    binding.resource = &old_parent.obj;
    binding.slots[0] = &slot0.obj;
    binding.slots[1] = nullptr;
    binding.slots[2] = &slot2.obj;
    binding.slots[3] = nullptr;

    WorkerViewInitializeHooks hooks{};
    hooks.default_name = "default_view";
    hooks.release_hooks.remove_slot = [](WorkerVb0Object* res, WorkerVb0Object* slot, void* ud) {
        auto* e = static_cast<Env*>(ud);
        (void)res;
        e->log.push_back("remove_slot");
        e->removed.push_back(slot);
    };
    hooks.release_hooks.release_hooks.release_owner = [](WorkerReleaseOwner*, int flags, void* ud) {
        assert(flags == 1);
        static_cast<Env*>(ud)->log.push_back("release_owner");
    };
    hooks.release_hooks.release_hooks.user_data = &env;
    hooks.release_hooks.user_data = &env;
    hooks.allocate_parent = [](std::size_t bytes, void* ud) -> void* {
        auto* e = static_cast<Env*>(ud);
        e->parent_alloc_bytes = bytes;
        e->log.push_back("alloc_parent");
        return e->fail_parent ? nullptr : static_cast<void*>(&e->parent);
    };
    hooks.construct_name_override = [](WorkerResourceNameHandle* h, const char* name, void* ud) {
        assert(std::strcmp(name, "default_view") == 0);
        h->index = 77;
        static_cast<Env*>(ud)->log.push_back("construct_name");
    };
    hooks.construct_parent = [](void* mem,
                                WorkerResourceNameHandle h,
                                std::int32_t limit,
                                std::uint32_t mode,
                                std::uint32_t a3,
                                std::uint32_t a4,
                                std::uint32_t a5,
                                void* ud) -> WorkerViewParent* {
        auto* e = static_cast<Env*>(ud);
        assert(h.index == 77 && a3 == 0u && a4 == 0u);
        e->limit_arg = limit;
        e->mode_arg = mode;
        e->arg5 = a5;
        e->log.push_back("construct_parent");
        auto* p = static_cast<WorkerViewParent*>(mem);
        *p = WorkerViewParent{};
        p->base.vbtable = kParentVb;
        p->owner.references = 0u;
        return p;
    };
    hooks.allocate_view = [](std::size_t bytes, void* ud) -> void* {
        auto* e = static_cast<Env*>(ud);
        e->view_alloc_bytes = bytes;
        e->log.push_back("alloc_view");
        return e->fail_view ? nullptr : static_cast<void*>(&e->view_node);
    };
    hooks.construct_view_override = [](void* mem, int init_vb, void* ud) -> WorkerVb0Object* {
        assert(init_vb == 1);
        static_cast<Env*>(ud)->log.push_back("construct_view");
        auto* pair = static_cast<Vb0Pair*>(mem);
        pair->init(0u);
        return &pair->obj;
    };
    hooks.attach_slot = [](WorkerVb0Object* parent, WorkerVb0Object* slot, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(parent == &e->parent.base);
        e->attached.push_back(slot);
        e->log.push_back("attach");
    };
    hooks.user_data = &env;

    initialize_worker_view_owner(binding, 1u, hooks);

    assert(env.parent_alloc_bytes == 0x1d4u);
    assert(env.view_alloc_bytes == 0xfcu);
    assert(env.limit_arg == 0x7fffffff && env.mode_arg == 4u && env.arg5 == 1u);
    assert(old_parent.owner.references == 0u);
    assert(binding.resource == &env.parent.base);
    assert(env.parent.owner.references == 1u);
    assert(env.parent.view == &env.view_node.obj);
    assert(env.view_node.owner.references == 1u);
    assert(env.parent.mode_180 == 4u && env.parent.flag_1c4 == 1u);
    assert(env.removed.size() == 2u && env.removed[0] == &slot0.obj && env.removed[1] == &slot2.obj);
    assert(env.attached.size() == 2u && env.attached[0] == &slot0.obj && env.attached[1] == &slot2.obj);

    // Null-view failure still sets mode/flag and attaches slots.
    env.attached.clear();
    env.fail_view = true;
    initialize_worker_view_owner(binding, 0u, hooks);
    assert(env.parent.view == nullptr && env.parent.mode_180 == 4u && env.parent.flag_1c4 == 0u);
    assert(env.attached.size() == 2u);

    // Null-parent failure releases old resource and returns cleanly with resource == nullptr.
    env.attached.clear();
    env.fail_parent = true;
    initialize_worker_view_owner(binding, 1u, hooks);
    assert(binding.resource == nullptr && env.attached.empty());
}

// 38. application-worker-construct, application-worker-initialize-singleton, application-worker-stop
//     (VAs 0x43F310, 0x5280B0, 0x491F50)
void test_application_worker_lifecycle() {
    // A. construct_application_worker_object + initialize_application_worker_singleton
    {
        struct Env {
            std::vector<std::string> log;
            std::vector<int> slot_ctors;
            std::vector<int> slot_dtors;
            WorkerEmbeddedManager manager{};
            std::vector<WorkerEmbedded*> registered;
            int throw_on_slot = -1;
            std::string assigned_name;
            std::uint32_t assigned_len = 0u;
            std::size_t singleton_alloc_bytes = 0u;
            bool fail_alloc = false;
        } env{};

        ApplicationWorkerConstructHooks chooks{};
        chooks.construct_slot = [](ApplicationWorkerSlot* s, void* ud) {
            auto* e = static_cast<Env*>(ud);
            const int idx = static_cast<int>(e->slot_ctors.size());
            if (idx == e->throw_on_slot) {
                throw 99;
            }
            e->slot_ctors.push_back(idx);
            s->bytes[0] = static_cast<std::uint8_t>(0xa0 + idx);
        };
        chooks.destroy_slot = [](ApplicationWorkerSlot* s, void* ud) {
            auto* e = static_cast<Env*>(ud);
            e->slot_dtors.push_back(static_cast<int>(s->bytes[0] - 0xa0));
        };
        chooks.assign_name = [](InlineNarrowText* target, const char* text, std::uint32_t len, void* ud) {
            auto* e = static_cast<Env*>(ud);
            e->log.push_back("assign_name");
            e->assigned_name.assign(text, len);
            e->assigned_len = len;
            std::memcpy(target->buffer, text, len);
            target->buffer[len] = 0u;
            target->length = len;
        };
        chooks.prepare_name = [](InlineNarrowText*, void* ud) {
            static_cast<Env*>(ud)->log.push_back("prepare_name");
        };
        chooks.initialize_resource = [](ApplicationWorkerObject*, InlineNarrowText*, void* ud) {
            static_cast<Env*>(ud)->log.push_back("init_resource");
        };
        chooks.initialize_resources = [](ApplicationWorkerObject*, void* ud) {
            static_cast<Env*>(ud)->log.push_back("init_resources");
        };
        chooks.embedded_hooks.get_manager = [](void* ud) {
            return &static_cast<Env*>(ud)->manager;
        };
        chooks.embedded_hooks.append_worker = [](WorkerEmbeddedVector*, WorkerEmbedded* w, void* ud) {
            auto* e = static_cast<Env*>(ud);
            e->log.push_back("append_embedded");
            e->registered.push_back(w);
        };
        chooks.embedded_hooks.user_data = &env;
        chooks.user_data = &env;

        ApplicationWorkerObject obj{};
        std::memset(reinterpret_cast<std::uint8_t*>(&obj), 0xcc, sizeof(obj));
        obj.untouched_13b = 0x5au;
        obj.embedded.untouched_62 = 0xbeefu;

        assert(construct_application_worker_object(obj, "track", chooks) == &obj);
        assert(obj.field_00 == 0u);
        assert(env.slot_ctors.size() == 4u && env.slot_dtors.empty());
        for (std::uint32_t w : obj.fields_54_6c) {
            assert(w == 0u);
        }
        assert(obj.name_70.capacity == 15u && obj.name_70.length == 5u &&
               std::strcmp(narrow_text_c_str(obj.name_70), "track") == 0);
        assert(obj.text_88.capacity == 15u && obj.text_88.length == 0u && obj.text_88.buffer[0] == 0u);
        assert(obj.text_88.buffer[1] == 0xccu); // Preserves trailing inline bytes.
        assert(obj.text_a0.capacity == 15u && obj.text_a0.length == 0u && obj.text_a0.buffer[0] == 0u);
        assert(obj.embedded.vtable == kWorkerEmbeddedVtable && obj.embedded.untouched_62 == 0xbeefu);
        assert(obj.vtable_128 == kApplicationWorkerSubVtable);
        assert(obj.field_12c == 0u && obj.field_130 == 0u && obj.field_134 == 0u);
        assert(obj.field_138 == 0u && obj.field_13a == 0u && obj.untouched_13b == 0x5au);
        assert(env.registered.size() == 1u && env.registered[0] == &obj.embedded);
        assert(env.assigned_name == "track" && env.assigned_len == 5u);
        assert(env.log.size() == 5u && env.log[0] == "append_embedded" &&
               env.log[1] == "assign_name" && env.log[2] == "prepare_name" &&
               env.log[3] == "init_resource" && env.log[4] == "init_resources");

        // Null name skips assign_name/prepare_name/init_resource, still runs init_resources.
        env.log.clear();
        env.slot_ctors.clear();
        assert(construct_application_worker_object(obj, nullptr, chooks) == &obj);
        assert(env.log.size() == 2u && env.log[0] == "append_embedded" &&
               env.log[1] == "init_resources");

        // Exception during slot 2 destroys slots 1 then 0 in reverse order.
        env.slot_ctors.clear();
        env.slot_dtors.clear();
        env.throw_on_slot = 2;
        bool threw = false;
        try {
            (void)construct_application_worker_object(obj, nullptr, chooks);
        } catch (int code) {
            threw = (code == 99);
        }
        assert(threw);
        assert(env.slot_dtors.size() == 2u && env.slot_dtors[0] == 1 && env.slot_dtors[1] == 0);

        // initialize_application_worker_singleton: allocation failure, lazy create, idempotent reuse.
        env.throw_on_slot = -1;
        env.log.clear();
        env.slot_ctors.clear();
        ApplicationWorkerObject* singleton = nullptr;
        ApplicationWorkerSingletonHooks shooks{};
        shooks.singleton_slot = &singleton;
        shooks.allocate = [](std::size_t bytes, void* ud) -> void* {
            auto* e = static_cast<Env*>(ud);
            e->singleton_alloc_bytes = bytes;
            return e->fail_alloc ? nullptr : ::operator new(bytes, std::nothrow);
        };
        shooks.construct_hooks = chooks;
        shooks.user_data = &env;

        env.fail_alloc = true;
        assert(initialize_application_worker_singleton("boot", shooks) == nullptr);
        assert(singleton == nullptr && env.singleton_alloc_bytes == 0x13cu);

        env.fail_alloc = false;
        ApplicationWorkerObject* created = initialize_application_worker_singleton("boot", shooks);
        assert(created != nullptr && created == singleton);
        assert(std::strcmp(narrow_text_c_str(created->name_70), "boot") == 0);

        env.singleton_alloc_bytes = 0u;
        assert(initialize_application_worker_singleton("ignored", shooks) == created);
        assert(env.singleton_alloc_bytes == 0u);
        ::operator delete(created);
    }

    // B. stop_application_worker: linked stop_cleanup + on_stopped + worker_request(opcode 6)
    {
        struct StopEnv {
            WorkerQueueContext* ctx = nullptr;
            WorkerThreadState* ts = nullptr;
            std::vector<std::string> log;
            std::uint32_t seen_event = 0u;
            std::uint32_t seen_thread = 0u;
            std::uint32_t seen_request_opcode = 0u;
        } senv{};

        WorkerQueueContext ctx{};
        ctx.event_c0 = 0x1111u;
        ctx.thread_handle = 0x2222u;
        ctx.stop_requested = 0u;

        WorkerThreadState ts{};
        ts.work_events[0] = 0x3333u;
        ts.completion_events[0] = 0x4444u;
        ts.completion_events[1] = 0x5555u;
        ts.selected = 0u;
        ts.shutting_down = 0u;

        senv.ctx = &ctx;
        senv.ts = &ts;

        ApplicationWorkerStopHooks shooks{};
        shooks.set_event = [](std::uint32_t h, void* ud) -> std::int32_t {
            auto* e = static_cast<StopEnv*>(ud);
            assert(e->ctx->stop_requested == 1u); // Set BEFORE SetEvent!
            e->seen_event = h;
            e->ctx->thread_handle = 0x2299u;      // Verify WaitForSingleObject reloads thread_handle.
            e->log.push_back("set_event");
            return 1;
        };
        shooks.wait_for_single_object = [](std::uint32_t h, std::uint32_t timeout, void* ud) -> std::uint32_t {
            auto* e = static_cast<StopEnv*>(ud);
            assert(timeout == kWaitInfinite);
            e->seen_thread = h;
            e->log.push_back("wait_thread");
            return 0u;
        };
        shooks.stop_cleanup_hooks.prepare = [](WorkerQueueContext*, void* ud) {
            static_cast<StopEnv*>(ud)->log.push_back("stop_cleanup");
        };
        shooks.stop_cleanup_hooks.user_data = &senv;
        shooks.on_stopped = [](WorkerQueueContext*, void* ud) {
            static_cast<StopEnv*>(ud)->log.push_back("on_stopped");
        };
        shooks.thread_state = &ts;
        shooks.request_hooks.wait_for_multiple_objects =
            [](std::uint32_t count, const std::uint32_t*, std::int32_t wait_all, std::uint32_t timeout, void* ud)
                -> std::uint32_t {
            assert(count == 2u && wait_all == 1 && timeout == kWaitInfinite);
            static_cast<StopEnv*>(ud)->log.push_back("req_wait_multi");
            return 0u;
        };
        shooks.request_hooks.set_event = [](std::uint32_t, void* ud) -> std::int32_t {
            auto* e = static_cast<StopEnv*>(ud);
            assert(e->ts->pending_request != nullptr);
            e->seen_request_opcode = *static_cast<const std::uint32_t*>(e->ts->pending_request);
            e->log.push_back("req_set_work");
            return 1;
        };
        shooks.request_hooks.user_data = &senv;
        shooks.user_data = &senv;

        stop_application_worker(ctx, shooks);

        assert(ctx.stop_requested == 1u);
        assert(senv.seen_event == 0x1111u);
        assert(senv.seen_thread == 0x2299u);
        assert(senv.seen_request_opcode == kWorkerStopRequestCode);
        assert(senv.log.size() == 6u);
        assert(senv.log[0] == "set_event");
        assert(senv.log[1] == "wait_thread");
        assert(senv.log[2] == "stop_cleanup");
        assert(senv.log[3] == "on_stopped");
        assert(senv.log[4] == "req_wait_multi");
        assert(senv.log[5] == "req_set_work");
    }
}

void test_worker_frame_step() {
    // 1. Active/disabled flag (+0xd1 != 0) returns 1 immediately without side effects.
    {
        WorkerQueueContext ctx{};
        ctx.active = 1u;
        ctx.flags_0c = 0x08u;
        std::uint8_t global_flag = 0x7fu;
        int qpc_calls = 0;
        WorkerFrameStepHooks hooks{};
        hooks.query_performance_counter = [](std::int64_t* out, void* ud) {
            ++(*static_cast<int*>(ud));
            *out = 100;
        };
        hooks.global_flag = &global_flag;
        hooks.user_data = &qpc_calls;
        assert(worker_frame_step(ctx, hooks) == 1u);
        assert(qpc_calls == 0);
        assert(global_flag == 0x7fu);
        assert(ctx.frame_state_90 == 0u);
    }

    // 2. Active path with linked collect_slot (returns 0 -> clamped to 1) & linked flush_slot.
    {
        WorkerQueueContext ctx{};
        ctx.active = 0u;
        ctx.flags_0c = 0x08u; // bit 3 set -> global_flag = 1
        ctx.last_counter_ms_98 = 950u;
        ctx.current_slot = &ctx.slots[0];
        ctx.slot_index = 0u;

        WorkerThreadState state{};
        state.shutting_down = 1u; // skip waits inside collect_slot
        state.results[0] = 0u;    // triggers 0 -> 1 substitution

        WorkerClock clock{};
        std::uint8_t global_flag = 0u;

        struct StepEnv {
            std::int64_t ticks[3] = {1000000, 1020000, 1070000}; // freq=1000 -> 1000, 1020, 1070
            int tick_idx = 0;
            int update_calls = 0;
            std::uint32_t update_arg = 99u;
        } env{};

        WorkerFrameStepHooks hooks{};
        hooks.frequency = 1000.0;
        hooks.query_performance_counter = [](std::int64_t* out, void* ud) {
            auto* e = static_cast<StepEnv*>(ud);
            *out = e->ticks[e->tick_idx++];
        };
        hooks.update_worker = [](WorkerQueueContext*, std::uint32_t arg, void* ud) {
            auto* e = static_cast<StepEnv*>(ud);
            ++e->update_calls;
            e->update_arg = arg;
        };
        hooks.global_flag = &global_flag;
        hooks.thread_state = &state;
        hooks.clock = &clock;
        hooks.user_data = &env;

        const std::uint32_t res = worker_frame_step(ctx, hooks);
        assert(res == 1u);
        assert(ctx.frame_result_24 == 1u);
        assert(env.tick_idx == 3);
        assert(env.update_calls == 1);
        assert(env.update_arg == 0u);
        // delta_ms = 1070 - 950 - 1020 + 1000 = 100 -> 100.0f / 1000.0f = 0.1f
        assert(ctx.last_counter_ms_98 == 1070u);
        assert(std::fabs(ctx.frame_delta_seconds_9c - 0.1f) < 1e-6f);
        assert(ctx.frame_state_90 == kWorkerFrameStepDoneState);
        assert(global_flag == 1u);
        assert(ctx.flush_count == 1u);
    }

    // 3. Nonzero collect return preserved, bit 3 clear -> global_flag = 0.
    {
        WorkerQueueContext ctx{};
        ctx.flags_0c = 0x17u; // bit 3 is 0
        ctx.last_counter_ms_98 = 500u;
        std::uint8_t global_flag = 1u;

        struct StepEnv2 {
            std::int64_t ticks[3] = {500, 500, 750};
            int idx = 0;
            int flush_calls = 0;
        } env{};

        WorkerFrameStepHooks hooks{};
        hooks.frequency = 1.0;
        hooks.query_performance_counter = [](std::int64_t* out, void* ud) {
            auto* e = static_cast<StepEnv2*>(ud);
            *out = e->ticks[e->idx++];
        };
        hooks.collect_override = [](WorkerQueueContext*, void*) -> std::uint32_t { return 7u; };
        hooks.flush_override = [](WorkerQueueContext*, std::uint8_t flag, void* ud) {
            assert(flag == 0u);
            ++static_cast<StepEnv2*>(ud)->flush_calls;
        };
        hooks.global_flag = &global_flag;
        hooks.user_data = &env;

        assert(worker_frame_step(ctx, hooks) == 7u);
        assert(ctx.frame_result_24 == 7u);
        assert(std::fabs(ctx.frame_delta_seconds_9c - 0.25f) < 1e-6f);
        assert(global_flag == 0u);
        assert(env.flush_calls == 1);
    }
}

void test_process_worker_queue() {
    // 1. Index 0 short-circuit via check_skip_index0 before bucket allocation.
    {
        WorkerQueueContext ctx{};
        WorkerQueueBucket* buckets = nullptr;
        std::uint8_t gflag = 1u;
        int alloc_calls = 0;

        WorkerQueueProcessHooks hooks{};
        hooks.context = &ctx;
        hooks.buckets_slot = &buckets;
        hooks.global_flag = &gflag;
        hooks.check_skip_index0 = [](WorkerQueueContext*, void*) -> std::uint8_t { return 1u; };
        hooks.allocate_buckets = [](void* ud) -> WorkerQueueBucket* {
            ++(*static_cast<int*>(ud));
            return new WorkerQueueBucket[3]{};
        };
        hooks.user_data = &alloc_calls;

        process_worker_queue(0u, hooks);
        assert(alloc_calls == 0);
        assert(buckets == nullptr);
    }

    // 2. Lazy allocation, disabled clear path (global_flag == 0), then enabled linked dispatch.
    {
        WorkerQueueContext ctx{};
        char ring_buf[256]{};
        ctx.text_buffers[0].data = ring_buf;
        ctx.text_buffers[0].used = 0u;
        ctx.record_index = 0u;

        std::vector<WorkerQueueRecord> dispatched_vec;
        WorkerDispatchHooks dhooks{};
        dhooks.append_queue_record = [](WorkerQueueRecordVector*,
                                        const WorkerQueueRecord* rec,
                                        void* ud) {
            static_cast<std::vector<WorkerQueueRecord>*>(ud)->push_back(*rec);
        };
        dhooks.user_data = &dispatched_vec;

        WorkerQueueBucket* buckets = nullptr;
        std::uint8_t gflag = 0u;
        int freed_heap_count = 0;

        WorkerQueueProcessHooks hooks{};
        hooks.context = &ctx;
        hooks.buckets_slot = &buckets;
        hooks.global_flag = &gflag;
        hooks.deallocate_text = [](void* p, void* ud) {
            ++(*static_cast<int*>(ud));
            ::operator delete(p);
        };
        hooks.dispatch_hooks = dhooks;
        hooks.user_data = &freed_heap_count;

        // First call lazily allocates 3 buckets on index 1.
        process_worker_queue(1u, hooks);
        assert(buckets != nullptr);

        // Populate bucket 1 with 1 inline entry + 1 heap entry, run disabled -> clears without dispatch.
        WorkerQueuedRecord40 storage[2]{};
        std::memcpy(storage[0].text.buffer, "inline", 7u);
        storage[0].text.length = 6u;
        storage[0].text.capacity = 15u;
        storage[0].first_20 = 11u;
        storage[0].second_1c = 22u;

        char* heap_str1 = static_cast<char*>(::operator new(32u));
        std::memcpy(heap_str1, "heap_disabled_entry", 20u);
        std::memcpy(storage[1].text.buffer, &heap_str1, sizeof(heap_str1));
        storage[1].text.length = 19u;
        storage[1].text.capacity = 31u;
        storage[1].first_20 = 33u;
        storage[1].second_1c = 44u;

        buckets[1].counter_04 = 9u;
        buckets[1].counter_08 = 10u;
        buckets[1].begin = storage;
        buckets[1].end = storage + 2;
        buckets[1].capacity_end = storage + 2;

        gflag = 0u;
        process_worker_queue(1u, hooks);
        assert(buckets[1].enabled == 0u);
        assert(buckets[1].counter_04 == 0u);
        assert(buckets[1].counter_08 == 0u);
        assert(buckets[1].end == buckets[1].begin);
        assert(freed_heap_count == 1);
        assert(storage[1].text.capacity == 15u);
        assert(storage[1].text.length == 0u);
        assert(dispatched_vec.empty());

        // Now populate bucket 2 with inline + heap entries and run enabled -> linked dispatch_queue_record.
        WorkerQueuedRecord40 storage2[2]{};
        std::memcpy(storage2[0].text.buffer, "short", 6u);
        storage2[0].text.length = 5u;
        storage2[0].text.capacity = 15u;
        storage2[0].first_20 = 101u;
        storage2[0].second_1c = 202u;

        char* heap_str2 = static_cast<char*>(::operator new(32u));
        std::memcpy(heap_str2, "long_heap_queued_text", 22u);
        std::memcpy(storage2[1].text.buffer, &heap_str2, sizeof(heap_str2));
        storage2[1].text.length = 21u;
        storage2[1].text.capacity = 31u;
        storage2[1].first_20 = 303u;
        storage2[1].second_1c = 404u;

        buckets[2].counter_04 = 5u;
        buckets[2].counter_08 = 6u;
        buckets[2].begin = storage2;
        buckets[2].end = storage2 + 2;
        buckets[2].capacity_end = storage2 + 2;

        gflag = 1u;
        process_worker_queue(2u, hooks);
        assert(buckets[2].enabled == 1u);
        assert(buckets[2].counter_04 == 0u);
        assert(buckets[2].counter_08 == 0u);
        assert(buckets[2].end == buckets[2].begin);
        assert(freed_heap_count == 2);
        assert(storage2[1].text.capacity == 15u);
        assert(dispatched_vec.size() == 2u);
        assert(dispatched_vec[0].first == 101u);
        assert(dispatched_vec[0].second == 202u);
        assert(std::strcmp(dispatched_vec[0].text, "short") == 0);
        assert(dispatched_vec[1].first == 303u);
        assert(dispatched_vec[1].second == 404u);
        assert(std::strcmp(dispatched_vec[1].text, "long_heap_queued_text") == 0);

        delete[] buckets;
    }
}

void test_create_secondary_worker_thread() {
    struct SecEnv {
        std::uint32_t seen_spin = 0u;
        int event_calls = 0;
        std::uint32_t seen_entry = 0u;
        std::uint32_t inject_priority = 0u;
        std::uint32_t return_handle = 0x5555u;
        int prio_calls = 0;
        int seen_win32_prio = 99;
    };

    auto run_case = [](std::uint32_t prio, std::uint32_t handle, int expected_calls,
                       int expected_win32_prio) {
        SecondaryWorkerThread worker{};
        worker.field_38 = 123u;
        worker.flag_104c = 9u;
        SecEnv env{};
        env.inject_priority = prio;
        env.return_handle = handle;

        SecondaryWorkerThreadHooks hooks{};
        hooks.initialize_critical_section_and_spin_count = [](void*, std::uint32_t spin,
                                                              void* ud) -> int {
            static_cast<SecEnv*>(ud)->seen_spin = spin;
            return 1;
        };
        hooks.create_event = [](void*, int manual, int initial, const char* name,
                                void* ud) -> std::uint32_t {
            assert(manual == 0);
            assert(initial == 0);
            assert(name == nullptr);
            auto* e = static_cast<SecEnv*>(ud);
            return 0x100u + static_cast<std::uint32_t>(++e->event_calls);
        };
        hooks.begin_thread = [](void*, std::uint32_t stack, std::uint32_t entry,
                                SecondaryWorkerThread* w, std::uint32_t flags,
                                std::uint32_t* out_tid, void* ud) -> std::uint32_t {
            assert(stack == 0u);
            assert(flags == 0u);
            auto* e = static_cast<SecEnv*>(ud);
            e->seen_entry = entry;
            w->priority = e->inject_priority;
            *out_tid = 0x999u;
            return e->return_handle;
        };
        hooks.set_thread_priority = [](std::uint32_t h, int p, void* ud) -> int {
            auto* e = static_cast<SecEnv*>(ud);
            assert(h == e->return_handle);
            ++e->prio_calls;
            e->seen_win32_prio = p;
            return 1;
        };
        hooks.user_data = &env;

        SecondaryWorkerThread* ret = create_secondary_worker_thread(worker, hooks);
        assert(ret == &worker);
        assert(worker.vtable_address == kSecondaryWorkerThreadVtable);
        assert(env.seen_spin == kSecondaryWorkerSpinCount);
        assert(env.event_calls == 2);
        assert(worker.event_28 == 0x101u);
        assert(worker.event_2c == 0x102u);
        assert(worker.field_30 == 0xffffffffu);
        assert(worker.field_34 == 0xffffffffu);
        assert(worker.field_38 == 0u);
        assert(worker.flag_104c == 0u);
        assert(worker.flag_104d == 0u);
        assert(env.seen_entry == 0x0048dc50u);
        assert(worker.thread_id == 0x999u);
        assert(worker.thread_handle == handle);
        assert(env.prio_calls == expected_calls);
        if (expected_calls > 0) {
            assert(env.seen_win32_prio == expected_win32_prio);
        }
    };

    run_case(0u, 0x5555u, 1, -1);
    run_case(1u, 0x5555u, 1, 0);
    run_case(2u, 0x5555u, 1, 1);
    run_case(77u, 0x5555u, 1, 0);
    run_case(0u, kInvalidThreadHandle, 0, 0);
}

void test_show_worker_wide_service_error() {
    struct WideEnv {
        void* service_token = reinterpret_cast<void*>(0x1234u);
        const char16_t* raw_title = nullptr;
        std::uint32_t seen_service_flag = 0u;
        std::u16string seen_text;
        std::u16string seen_caption;
        std::uint32_t seen_mb_flags = 0u;
        int dealloc_calls = 0;
    };

    // 1. Short inline message + short inline caption (< 8 chars -> no heap delete).
    {
        WorkerWideText msg{};
        const char16_t kMsg[] = u"Fail";
        std::memcpy(msg.inline_buf, kMsg, sizeof(kMsg));
        msg.length = 4u;
        msg.capacity = 7u;

        WideEnv env{};
        env.raw_title = u"Err";
        WorkerWideServiceErrorHooks hooks{};
        hooks.get_service = [](void* ud) { return static_cast<WideEnv*>(ud)->service_token; };
        hooks.get_service_title = [](void* svc, std::uint32_t flag, void* ud) {
            auto* e = static_cast<WideEnv*>(ud);
            assert(svc == e->service_token);
            e->seen_service_flag = flag;
            return e->raw_title;
        };
        hooks.message_box_w = [](void* hwnd, const char16_t* text, const char16_t* cap,
                                 std::uint32_t flags, void* ud) -> int {
            assert(hwnd == nullptr);
            auto* e = static_cast<WideEnv*>(ud);
            e->seen_text = text;
            e->seen_caption = cap;
            e->seen_mb_flags = flags;
            return 1;
        };
        hooks.deallocate_wide = [](void* ptr, void* ud) {
            ++static_cast<WideEnv*>(ud)->dealloc_calls;
            delete[] static_cast<char16_t*>(ptr);
        };
        hooks.user_data = &env;

        show_worker_wide_service_error(msg, hooks);
        assert(env.seen_service_flag == 1u);
        assert(env.seen_text == u"Fail");
        assert(env.seen_caption == u"Err");
        assert(env.seen_mb_flags == kMessageBoxIconError);
        assert(env.dealloc_calls == 0);
    }

    // 2. Heap message + long heap caption (>= 8 chars -> frees caption buffer).
    {
        char16_t heap_msg[] = u"LongHeapMessageText";
        WorkerWideText msg{};
        msg.heap_buf = heap_msg;
        msg.length = 19u;
        msg.capacity = 19u;

        WideEnv env{};
        env.raw_title = u"RiffRacerServiceError";
        WorkerWideServiceErrorHooks hooks{};
        hooks.get_service = [](void* ud) { return static_cast<WideEnv*>(ud)->service_token; };
        hooks.get_service_title = [](void*, std::uint32_t, void* ud) {
            return static_cast<WideEnv*>(ud)->raw_title;
        };
        hooks.message_box_w = [](void*, const char16_t* text, const char16_t* cap,
                                 std::uint32_t flags, void* ud) -> int {
            auto* e = static_cast<WideEnv*>(ud);
            e->seen_text = text;
            e->seen_caption = cap;
            e->seen_mb_flags = flags;
            return 1;
        };
        hooks.deallocate_wide = [](void* ptr, void* ud) {
            ++static_cast<WideEnv*>(ud)->dealloc_calls;
            delete[] static_cast<char16_t*>(ptr);
        };
        hooks.user_data = &env;

        show_worker_wide_service_error(msg, hooks);
        assert(env.seen_text == u"LongHeapMessageText");
        assert(env.seen_caption == u"RiffRacerServiceError");
        assert(env.seen_mb_flags == kMessageBoxIconError);
        assert(env.dealloc_calls == 1);
    }
}

void test_append_opaque_record12() {
    OpaqueRecord12Vector vec{};
    const OpaqueRecord12 r0{{0x11111111u, 0x22222222u, 0x33333333u}};
    const OpaqueRecord12 r1{{0x44444444u, 0x55555555u, 0x66666666u}};

    // 1. External append onto empty vector -> grows to capacity 1.
    assert(append_opaque_record12(vec, &r0));
    assert(vec.begin != nullptr);
    assert(vec.end - vec.begin == 12);
    assert(vec.capacity_end - vec.begin == 12);

    // 2. Aliased append (value points to element 0 inside vector) while full -> reallocates safely!
    const OpaqueRecord12* alias0 = reinterpret_cast<const OpaqueRecord12*>(vec.begin);
    std::uint8_t* old_begin = vec.begin;
    assert(append_opaque_record12(vec, alias0));
    assert(vec.begin != old_begin);
    assert(vec.end - vec.begin == 24);
    const auto* elems = reinterpret_cast<const OpaqueRecord12*>(vec.begin);
    assert(elems[0].words[0] == 0x11111111u && elems[0].words[2] == 0x33333333u);
    assert(elems[1].words[0] == 0x11111111u && elems[1].words[2] == 0x33333333u);

    // 3. External append with another reallocation and verify failure propagation.
    assert(append_opaque_record12(vec, &r1));
    assert(vec.end - vec.begin == 36);
    elems = reinterpret_cast<const OpaqueRecord12*>(vec.begin);
    assert(elems[2].words[0] == 0x44444444u && elems[2].words[1] == 0x55555555u &&
           elems[2].words[2] == 0x66666666u);

    // Force failure on next growth when full.
    vec.capacity_end = vec.end;
    int bad_alloc_calls = 0;
    OpaqueRecord12VectorHooks fail_hooks{};
    fail_hooks.allocate = [](std::uint32_t, void*) -> void* { return nullptr; };
    fail_hooks.on_bad_alloc = [](void* ud) { ++(*static_cast<int*>(ud)); };
    fail_hooks.user_data = &bad_alloc_calls;
    assert(!append_opaque_record12(vec, &r0, fail_hooks));
    assert(bad_alloc_calls == 1);

    ::operator delete(vec.begin);
}

void test_record68_reallocate_and_request_buffers_ensure() {
    // 1. reallocate_request_record68_vector: overflow, alloc failure, normal copy, capacity 0.
    {
        RequestRecord68Vector vec{};
        int bad_allocs = 0;
        RequestRecord68VectorHooks hooks{};
        hooks.on_bad_alloc = [](void* ud) { ++(*static_cast<int*>(ud)); };
        hooks.user_data = &bad_allocs;

        assert(!reallocate_request_record68_vector(vec, kRequestRecord68MaxCapacity + 1u, hooks));
        assert(bad_allocs == 1);

        assert(reallocate_request_record68_vector(vec, 2u, hooks));
        assert(vec.begin != nullptr);
        assert(vec.capacity_end - vec.begin == 2 * 68);
        assert(vec.end == vec.begin);

        // Populate 2 records and grow to 4.
        for (std::size_t i = 0u; i < 68u; ++i) {
            vec.begin[i] = static_cast<std::uint8_t>(i + 1u);
            vec.begin[68u + i] = static_cast<std::uint8_t>(0xf0u - i);
        }
        vec.end = vec.begin + 2 * 68;

        assert(reallocate_request_record68_vector(vec, 4u, hooks));
        assert(vec.end - vec.begin == 2 * 68);
        assert(vec.capacity_end - vec.begin == 4 * 68);
        for (std::size_t i = 0u; i < 68u; ++i) {
            assert(vec.begin[i] == static_cast<std::uint8_t>(i + 1u));
            assert(vec.begin[68u + i] == static_cast<std::uint8_t>(0xf0u - i));
        }

        // Capacity 0 frees and clears.
        vec.end = vec.begin;
        assert(reallocate_request_record68_vector(vec, 0u, hooks));
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    }

    // 2. ensure_request_buffers_capacity: exact order & skip when already sufficient.
    {
        RequestBufferSet buffers{};
        assert(ensure_request_buffers_capacity(buffers));
        assert(static_cast<std::size_t>(buffers.records68_0c.capacity_end -
                                        buffers.records68_0c.begin) ==
               kRequestBufferMinRecord68 * sizeof(RequestRecord68));
        assert(static_cast<std::size_t>(buffers.secondary_u32_18.capacity_end -
                                        buffers.secondary_u32_18.begin) ==
               kRequestBufferMinSecondaryU32);
        assert(static_cast<std::size_t>(buffers.primary_u32_00.capacity_end -
                                        buffers.primary_u32_00.begin) ==
               kRequestBufferMinPrimaryU32);

        // Second call must skip all reallocations.
        int realloc_calls = 0;
        RequestBufferEnsureHooks check_hooks{};
        check_hooks.reallocate_record68_override = [](RequestRecord68Vector*, std::uint32_t,
                                                      void* ud) -> bool {
            ++(*static_cast<int*>(ud));
            return true;
        };
        check_hooks.reallocate_u32 = [](RequestU32Vector*, std::uint32_t, void* ud) -> bool {
            ++(*static_cast<int*>(ud));
            return true;
        };
        check_hooks.user_data = &realloc_calls;
        assert(ensure_request_buffers_capacity(buffers, check_hooks));
        assert(realloc_calls == 0);

        ::operator delete(buffers.records68_0c.begin);
        ::operator delete(buffers.secondary_u32_18.begin);
        ::operator delete(buffers.primary_u32_00.begin);
    }
}

void test_prepare_and_resize_request_resources() {
    // 1. count <= 0 returns true without side effects; count > max triggers length_error.
    {
        RequestResourcePool pool{};
        pool.dirty_flag_44 = 1u;
        assert(prepare_request_resources(pool, 0));
        assert(prepare_request_resources(pool, -5));
        assert(pool.dirty_flag_44 == 1u);
        assert(pool.entries_0c.begin == nullptr);

        int len_errors = 0;
        RequestResourcePrepareHooks lhooks{};
        lhooks.on_length_error = [](const char* msg, void* ud) {
            assert(std::strcmp(msg, "vector<T> too long") == 0);
            ++(*static_cast<int*>(ud));
        };
        lhooks.user_data = &len_errors;
        assert(!prepare_request_resources(
            pool, static_cast<std::int32_t>(kRequestTextureEntryMaxCapacity + 1u), lhooks));
        assert(len_errors == 1);
    }

    // 2. Normal prepare (with 1 failing texture skipped) + resize (normal, fallback, retry).
    {
        RequestResourcePool pool{};
        pool.texture_scale_40 = 0.5f;
        pool.dirty_flag_44 = 1u;

        struct TexEnv {
            int create_attempt = 0;
            std::vector<std::uint32_t> created_sizes;
            std::vector<void*> released;
            int fail_next_create = 0;
        } env{};

        RequestResourcePrepareHooks phooks{};
        phooks.device = reinterpret_cast<void*>(0xd3d9u);
        phooks.base_texture_size_a06800 = 512.0f;
        phooks.create_texture = [](void* dev, std::uint32_t w, std::uint32_t h,
                                   std::uint32_t levels, std::uint32_t usage, std::uint32_t fmt,
                                   std::uint32_t mem_pool, void** out_tex, void* shared,
                                   void* ud) -> std::int32_t {
            assert(dev == reinterpret_cast<void*>(0xd3d9u));
            assert(w == h);
            assert(levels == 1u);
            assert(usage == kRequestTextureUsageRenderTarget);
            assert(fmt == kRequestTextureFormatA8R8G8B8);
            assert(mem_pool == kRequestTexturePoolDefault);
            assert(shared == nullptr);
            auto* e = static_cast<TexEnv*>(ud);
            ++e->create_attempt;
            e->created_sizes.push_back(w);
            if (e->create_attempt == 2) {
                return -1; // skip slot 2 in prepare
            }
            *out_tex = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1000u + e->create_attempt));
            return 0;
        };
        phooks.user_data = &env;

        assert(prepare_request_resources(pool, 3, phooks));
        assert(pool.dirty_flag_44 == 0u);
        assert(pool.entries_0c.end - pool.entries_0c.begin == 2); // 2 succeeded, 1 failed
        assert(pool.entries_0c.begin[0].texture == reinterpret_cast<void*>(0x1001u));
        assert(pool.entries_0c.begin[0].field_10 == 0xffffffffu);
        assert(pool.entries_0c.begin[1].texture == reinterpret_cast<void*>(0x1003u));
        assert(env.created_sizes.size() == 3u && env.created_sizes[0] == 256u);

        // Resize normal success (0.5 -> 1.0 -> size 512).
        env.created_sizes.clear();
        env.released.clear();
        RequestResourceResizeHooks rhooks{};
        rhooks.device = reinterpret_cast<void*>(0xd3d9u);
        rhooks.base_texture_size_a06800 = 512.0f;
        rhooks.release_texture = [](void* tex, void* ud) {
            static_cast<TexEnv*>(ud)->released.push_back(tex);
        };
        rhooks.create_texture = [](void*, std::uint32_t w, std::uint32_t h, std::uint32_t,
                                   std::uint32_t, std::uint32_t, std::uint32_t, void** out_tex,
                                   void*, void* ud) -> std::int32_t {
            assert(w == h);
            auto* e = static_cast<TexEnv*>(ud);
            e->created_sizes.push_back(w);
            if (e->fail_next_create > 0) {
                --e->fail_next_create;
                return -1;
            }
            ++e->create_attempt;
            *out_tex = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x2000u + e->create_attempt));
            return 0;
        };
        rhooks.user_data = &env;

        assert(resize_request_resources(pool, 1.0f, 1u, rhooks) == 1u);
        assert(pool.texture_scale_40 == 1.0f);
        assert(env.released.size() == 2u);
        assert(env.created_sizes.size() == 2u && env.created_sizes[0] == 512u);

        // Resize failure with allow_fallback == 1 -> falls back to 1.0f and returns 0.
        env.created_sizes.clear();
        env.fail_next_create = 1;
        assert(resize_request_resources(pool, 2.0f, 1u, rhooks) == 0u);
        assert(pool.texture_scale_40 == 1.0f);
        assert(env.created_sizes.size() == 3u); // 1 failed at 1024 + 2 fallback at 512
        assert(env.created_sizes[0] == 1024u);
        assert(env.created_sizes[1] == 512u && env.created_sizes[2] == 512u);

        // Resize transient failure with allow_fallback == 0 -> retries same slot until success.
        env.created_sizes.clear();
        env.fail_next_create = 2;
        assert(resize_request_resources(pool, 0.25f, 0u, rhooks) == 1u);
        assert(pool.texture_scale_40 == 0.25f);
        assert(env.created_sizes.size() == 4u); // 2 retries + 2 successes at 128
        for (std::uint32_t sz : env.created_sizes) {
            assert(sz == 128u);
        }

        delete[] pool.entries_0c.begin;
        ::operator delete(pool.records40_18.begin);
        ::operator delete(pool.words_24.begin);
        ::operator delete(pool.records40_30.begin);
    }
}

void test_cleanup_and_dispatch_worker_request() {
    // 1. cleanup_request_aux_targets exact order (+0x440, +0x43c, +0x448, +0x444).
    {
        RequestDispatchState st{};
        st.aux_a_texture_43c = reinterpret_cast<void*>(0x43cu);
        st.aux_a_surface_440 = reinterpret_cast<void*>(0x440u);
        st.aux_b_texture_444 = reinterpret_cast<void*>(0x444u);
        st.aux_b_surface_448 = reinterpret_cast<void*>(0x448u);

        std::vector<void*> order;
        RequestCleanupHooks chooks{};
        chooks.release_com = [](void* r, void* ud) {
            static_cast<std::vector<void*>*>(ud)->push_back(r);
        };
        chooks.user_data = &order;

        assert(cleanup_request_aux_targets(st, chooks) == 1u);
        assert(order.size() == 4u);
        assert(order[0] == reinterpret_cast<void*>(0x440u));
        assert(order[1] == reinterpret_cast<void*>(0x43cu));
        assert(order[2] == reinterpret_cast<void*>(0x448u));
        assert(order[3] == reinterpret_cast<void*>(0x444u));
        assert(st.aux_a_surface_440 == nullptr && st.aux_a_texture_43c == nullptr);
        assert(st.aux_b_surface_448 == nullptr && st.aux_b_texture_444 == nullptr);
    }

    // 2. dispatch_worker_request: invalid opcode, cases 0..7.
    {
        RequestDispatchState st{};
        st.width_1b8 = 1280u;
        st.height_1bc = 720u;
        st.max_anisotropy_ec = 8u;

        WorkerRequestPayload bad{};
        bad.opcode = 8u;
        assert(dispatch_worker_request(st, bad) == 0u);

        // Case 0: aux_b forces aux_a = 1; aux_a failure with effect_enabled=0 returns 0,
        // and with effect_enabled=1 calls effect target and returns 1!
        struct DispEnv {
            int init_5367c0 = 0;
            int init_52f560 = 0;
            int init_540a00 = 0;
            int aux_a_calls = 0;
            int aux_b_calls = 0;
            int effect_calls = 0;
            std::uint8_t aux_a_ret = 0u;
            std::vector<std::uint32_t> sampler_stages;
            float seen_case5_scale = -1.0f;
            std::uint8_t seen_case5_fallback = 0u;
            std::vector<std::string> case1_log;
        } env{};

        RequestResourcePool pool{};
        RequestBufferSet buffers{};
        RequestDispatchHooks hooks{};
        hooks.resource_pool = &pool;
        hooks.buffer_set = &buffers;
        hooks.init_subsystem_5367c0 = [](std::uint32_t w, std::uint32_t h, std::uint8_t a16,
                                         RequestDispatchState*, std::uint8_t, std::uint8_t,
                                         std::uint8_t, std::uint32_t, std::uint32_t, void* ud) {
            assert(w == 1280u && h == 720u && a16 == 3u);
            ++static_cast<DispEnv*>(ud)->init_5367c0;
        };
        hooks.init_subsystem_52f560 = [](void* ud) { ++static_cast<DispEnv*>(ud)->init_52f560; };
        hooks.init_subsystem_540a00 = [](std::uint32_t a10, void* ud) {
            assert(a10 == 42u);
            ++static_cast<DispEnv*>(ud)->init_540a00;
        };
        hooks.create_aux_target_a = [](RequestDispatchState*, void* ud) -> std::uint8_t {
            auto* e = static_cast<DispEnv*>(ud);
            ++e->aux_a_calls;
            return e->aux_a_ret;
        };
        hooks.create_aux_target_b = [](RequestDispatchState*, void* ud) -> std::uint8_t {
            ++static_cast<DispEnv*>(ud)->aux_b_calls;
            return 1u;
        };
        hooks.create_effect_target = [](RequestDispatchState*, void* ud) -> std::uint8_t {
            ++static_cast<DispEnv*>(ud)->effect_calls;
            return 1u;
        };
        hooks.user_data = &env;

        WorkerRequestPayload p0{};
        p0.opcode = 0u;
        p0.flag_08 = 1u;
        p0.resource_count_0c = 0; // skip D3D texture create
        p0.arg_10 = 42u;
        p0.arg_16 = 3u;
        p0.arg_19 = 0u; // aux_a requested 0
        p0.arg_1a = 1u; // aux_b requested 1 -> forces aux_a = 1
        p0.arg_1b = 1u;
        st.counter_4cc = 99u;
        st.effect_enabled_a74 = 0u;
        env.aux_a_ret = 0u;

        assert(dispatch_worker_request(st, p0, hooks) == 0u);
        assert(st.aux_a_enabled_a5e == 1u && st.aux_b_enabled_a5f == 1u);
        assert(st.counter_4cc == 0u);
        assert(env.aux_a_calls == 1 && env.aux_b_calls == 0 && env.effect_calls == 0);
        // Verify linked ensure_request_buffers_capacity populated buffers!
        assert(buffers.records68_0c.begin != nullptr);

        // Repeat with effect_enabled_a74 = 1 -> returns 1 even though aux_a returned 0.
        st.effect_enabled_a74 = 1u;
        assert(dispatch_worker_request(st, p0, hooks) == 1u);
        assert(env.effect_calls == 1);

        // Case 1: conditional subsystem cleanups + linked cleanup_request_aux_targets.
        st.aux_a_surface_440 = reinterpret_cast<void*>(0xaa0u);
        hooks.release_buffers_509c50 = [](RequestBufferSet*, void* ud) {
            static_cast<DispEnv*>(ud)->case1_log.push_back("509c50");
        };
        hooks.cleanup_subsystem_540bc0 = [](void* ud) {
            static_cast<DispEnv*>(ud)->case1_log.push_back("540bc0");
        };
        hooks.cleanup_subsystem_528e40 = [](RequestResourcePool*, void* ud) {
            static_cast<DispEnv*>(ud)->case1_log.push_back("528e40");
        };
        hooks.cleanup_subsystem_52f5b0 = [](void* ud) {
            static_cast<DispEnv*>(ud)->case1_log.push_back("52f5b0");
        };
        hooks.cleanup_subsystem_537530 = [](void* ud) {
            static_cast<DispEnv*>(ud)->case1_log.push_back("537530");
        };
        WorkerRequestPayload p1{};
        p1.opcode = 1u;
        p1.case1_flag_06 = 1u;
        p1.case1_flag_05 = 0u;
        p1.case1_flag_04 = 1u;
        assert(dispatch_worker_request(st, p1, hooks) == 1u);
        assert(st.flag_a5c == 0u && st.aux_a_enabled_a5e == 0u && st.aux_b_enabled_a5f == 0u);
        assert(st.aux_a_surface_440 == nullptr);
        assert(env.case1_log.size() == 4u);
        assert(env.case1_log[0] == "509c50" && env.case1_log[1] == "540bc0" &&
               env.case1_log[2] == "52f5b0" && env.case1_log[3] == "537530");

        // Case 2 & Case 3.
        hooks.handle_case2 = [](RequestDispatchState*, const WorkerRequestPayload*, void*) -> std::uint8_t {
            return 1u;
        };
        hooks.handle_case3 = [](RequestDispatchState*, const WorkerRequestPayload*, void*) -> std::uint8_t {
            return 1u;
        };
        WorkerRequestPayload p2{};
        p2.opcode = 2u;
        assert(dispatch_worker_request(st, p2, hooks) == 1u);
        WorkerRequestPayload p3{};
        p3.opcode = 3u;
        assert(dispatch_worker_request(st, p3, hooks) == 1u);

        // Case 4: anisotropy clamp + 16-stage sampler clear loop when filter == 0.
        std::uint32_t mgr_260 = 0u;
        hooks.manager_setting_260 = &mgr_260;
        hooks.apply_sampler_state = [](RequestDispatchState* s, std::uint32_t stage,
                                       std::uint32_t, std::uint32_t arg3, void* ud) {
            assert(s->sampler_filter_9a8 == 1u);
            assert(arg3 == 0u);
            static_cast<DispEnv*>(ud)->sampler_stages.push_back(stage);
        };
        WorkerRequestPayload p4{};
        p4.opcode = 4u;
        p4.dword_04 = 77u;
        p4.flag_08 = 1u;
        p4.resource_count_0c = 16; // clamped to max_anisotropy_ec == 8
        p4.arg_10 = 0u;
        assert(dispatch_worker_request(st, p4, hooks) == 1u);
        assert(mgr_260 == 77u);
        assert(st.flag_a5d == 1u);
        assert(st.anisotropy_9a4 == 8u);
        assert(st.sampler_filter_9a8 == 0u);
        assert(env.sampler_stages.size() == 16u);
        assert(env.sampler_stages[0] == 0u && env.sampler_stages[15] == 15u);

        // Case 5: all 6 scale indices (0, 1, 2, 3, 4, >4).
        hooks.case5_scales.scale_0_a064e0 = 0.25f;
        hooks.case5_scales.scale_4_a066f8 = 4.0f;
        hooks.resize_resources_override = [](RequestResourcePool*, float scale,
                                             std::uint8_t allow_fb, void* ud) -> std::uint8_t {
            auto* e = static_cast<DispEnv*>(ud);
            e->seen_case5_scale = scale;
            e->seen_case5_fallback = allow_fb;
            return 1u;
        };
        const std::uint32_t indices[6] = {0u, 1u, 2u, 3u, 4u, 99u};
        const float expected_scales[6] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 1.0f};
        for (int i = 0; i < 6; ++i) {
            WorkerRequestPayload p5{};
            p5.opcode = 5u;
            p5.dword_04 = indices[i];
            assert(dispatch_worker_request(st, p5, hooks) == 1u);
            assert(env.seen_case5_scale == expected_scales[i]);
            assert(env.seen_case5_fallback == 1u);
        }

        // Case 6: shutdown flag.
        WorkerRequestPayload p6{};
        p6.opcode = 6u;
        assert(dispatch_worker_request(st, p6, hooks) == 1u);
        assert(st.shutting_down_ba0 == 1u);

        // Case 7: target byte writes + forward return.
        WorkerRequestTarget7 tgt{};
        hooks.handle_case7 = [](WorkerRequestTarget7* t, void*) -> std::uint8_t {
            assert(t->byte_1e == 0x11u && t->byte_1f == 0x22u && t->byte_20 == 0x33u);
            return 1u;
        };
        WorkerRequestPayload p7{};
        p7.opcode = 7u;
        p7.target_04 = &tgt;
        p7.flag_08 = 0x11u;
        p7.byte_09 = 0x22u;
        p7.byte_0a = 0x33u;
        assert(dispatch_worker_request(st, p7, hooks) == 1u);

        ::operator delete(buffers.records68_0c.begin);
        ::operator delete(buffers.secondary_u32_18.begin);
        ::operator delete(buffers.primary_u32_00.begin);
    }
}

void test_copy_construct_worker_record12_range() {
    // 1. Empty range returns destination unchanged.
    {
        WorkerRecord12 dst[2]{};
        assert(copy_construct_worker_record12_range(nullptr, nullptr, dst) == dst);
    }

    // 2. Lazy singleton pool allocation, handle retain, negative handle skip, vb4 retain.
    {
        std::int16_t index_map[4] = {1, 0, 2, 3};
        WorkerResourceNameRecord pool_records[4]{};
        pool_records[0] = {10, 2u};
        pool_records[1] = {20, 5u};

        struct PoolEnv {
            std::int16_t* index_map = nullptr;
            WorkerResourceNameRecord* records = nullptr;
            std::size_t alloc_bytes = 0u;
            std::uint32_t seen_table = 0u;
            int construct_calls = 0;
        } env{index_map, pool_records, 0u, 0u, 0};

        WorkerResourceNamePool* pool_singleton = nullptr;
        WorkerResourceNamePool backing_pool{};

        WorkerRecord12CopyConstructHooks hooks{};
        hooks.pool_slot = &pool_singleton;
        hooks.allocate_pool = [](std::size_t bytes, void* ud) -> void* {
            static_cast<PoolEnv*>(ud)->alloc_bytes = bytes;
            return ::operator new(sizeof(WorkerResourceNamePool));
        };
        hooks.construct_pool = [](void* mem, std::uint32_t table_addr,
                                  void* ud) -> WorkerResourceNamePool* {
            auto* e = static_cast<PoolEnv*>(ud);
            ++e->construct_calls;
            e->seen_table = table_addr;
            auto* p = ::new (mem) WorkerResourceNamePool{};
            p->index_map = e->index_map;
            p->records = e->records;
            return p;
        };
        hooks.user_data = &env;

        struct TestVb4Holder {
            WorkerVb4Object vb4{};
            WorkerReleaseOwner owner{};
        };
        static const std::ptrdiff_t kVb4Table[2] = {
            0, static_cast<std::ptrdiff_t>(offsetof(TestVb4Holder, owner) -
                                           (offsetof(TestVb4Holder, vb4) +
                                            offsetof(WorkerVb4Object, vbtable)))};
        TestVb4Holder obj_a{};
        obj_a.vb4.vbtable = kVb4Table;
        obj_a.owner.references = 3u;

        WorkerRecord12 src[3]{};
        src[0] = {0x1111u, -1, nullptr};
        src[1] = {0x2222u, 0, &obj_a.vb4}; // dense 1 -> refs 5 -> 6
        src[2] = {0x3333u, 1, &obj_a.vb4}; // dense 0 -> refs 2 -> 3

        WorkerRecord12 dst[3]{};
        WorkerRecord12* end = copy_construct_worker_record12_range(src, src + 3, dst, hooks);
        assert(end == dst + 3);
        assert(pool_singleton != nullptr);
        assert(env.alloc_bytes == 0x58u);
        assert(env.construct_calls == 1);
        assert(env.seen_table == kWorkerRecord12PoolTableAddress);
        assert(dst[0].opaque == 0x1111u && dst[0].handle == -1 && dst[0].object == nullptr);
        assert(dst[1].opaque == 0x2222u && dst[1].handle == 0 && dst[1].object == &obj_a.vb4);
        assert(dst[2].opaque == 0x3333u && dst[2].handle == 1 && dst[2].object == &obj_a.vb4);
        assert(pool_records[1].references == 6u);
        assert(pool_records[0].references == 3u);
        assert(obj_a.owner.references == 5u);
        (void)backing_pool;
        delete pool_singleton;
    }

    // 3. Exception rollback destroys already-built elements in forward order.
    {
        std::int16_t index_map[4] = {0, 1, 2, 3};
        WorkerResourceNameRecord pool_records[4]{};
        pool_records[0] = {0, 1u};
        pool_records[1] = {4, 1u};
        WorkerResourceNamePool pool{};
        pool.index_map = index_map;
        pool.records = pool_records;

        struct ThrowEnv {
            WorkerResourceNamePool* pool = nullptr;
            int get_calls = 0;
            std::vector<std::int32_t> removed_handles;
        } env{&pool, 0, {}};

        WorkerRecord12CopyConstructHooks hooks{};
        hooks.get_pool = [](void* ud) -> WorkerResourceNamePool* {
            auto* e = static_cast<ThrowEnv*>(ud);
            ++e->get_calls;
            if (e->get_calls == 3) {
                throw 42;
            }
            return e->pool;
        };
        hooks.destroy_hooks.get_pool = [](void* ud) -> WorkerResourceNamePool* {
            return static_cast<ThrowEnv*>(ud)->pool;
        };
        hooks.destroy_hooks.remove_handle = [](WorkerResourceNamePool*, std::int32_t h, void* ud) {
            static_cast<ThrowEnv*>(ud)->removed_handles.push_back(h);
        };
        hooks.destroy_hooks.user_data = &env;
        hooks.user_data = &env;

        WorkerRecord12 src[3]{};
        src[0] = {1u, 0, nullptr};
        src[1] = {2u, 1, nullptr};
        src[2] = {3u, 2, nullptr}; // triggers throw on 3rd get_pool
        WorkerRecord12 dst[3]{};

        bool caught = false;
        try {
            (void)copy_construct_worker_record12_range(src, src + 3, dst, hooks);
        } catch (int code) {
            caught = (code == 42);
        }
        assert(caught);
        assert(dst[0].handle == -1);
        assert(dst[1].handle == -1);
        assert(pool_records[0].references == 1u);
        assert(pool_records[1].references == 1u);
        assert(env.removed_handles.empty());
    }
}

void test_worker_view_pointer_sort() {
    // 1. Small ranges (0, 1, 16 <= 32) use small_sort.
    {
        WorkerViewSortItem items[16]{};
        WorkerViewSortItem* ptrs[16]{};
        const std::int32_t vals[16] = {9, -4, 3, 3, 12, -100, 0, 7, 1, 8, -2, 5, 5, -4, 20, -1};
        for (int i = 0; i < 16; ++i) {
            items[i].priority = vals[i];
            ptrs[i] = &items[i];
        }
        worker_view_pointer_sort(ptrs, ptrs, 0);
        worker_view_pointer_sort(ptrs, ptrs + 1, 1);
        worker_view_pointer_sort(ptrs, ptrs + 16, 16);
        for (int i = 1; i < 16; ++i) {
            assert(ptrs[i - 1]->priority <= ptrs[i]->priority);
        }
    }

    // 2. Large range (> 32) with default 3-way partition and introsort recursion.
    {
        constexpr int kN = 100;
        std::vector<WorkerViewSortItem> items(kN);
        std::vector<WorkerViewSortItem*> ptrs(kN);
        for (int i = 0; i < kN; ++i) {
            items[static_cast<std::size_t>(i)].priority = ((i * 37) % 29) - 14;
            ptrs[static_cast<std::size_t>(i)] = &items[static_cast<std::size_t>(i)];
        }
        worker_view_pointer_sort(ptrs.data(), ptrs.data() + kN, kN, 0x1234u);
        for (int i = 1; i < kN; ++i) {
            assert(ptrs[static_cast<std::size_t>(i - 1)]->priority <=
                   ptrs[static_cast<std::size_t>(i)]->priority);
        }
    }

    // 3. Large range with ideal == 0 triggers heap_prepare + heap_finish fallback.
    {
        constexpr int kN = 40;
        std::vector<WorkerViewSortItem> items(kN);
        std::vector<WorkerViewSortItem*> ptrs(kN);
        for (int i = 0; i < kN; ++i) {
            items[static_cast<std::size_t>(i)].priority = kN - i;
            ptrs[static_cast<std::size_t>(i)] = &items[static_cast<std::size_t>(i)];
        }
        struct HeapTrace {
            int prep_calls = 0;
            int finish_calls = 0;
            std::uintptr_t seen_ctx = 0u;
        } trace{};
        WorkerViewPointerSortHooks hooks{};
        hooks.heap_prepare = [](WorkerViewSortItem** f, WorkerViewSortItem** l, void* ud) {
            ++static_cast<HeapTrace*>(ud)->prep_calls;
            worker_view_heap_prepare(f, l);
        };
        hooks.heap_finish = [](WorkerViewSortItem** f, WorkerViewSortItem** l,
                               std::uintptr_t ctx, void* ud) {
            auto* t = static_cast<HeapTrace*>(ud);
            ++t->finish_calls;
            t->seen_ctx = ctx;
            worker_view_heap_finish(f, l, ctx);
        };
        hooks.user_data = &trace;

        worker_view_pointer_sort(ptrs.data(), ptrs.data() + kN, 0, 0xbeefu, hooks);
        assert(trace.prep_calls == 1);
        assert(trace.finish_calls == 1);
        assert(trace.seen_ctx == 0xbeefu);
        for (int i = 0; i < kN; ++i) {
            assert(ptrs[static_cast<std::size_t>(i)]->priority == i + 1);
        }
    }
}

void test_construct_worker_view_resource() {
    std::int16_t index_map[4] = {0, 1, 2, 3};
    WorkerResourceNameRecord pool_records[4]{};
    pool_records[0] = {0, 2u}; // caller holds 2 refs
    pool_records[1] = {12, 1u};
    WorkerResourceNamePool pool{};
    pool.index_map = index_map;
    pool.records = pool_records;

    std::uint8_t str_pool[32]{};
    std::memcpy(str_pool + 4, "mainview", 9u);

    struct ViewResEnv {
        WorkerResourceNamePool* pool = nullptr;
        int pool_calls = 0;
        int format_calls = 0;
        std::string seen_name;
        std::uint8_t deferred = 0u;
        int length_errors = 0;
        int remove_calls = 0;
    } env{&pool, 0, 0, {}, 0u, 0, 0};

    WorkerPointerVectorPair* global_views = nullptr;

    WorkerViewResourceConstructHooks hooks{};
    hooks.get_name_pool = [](void* ud) -> WorkerResourceNamePool* {
        auto* e = static_cast<ViewResEnv*>(ud);
        ++e->pool_calls;
        return e->pool;
    };
    hooks.remove_name_handle = [](WorkerResourceNamePool*, std::int32_t, void* ud) {
        ++static_cast<ViewResEnv*>(ud)->remove_calls;
    };
    hooks.string_pool_base = str_pool;
    hooks.format_label = [](InlineNarrowText* out, const char* fmt, const char* name,
                            std::uint32_t target_kind, std::uint32_t arg_14c, void* ud) {
        (void)fmt;
        (void)target_kind;
        (void)arg_14c;
        auto* e = static_cast<ViewResEnv*>(ud);
        ++e->format_calls;
        e->seen_name = name != nullptr ? name : "";
        (void)construct_worker_empty_string(out);
    };
    hooks.view_list_slot = &global_views;
    hooks.is_view_list_deferred = [](void* ud) -> std::uint8_t {
        return static_cast<ViewResEnv*>(ud)->deferred;
    };
    hooks.query_target_dimensions = [](std::uint32_t, float* w, float* h, void*) {
        *w = 1280.0f;
        *h = 720.0f;
    };
    hooks.on_length_error = [](const char*, void* ud) {
        ++static_cast<ViewResEnv*>(ud)->length_errors;
    };
    hooks.user_data = &env;

    // Active registration + sorting by priority_188 + target dimensions.
    WorkerViewResource res_a{};
    WorkerViewResource res_b{};
    WorkerViewResource res_c{};

    WorkerViewResource* ret_a = construct_worker_view_resource(
        res_a, WorkerResourceNameHandle{0}, 30, 8u, 2u, 0u, 1, hooks);
    assert(ret_a == &res_a);
    assert(res_a.vbtable_address_00 == kWorkerViewResourceVbtable);
    assert(res_a.virtual_base_vtable_1cc == kWorkerViewResourceDerivedVtable);
    assert(res_a.virtual_base_refcount_1d0 == 0u);
    assert(res_a.lights[0].direction[1] == -1.0f);
    assert(res_a.lights[3].color2[3] == 1.0f);
    assert(res_a.fogs[0].near_distance == 100.0f && res_a.fogs[1].far_distance == 1000.0f);
    assert(res_a.field_14c == 2u && res_a.field_154 == 0xcu);
    assert(res_a.flags_180 == kWorkerViewResourceDefaultFlags);
    assert(res_a.scale_x_170 == 1.0f && res_a.scale_y_174 == 1.0f);
    assert(res_a.flag_1c4 == 1u && res_a.flag_1c5 == 0u && res_a.flag_1c6 == 0u);
    assert(res_a.rect_right_194 == 1279 && res_a.rect_bottom_198 == 719);
    assert(res_a.viewport_width_160 == 1280.0f && res_a.viewport_height_164 == 720.0f);
    assert(res_a.children_1b0.capacity_end - res_a.children_1b0.begin == 8);
    assert(env.seen_name == "mainview");
    assert(pool_records[0].references == 2u); // +1 on store, -1 on by-value arg dtor
    assert(env.remove_calls == 0);

    // Target kind 3 sets rect_right/bottom to 1 -> viewport 2x2.
    (void)construct_worker_view_resource(
        res_b, WorkerResourceNameHandle{-1}, -5, 0u, 0u, 3u, 1, hooks);
    assert(res_b.rect_right_194 == 1 && res_b.rect_bottom_198 == 1);
    assert(res_b.viewport_width_160 == 2.0f && res_b.viewport_height_164 == 2.0f);

    (void)construct_worker_view_resource(
        res_c, WorkerResourceNameHandle{-1}, 10, 0x40000000u, 0u, 3u, 0, hooks);
    assert(env.length_errors == 1);

    assert(global_views != nullptr);
    assert(global_views->first.end - global_views->first.begin == 3);
    assert(global_views->first.begin[0] == &res_b); // priority -5
    assert(global_views->first.begin[1] == &res_c); // priority 10
    assert(global_views->first.begin[2] == &res_a); // priority 30

    // Deferred path appends to second list.
    env.deferred = 1u;
    WorkerViewResource res_d{};
    (void)construct_worker_view_resource(
        res_d, WorkerResourceNameHandle{-1}, 0, 0u, 0u, 3u, 1, hooks);
    assert(global_views->second.end - global_views->second.begin == 1);
    assert(global_views->second.begin[0] == &res_d);

    ::operator delete(res_a.children_1b0.begin);
    ::operator delete(global_views->first.begin);
    ::operator delete(global_views->second.begin);
    delete global_views;
}

void test_initialize_worker_resource_paths() {
    auto make_text = [](const char* s) -> InlineNarrowText {
        InlineNarrowText t{};
        const std::size_t len = std::strlen(s);
        if (len < 16u) {
            std::memcpy(t.buffer, s, len + 1u);
            t.length = static_cast<std::uint32_t>(len);
            t.capacity = 15u;
        } else {
            char* heap = static_cast<char*>(::operator new(len + 1u));
            std::memcpy(heap, s, len + 1u);
            std::memcpy(t.buffer, &heap, sizeof(heap));
            t.length = static_cast<std::uint32_t>(len);
            t.capacity = static_cast<std::uint32_t>(len);
        }
        return t;
    };
    auto read_text = [](const InlineNarrowText& t) -> std::string {
        if (t.capacity >= 16u) {
            const char* p = nullptr;
            std::memcpy(&p, t.buffer, sizeof(p));
            return std::string(p, t.length);
        }
        return std::string(reinterpret_cast<const char*>(t.buffer), t.length);
    };
    auto free_text = [](InlineNarrowText& t) {
        if (t.capacity >= 16u) {
            void* p = nullptr;
            std::memcpy(&p, t.buffer, sizeof(p));
            ::operator delete(p);
            t.capacity = 15u;
            t.length = 0u;
            t.buffer[0] = 0u;
        }
    };

    // 1. Model-only path mirrors into anim (text_a0).
    {
        ApplicationWorkerObject obj{};
        (void)construct_worker_empty_string(&obj.text_88);
        (void)construct_worker_empty_string(&obj.text_a0);
        InlineNarrowText in = make_text("C:/game/graphics/cars/gtr.bdae");
        initialize_worker_resource_paths(obj, in);
        assert(read_text(obj.text_88) == "cars/gtr");
        assert(read_text(obj.text_a0) == "cars/gtr");
        free_text(in);
        free_text(obj.text_88);
        free_text(obj.text_a0);
    }

    // 2. Anim-only long heap path mirrors into model (text_88).
    {
        ApplicationWorkerObject obj{};
        (void)construct_worker_empty_string(&obj.text_88);
        (void)construct_worker_empty_string(&obj.text_a0);
        InlineNarrowText in =
            make_text("/graphics/characters/driver_long_animation_clip.anim");
        initialize_worker_resource_paths(obj, in);
        assert(read_text(obj.text_a0) == "characters/driver_long_animation_clip");
        assert(read_text(obj.text_88) == "characters/driver_long_animation_clip");
        free_text(in);
        free_text(obj.text_88);
        free_text(obj.text_a0);
    }

    // 3. Separate model + anim paths stay distinct.
    {
        ApplicationWorkerObject obj{};
        (void)construct_worker_empty_string(&obj.text_88);
        (void)construct_worker_empty_string(&obj.text_a0);
        InlineNarrowText in =
            make_text("/graphics/cars/body.bdae /graphics/cars/spin.anim");
        initialize_worker_resource_paths(obj, in);
        assert(read_text(obj.text_88) == "cars/body");
        assert(read_text(obj.text_a0) == "cars/spin");
        free_text(in);
        free_text(obj.text_88);
        free_text(obj.text_a0);
    }
}

void test_initialize_worker_resources() {
    ApplicationWorkerObject obj{};
    WorkerQuadVectors quads[kWorkerInitializeManagerCount]{};
    WorkerRecord12Vector* rec12_vec = nullptr;
    WorkerState state{};
    (void)construct_worker_state(state);

    WorkerViewResource old_res{};
    old_res.virtual_base_refcount_1d0 = 1u;
    WorkerViewResource* res_slot = &old_res;

    struct InitResEnv {
        WorkerQuadVectors* quads = nullptr;
        std::vector<std::uint32_t> reserved_caps;
        float clear_color[4]{};
        std::uint32_t clear_arg = 99u;
        int released_old_res = 0;
        int init_core_calls = 0;
    } env{quads, {}, {}, 99u, 0, 0};

    WorkerInitializeResourcesHooks hooks{};
    hooks.get_manager_quad = [](std::size_t idx, void* ud) -> WorkerQuadVectors* {
        return &static_cast<InitResEnv*>(ud)->quads[idx];
    };
    hooks.reserve_quad_override = [](WorkerQuadVectors*, std::uint32_t cap, void* ud) -> bool {
        static_cast<InitResEnv*>(ud)->reserved_caps.push_back(cap);
        return true;
    };
    hooks.record12_vector_slot = &rec12_vec;
    hooks.set_clear_color = [](const float c[4], std::uint32_t arg, void* ud) {
        auto* e = static_cast<InitResEnv*>(ud);
        for (int i = 0; i < 4; ++i) {
            e->clear_color[i] = c[i];
        }
        e->clear_arg = arg;
    };
    hooks.worker_state = &state;
    hooks.view_resource_slot = &res_slot;
    hooks.release_view_resource = [](WorkerViewResource*, void* ud) {
        ++static_cast<InitResEnv*>(ud)->released_old_res;
    };
    hooks.initialize_core = [](ApplicationWorkerObject*, void* ud) {
        ++static_cast<InitResEnv*>(ud)->init_core_calls;
    };
    hooks.user_data = &env;

    initialize_worker_resources(obj, hooks);

    const std::uint32_t expected_caps[kWorkerInitializeManagerCount] = {
        0x400u, 0x200u, 0x200u, 0x20u, 0x20u, 0x20u, 0x140u, 0x400u, 0x28u, 0x200u};
    assert(env.reserved_caps.size() == kWorkerInitializeManagerCount);
    for (std::size_t i = 0u; i < kWorkerInitializeManagerCount; ++i) {
        assert(env.reserved_caps[i] == expected_caps[i]);
    }
    assert(rec12_vec != nullptr);
    assert(rec12_vec->capacity_end - rec12_vec->begin == 0x20);
    assert(std::fabs(env.clear_color[0] - 0.1f) < 1e-6f);
    assert(std::fabs(env.clear_color[1] - 0.2f) < 1e-6f);
    assert(std::fabs(env.clear_color[2] - 0.3f) < 1e-6f);
    assert(env.clear_color[3] == 1.0f && env.clear_arg == 0u);
    assert(state.state_words[0] == 1u && state.state_words[1] == 1u);
    assert(env.released_old_res == 1);
    assert(res_slot != nullptr && res_slot != &old_res);
    assert(res_slot->virtual_base_refcount_1d0 == 1u);
    assert(res_slot->view_1ac != nullptr);
    assert(res_slot->view_1ac->virtual_count == 1u);
    assert(res_slot->view_1ac->parameter_d4 == 60.0f);
    assert(res_slot->view_1ac->far_value == 3000.0f);
    assert(std::fabs(res_slot->lights[0].color0[0] - 0.3f) < 1e-6f);
    assert(std::fabs(res_slot->lights[0].color1[2] - 0.7f) < 1e-6f);
    assert(res_slot->lights[0].color2[0] == 1.0f);
    const float dir_len = std::sqrt(
        res_slot->lights[0].direction[0] * res_slot->lights[0].direction[0] +
        res_slot->lights[0].direction[1] * res_slot->lights[0].direction[1] +
        res_slot->lights[0].direction[2] * res_slot->lights[0].direction[2]);
    assert(std::fabs(dir_len - 1.0f) < 1e-5f);
    assert(env.init_core_calls == 1);
    assert(obj.embedded.transform.values[0] == 1.0f && obj.embedded.transform.values[4] == 1.0f &&
           obj.embedded.transform.values[8] == 1.0f);

    ::operator delete(res_slot->children_1b0.begin);
    delete res_slot->view_1ac;
    delete res_slot;
    ::operator delete(rec12_vec->begin);
    delete rec12_vec;
}

void test_worker_frame_update_and_reset_buffers() {
    // 1. Frame update: view filtering, mode 0 vs 1, capture match/scaling, and reset.
    {
        WorkerViewResource v_primary{};
        v_primary.flag_1c4 = 1u;
        v_primary.flags_180 = 0x00ffu;
        WorkerViewResource v_secondary{};
        v_secondary.flag_1c4 = 1u;
        v_secondary.flags_180 = 0x1000u;
        WorkerViewResource v_disabled{};
        v_disabled.flag_1c4 = 0u;
        v_disabled.flags_180 = 0x00ffu;
        WorkerViewResource v_masked{};
        v_masked.flag_1c4 = 1u;
        v_masked.flags_180 = 0x20000000u;
        WorkerViewResource v_blocked{};
        v_blocked.flag_1c4 = 1u;
        v_blocked.flags_180 = 0x00ffu;
        v_blocked.field_1c0 = 1u;

        void* view_ptrs[5] = {&v_primary, &v_secondary, &v_disabled, &v_masked, &v_blocked};
        WorkerPointerVectorPair view_list{};
        view_list.first.begin = view_ptrs;
        view_list.first.end = view_ptrs + 5;
        view_list.first.capacity_end = view_ptrs + 5;
        WorkerPointerVectorPair* view_list_slot = &view_list;

        WorkerFrameRecord rec_skip{};
        rec_skip.flag_5dc = 1u;
        rec_skip.id_5d4 = 77u;
        WorkerFrameRecord rec_match{};
        rec_match.flag_5dc = 0u;
        rec_match.id_5d4 = 77u;
        WorkerFrameRecord* rec_ptrs[2] = {&rec_skip, &rec_match};

        WorkerFrameSlot slot{};
        slot.records_begin = rec_ptrs;
        slot.records_end = rec_ptrs + 2;

        WorkerFrameUpdateContext ctx{};
        ctx.active_slot_2ccc = &slot;
        ctx.active_text_index_2cd8 = 1u;
        ctx.field_0c = 1u;
        ctx.field_10 = 2u;
        ctx.field_1c = 3u;
        ctx.field_20 = 4u;
        ctx.field_24 = 5u;
        ctx.field_28 = 6u;
        ctx.field_9c = 7u;
        ctx.field_2cd4 = 8u;
        ctx.quad_2928[0] = 10u;
        ctx.quad_2928[3] = 40u;
        ctx.byte_2d13 = 0xaau;
        ctx.byte_2d14 = 0xbbu;
        ctx.byte_2d15 = 0xccu;
        std::memcpy(ctx.capture_name_2d16, "shot01", 7u);
        ctx.capture_flags_2e1c = 0xffffffffu;
        ctx.capture_pending_2e20 = 1u;
        ctx.capture_size_2e54 = 4096u;
        ctx.capture_target_id_2e58 = 77u;
        ctx.capture_matrix_2e24.values[0] = 2.0f;
        ctx.capture_matrix_2e24.values[11] = 9.0f;

        struct FrameEnv {
            std::vector<WorkerViewResource*> rendered;
            int finalized = 0;
        } env{};

        WorkerFrameUpdateHooks hooks{};
        hooks.view_list_slot = &view_list_slot;
        hooks.render_view = [](WorkerFrameUpdateContext*, WorkerViewResource* v, void* ud) {
            static_cast<FrameEnv*>(ud)->rendered.push_back(v);
        };
        hooks.finalize_primary_pass = [](WorkerFrameUpdateContext*, void* ud) {
            ++static_cast<FrameEnv*>(ud)->finalized;
        };
        hooks.graphics_width_1b8 = 1920u;
        hooks.graphics_height_1bc = 1080u;
        hooks.user_data = &env;

        worker_frame_update(ctx, 0u, hooks);
        assert(env.rendered.size() == 1u && env.rendered[0] == &v_primary);
        assert(env.finalized == 1);
        assert(slot.field_70 == 7u && slot.field_74 == 3u && slot.field_78 == 4u);
        assert(slot.field_7c == 8u && slot.field_80 == 5u && slot.field_84 == 1u);
        assert(slot.field_88 == 2u && slot.field_8c == 6u && slot.mode_flag_90 == 0u);
        assert(slot.text_buffer_94 == &ctx.text_buffers[1]);
        assert(slot.quad_60[0] == 10u && slot.quad_60[3] == 40u);
        assert(slot.byte_98 == 0xaau && slot.byte_99 == 0xbbu && slot.byte_9a == 0xccu);
        assert(std::strcmp(slot.capture_name_9b, "shot01") == 0);
        // 4096 > min(1920,1080)=1080 -> 2048 -> 1024, scale = 4
        assert(slot.tail_19c == 4u);
        assert(slot.tail_1a0 == 0xffffffb3u);
        assert(slot.flag_1a4 == 1u);
        assert(slot.tail_1a8 == 77u);
        assert(rec_match.field_80 == 1023.0f && rec_match.field_88 == 1024.0f);
        assert(rec_match.matrix_a0.values[0] == 2.0f && rec_match.matrix_d0.values[11] == 9.0f);
        assert(rec_match.field_100 == 90.0f && rec_match.field_104 == 90.0f &&
               rec_match.field_108 == 1.0f);
        // Context capture fields reset including identity matrix.
        assert(ctx.capture_pending_2e20 == 0u && ctx.capture_size_2e54 == 0u);
        assert(ctx.capture_matrix_2e24.values[0] == 1.0f &&
               ctx.capture_matrix_2e24.values[4] == 1.0f &&
               ctx.capture_matrix_2e24.values[8] == 1.0f &&
               ctx.capture_matrix_2e24.values[11] == 0.0f);

        // Mode 1 dispatches only 0x1000 view, skips finalize, and unmatched capture clears flag_1a4.
        env.rendered.clear();
        ctx.capture_pending_2e20 = 1u;
        ctx.capture_flags_2e1c = 0xffffffffu;
        ctx.capture_target_id_2e58 = 999u; // no match
        worker_frame_update(ctx, 1u, hooks);
        assert(env.rendered.size() == 1u && env.rendered[0] == &v_secondary);
        assert(env.finalized == 1);
        assert(slot.flag_1a4 == 0u);
        assert(slot.tail_1a0 == 0xffffffb3u);
    }

    // 2. worker_frame_reset_buffers: bank 0 (main thread) vs bank 1 (worker thread).
    {
        WorkerFrameUpdateContext ctx{};
        ctx.vectors_a[0] = {0x100u, 0x140u, 0x180u};
        ctx.vectors_a[1] = {0x200u, 0x240u, 0x280u};
        ctx.vectors_b[0] = {0x300u, 0x340u, 0x380u};
        ctx.vectors_b[1] = {0x400u, 0x440u, 0x480u};
        ctx.active_text_index_2cd8 = 1u;
        ctx.text_buffers[1].used = 55u;
        ctx.field_2cc4 = 99u;

        std::uint32_t current_tid = 100u;
        int clear_c_calls = 0;
        WorkerFrameResetBuffersHooks hooks{};
        hooks.worker_thread_id = 200u;
        hooks.get_current_thread_id = [](void* ud) -> std::uint32_t {
            return *static_cast<std::uint32_t*>(ud);
        };
        hooks.clear_vector_c_override = [](WorkerRecordRange*, void*) {};
        hooks.user_data = &current_tid;

        worker_frame_reset_buffers(ctx, hooks);
        assert(ctx.vectors_a[0].end == 0x100u && ctx.vectors_b[0].end == 0x300u);
        assert(ctx.vectors_a[1].end == 0x240u && ctx.vectors_b[1].end == 0x440u);
        assert(ctx.counter_90[0] == 4u && ctx.counter_90[1] == 0u);
        assert(ctx.text_buffers[1].used == 0u);
        assert(ctx.field_2cc4 == 99u);

        current_tid = 200u;
        ctx.text_buffers[1].used = 44u;
        worker_frame_reset_buffers(ctx, hooks);
        assert(ctx.vectors_a[1].end == 0x200u && ctx.vectors_b[1].end == 0x400u);
        assert(ctx.counter_90[1] == 4u);
        assert(ctx.field_2cc4 == 0u);
        assert(ctx.text_buffers[1].used == 44u);
        (void)clear_c_calls;
    }
}

void test_run_application_worker() {
    // 1. VFS init failure triggers stop + wide error and returns -1.
    {
        ApplicationWorkerRuntime runtime{};
        runtime.command_line = "";
        WorkerQueueContext qctx{};
        WorkerQueueContext* qctx_slot = &qctx;
        struct FailEnv {
            int stop_calls = 0;
            int err_calls = 0;
        } env{};

        ApplicationWorkerRunHooks hooks{};
        hooks.queue_context_slot = &qctx_slot;
        hooks.init_vfs_55e740 = [](void*, void*) -> std::uint8_t { return 0u; };
        hooks.stop_app_worker_override = [](WorkerQueueContext*, void* ud) {
            ++static_cast<FailEnv*>(ud)->stop_calls;
        };
        hooks.show_vfs_error_override = [](void*, void* ud) {
            ++static_cast<FailEnv*>(ud)->err_calls;
        };
        hooks.user_data = &env;

        assert(run_application_worker(runtime, hooks) == -1);
        assert(env.stop_calls == 1);
        assert(env.err_calls == 1);
    }

    // 2. Full lifecycle: switches, lazy singletons, 2 frame iterations, graceful shutdown.
    {
        ApplicationWorkerRuntime runtime{};
        runtime.command_line = "Game.exe -steamreset -scenelink -nosound";

        std::uint32_t main_tid = 0u;
        WorkerQueueContext* qctx_slot = nullptr;
        void* sound_slot = nullptr;
        ApplicationWorkerSecondaryService* sec_slot = nullptr;
        std::uint32_t* obj4a = nullptr;
        std::uint32_t* obj4a_mirror = nullptr;
        void* global_rec = nullptr;
        WorkerState* wstate_slot = nullptr;
        void* obj74 = nullptr;
        WorkerQueueBucket* buckets_slot = nullptr;
        std::uint8_t steam_reset = 0u;
        std::uint8_t scenelink = 0u;
        std::uint8_t sound_muted = 0u;
        std::uint8_t bfb610_flag = 1u;
        void* bc9158_slot = nullptr;
        std::uint32_t* obj4b = nullptr;
        ApplicationWorkerObject* mv_slot = nullptr;
        ApplicationWorker* app_worker_slot = nullptr;
        WorkerReleaseOwner ref_owner{};
        ref_owner.references = 1u;
        WorkerReleaseOwner* ref_slot = &ref_owner;

        ApplicationWorkerAppState app_state{};
        ApplicationWorkerWindowState win_state{};
        win_state.hwnd_primary_04 = 0x1111u;
        win_state.hwnd_secondary_08 = 0x2222u;
        win_state.flag_29 = 1u;

        struct FullEnv {
            ApplicationWorkerAppState* app = nullptr;
            int co_init_calls = 0;
            int steam_reset_calls = 0;
            int game_init_calls = 0;
            int flag29_calls = 0;
            int game_updates = 0;
            int mv_updates = 0;
            int parse_ticks = 0;
            int queue_calls = 0;
            int app_worker_stops = 0;
            int set_events = 0;
            int ref_released = 0;
            int stop_calls = 0;
            int vfs_shutdowns = 0;
        } env{&app_state, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

        ApplicationWorkerRunHooks hooks{};
        hooks.main_thread_id_slot = &main_tid;
        hooks.get_current_thread_id = [](void*) -> std::uint32_t { return 777u; };
        hooks.co_initialize_ex = [](void*, std::uint32_t, void* ud) {
            ++static_cast<FullEnv*>(ud)->co_init_calls;
        };
        hooks.queue_context_slot = &qctx_slot;
        hooks.sound_manager_slot = &sound_slot;
        hooks.secondary_service_slot = &sec_slot;
        hooks.obj_bfcd34_slot = &obj4a;
        hooks.obj_c0d578_slot = &obj4a_mirror;
        hooks.worker_global_record_slot = &global_rec;
        hooks.worker_state_slot = &wstate_slot;
        hooks.obj_bfbaa4_slot = &obj74;
        hooks.queue_buckets_slot = &buckets_slot;
        hooks.init_vfs_55e740 = [](void*, void*) -> std::uint8_t { return 1u; };
        hooks.steam_reset_flag_bfcbba = &steam_reset;
        hooks.init_4150f0 = [](void*, void*) -> std::uint8_t { return 1u; };
        hooks.obj_bfcd30_field10_slot = &bc9158_slot;
        hooks.acquire_bc9158 = [](void*) -> void* { return reinterpret_cast<void*>(0x1234u); };
        hooks.reset_steam_54 = [](void*, std::uint32_t flag, void* ud) {
            assert(flag == 1u);
            ++static_cast<FullEnv*>(ud)->steam_reset_calls;
        };
        hooks.obj_bfcd44_slot = &obj4b;
        hooks.app_worker_singleton_slot = &mv_slot;
        hooks.scenelink_flag_bfcbb8 = &scenelink;
        hooks.game_init_04 = [](void*, void* ud) { ++static_cast<FullEnv*>(ud)->game_init_calls; };
        hooks.sound_muted_3b0 = &sound_muted;
        hooks.game_service_worker_04_slot = &app_worker_slot;
        hooks.tick_timer_14 = [](WorkerQueueContext*, void*) -> float { return 0.016f; };
        hooks.app_state_bfcbbc = &app_state;
        hooks.window_state_bfcc28 = &win_state;
        hooks.is_iconic = [](std::uint32_t, void*) -> std::int32_t { return 0; };
        hooks.get_foreground_window = [](void*) -> std::uint32_t { return 0x1111u; };
        hooks.on_window_flag_29 = [](ApplicationWorkerAppState*, void* ud) {
            ++static_cast<FullEnv*>(ud)->flag29_calls;
        };
        hooks.game_update_08 = [](void*, std::uint32_t, float, void* ud) {
            auto* e = static_cast<FullEnv*>(ud);
            ++e->game_updates;
            if (e->game_updates >= 2) {
                e->app->quit_flag_2d = 1u;
            }
        };
        hooks.update_model_viewer_43f800 = [](ApplicationWorkerObject*, std::uint32_t, float,
                                              void* ud) {
            ++static_cast<FullEnv*>(ud)->mv_updates;
        };
        hooks.frame_step_override = [](WorkerQueueContext*, void*) -> std::uint32_t { return 1u; };
        hooks.network_parse_tick = [](void* ud) { ++static_cast<FullEnv*>(ud)->parse_ticks; };
        hooks.bfb610_flag_1e2 = &bfb610_flag;
        hooks.poll_bfb610_d4_28 = [](void*, void*) -> std::uint8_t { return 1u; };
        hooks.process_queue_override = [](std::uint32_t idx, void* ud) {
            assert(idx == 0u);
            ++static_cast<FullEnv*>(ud)->queue_calls;
        };
        hooks.app_worker_stop_08 = [](ApplicationWorker* w, void* ud) {
            assert(w->stop == 1u);
            ++static_cast<FullEnv*>(ud)->app_worker_stops;
        };
        hooks.set_event = [](std::uint32_t, void* ud) -> std::int32_t {
            ++static_cast<FullEnv*>(ud)->set_events;
            return 1;
        };
        hooks.ref_c00ab0_slot = &ref_slot;
        hooks.ref_c00ab0_release_hooks.release_owner = [](WorkerReleaseOwner*, int, void* ud) {
            ++static_cast<FullEnv*>(ud)->ref_released;
        };
        hooks.ref_c00ab0_release_hooks.user_data = &env;
        hooks.stop_app_worker_override = [](WorkerQueueContext*, void* ud) {
            ++static_cast<FullEnv*>(ud)->stop_calls;
        };
        hooks.shutdown_vfs_55f3b0 = [](void*, void* ud) {
            ++static_cast<FullEnv*>(ud)->vfs_shutdowns;
        };
        hooks.user_data = &env;

        assert(run_application_worker(runtime, hooks) == 0);
        assert(main_tid == 777u);
        assert(env.co_init_calls == 1);
        assert(qctx_slot != nullptr && sound_slot != nullptr && sec_slot != nullptr);
        assert(sec_slot->vtable_00 == kAppWorkerSecondaryServiceVtable);
        assert(obj4a != nullptr && obj4a == obj4a_mirror && *obj4a == kAppWorkerObject4AVtable);
        assert(obj4b != nullptr && *obj4b == kAppWorkerObject4BVtable);
        assert(wstate_slot != nullptr && wstate_slot->state_words[0] == 2u);
        assert(steam_reset == 1u && env.steam_reset_calls == 1);
        assert(scenelink == 1u && sound_muted == 1u);
        assert(env.game_init_calls == 1);
        assert(env.flag29_calls == 1 && win_state.flag_29 == 0u);
        assert(app_state.is_focused_2e == 1u && app_state.is_iconic_2f == 0u);
        assert(env.game_updates == 2 && env.mv_updates == 0);
        assert(env.parse_ticks == 2 && env.queue_calls == 2);
        assert(bfb610_flag == 0u);
        assert(env.app_worker_stops == 1 && env.set_events == 1);
        assert(env.ref_released == 1 && ref_slot == nullptr);
        assert(env.stop_calls == 1 && env.vfs_shutdowns == 1);

        ::operator delete(qctx_slot);
        ::operator delete(sound_slot);
        ::operator delete(sec_slot);
        ::operator delete(obj4a);
        ::operator delete(global_rec);
        ::operator delete(wstate_slot);
        ::operator delete(obj74);
        delete[] buckets_slot;
        ::operator delete(obj4b);
        ::operator delete(app_worker_slot);
    }

    // 3. Model-viewer mode (-modelviewer) skips game_init_04 and dispatches update_model_viewer.
    {
        ApplicationWorkerRuntime runtime{};
        runtime.command_line = "Game.exe -modelviewer /graphics/car.bdae";
        ApplicationWorkerObject mv_obj{};
        ApplicationWorkerObject* mv_slot = nullptr;
        ApplicationWorkerAppState app_state{};

        struct MvEnv {
            ApplicationWorkerObject* obj = nullptr;
            ApplicationWorkerObject** slot = nullptr;
            ApplicationWorkerAppState* app = nullptr;
            int game_init = 0;
            int mv_init = 0;
            int mv_update = 0;
        } env{&mv_obj, &mv_slot, &app_state, 0, 0, 0};

        ApplicationWorkerRunHooks hooks{};
        hooks.app_worker_singleton_slot = &mv_slot;
        hooks.init_app_worker_singleton_override = [](const char*,
                                                      void* ud) -> ApplicationWorkerObject* {
            auto* e = static_cast<MvEnv*>(ud);
            ++e->mv_init;
            *e->slot = e->obj;
            return e->obj;
        };
        hooks.game_init_04 = [](void*, void* ud) { ++static_cast<MvEnv*>(ud)->game_init; };
        hooks.app_state_bfcbbc = &app_state;
        hooks.update_model_viewer_43f800 = [](ApplicationWorkerObject*, std::uint32_t, float,
                                              void* ud) {
            auto* e = static_cast<MvEnv*>(ud);
            ++e->mv_update;
            e->app->quit_flag_2d = 1u;
        };
        hooks.user_data = &env;

        assert(run_application_worker(runtime, hooks) == 0);
        assert(env.mv_init == 1);
        assert(env.game_init == 0);
        assert(env.mv_update == 1);
    }
}

void test_handle_display_request_case2() {
    // 1. Fast path: all 6 settings match -> copies flag_1d only, no hooks invoked.
    {
        DisplayRequestState state{};
        state.primary_view_width_23c = 1280u;
        state.primary_view_height_240 = 720u;
        state.primary_backbuffer_width_244 = 1280u;
        state.primary_backbuffer_height_248 = 720u;
        state.primary_multisample_250 = 4u;
        state.fullscreen_4bf = 1u;
        state.primary_flag_4ba = 0u;

        DisplayRequestPayload req{};
        req.view_width_04 = 1280u;
        req.view_height_08 = 720u;
        req.backbuffer_width_0c = 1280u;
        req.backbuffer_height_10 = 720u;
        req.multisample_18 = 4u;
        req.fullscreen_1c = 1u;
        req.flag_1d = 1u;

        int any_call = 0;
        DisplayRequestCase2Hooks hooks{};
        hooks.release_device = [](DisplayRequestState*, void* ud) { ++*static_cast<int*>(ud); };
        hooks.user_data = &any_call;

        assert(handle_display_request_case2(state, req, hooks));
        assert(any_call == 0);
        assert(state.primary_flag_4ba == 1u);
    }

    // 2. Windowed -> Fullscreen happy path: verifies exact hook order, window rect
    // save, multisample mapping (2..16 -> value, out-of-range -> 0), untouched present
    // fields, and unsigned-to-float ratio conversion including high-bit uint32.
    {
        struct Case2Env {
            std::vector<int> trace;
            std::uint32_t seen_ms = 0;
            std::uint32_t seen_windowed = 99;
            std::uint32_t seen_refresh = 99;
            std::uint32_t seen_wm_w = 0;
            std::uint32_t seen_wm_h = 0;
            std::uint8_t seen_wm_fs = 99;
            std::uint32_t seen_vp_w = 0;
            std::uint32_t seen_vp_h = 0;
            std::uint32_t seen_setvp_w = 0;
            std::uint32_t seen_setvp_h = 0;
        } env;

        int dummy_dev = 0;
        int dummy_hwnd = 0;
        int dummy_vpm = 0;
        DisplayWindowRecord win{};
        win.hwnd_04 = &dummy_hwnd;

        DisplayRequestState state{};
        state.device_78 = &dummy_dev;
        state.present_1b8.backbuffer_format = 22u;
        state.present_1b8.multisample_quality = 7u;
        state.present_1b8.presentation_interval = 1u;
        state.adapter_refresh_rate_274 = 60u;
        state.fullscreen_4bf = 0u; // currently windowed -> triggers GetWindowRect

        DisplayRequestPayload req{};
        req.view_width_04 = 0x80000000u; // 2147483648.0f
        req.view_height_08 = 1080u;
        req.backbuffer_width_0c = 0x40000000u; // 1073741824.0f -> ratio 2.0f
        req.backbuffer_height_10 = 540u;       // ratio 2.0f
        req.multisample_18 = 8u;
        req.fullscreen_1c = 1u;
        req.flag_1d = 1u;

        DisplayRequestCase2Hooks hooks{};
        hooks.window_singleton = &win;
        hooks.viewport_manager = &dummy_vpm;
        hooks.release_device = [](DisplayRequestState*, void* ud) {
            static_cast<Case2Env*>(ud)->trace.push_back(1);
        };
        hooks.get_window_rect = [](void*, DisplayWindowRect* r, void* ud) -> std::int32_t {
            static_cast<Case2Env*>(ud)->trace.push_back(2);
            r->left = 120;
            r->top = 80;
            r->right = 1400;
            r->bottom = 800;
            return 1;
        };
        hooks.reset_device = [](void*, DisplayPresentParams* pp, void* ud) -> std::int32_t {
            auto* e = static_cast<Case2Env*>(ud);
            e->trace.push_back(3);
            e->seen_ms = pp->multisample_type;
            e->seen_windowed = pp->windowed;
            e->seen_refresh = pp->fullscreen_refresh_rate_hz;
            assert(pp->multisample_quality == 0u);
            assert(pp->backbuffer_format == 22u);
            assert(pp->presentation_interval == 1u);
            return 0;
        };
        hooks.update_viewport_dimensions = [](void*, std::uint32_t w, std::uint32_t h, void* ud) {
            auto* e = static_cast<Case2Env*>(ud);
            e->trace.push_back(4);
            e->seen_vp_w = w;
            e->seen_vp_h = h;
        };
        hooks.restore_device = [](DisplayRequestState*, void* ud) -> std::uint8_t {
            static_cast<Case2Env*>(ud)->trace.push_back(5);
            return 1u;
        };
        hooks.set_window_mode = [](DisplayWindowRecord*, std::uint32_t w, std::uint32_t h,
                                   std::uint8_t fs, void* ud) {
            auto* e = static_cast<Case2Env*>(ud);
            e->trace.push_back(6);
            e->seen_wm_w = w;
            e->seen_wm_h = h;
            e->seen_wm_fs = fs;
        };
        hooks.set_viewport_size = [](DisplayRequestState*, std::uint32_t w, std::uint32_t h,
                                     void* ud) {
            auto* e = static_cast<Case2Env*>(ud);
            e->trace.push_back(7);
            e->seen_setvp_w = w;
            e->seen_setvp_h = h;
        };
        hooks.apply_device_defaults = [](DisplayRequestState*, void* ud) {
            static_cast<Case2Env*>(ud)->trace.push_back(8);
        };
        hooks.user_data = &env;

        assert(handle_display_request_case2(state, req, hooks));
        const std::vector<int> expected_trace{1, 2, 3, 4, 5, 6, 7, 8};
        assert(env.trace == expected_trace);
        assert(win.saved_left_0c == 120);
        assert(win.saved_top_10 == 80);
        assert(env.seen_ms == 8u);
        assert(env.seen_windowed == 0u);
        assert(env.seen_refresh == 60u);
        assert(env.seen_vp_w == 0x80000000u && env.seen_vp_h == 1080u);
        assert(env.seen_wm_w == 0x40000000u && env.seen_wm_h == 540u && env.seen_wm_fs == 1u);
        assert(env.seen_setvp_w == 0x40000000u && env.seen_setvp_h == 540u);
        assert(state.fullscreen_4bf == 1u);
        assert(state.primary_refresh_rate_24c == 60u);
        assert(state.primary_ratio_x_4a4 == 2.0f);
        assert(state.primary_ratio_y_4a8 == 2.0f);
        assert(state.primary_flag_4ba == 1u);
    }

    // 3. Fullscreen -> Windowed: skips GetWindowRect, maps out-of-range multisample (1 and 17)
    // to 0, reloads live adapter_refresh_rate_274 when fullscreen_1c == 0.
    {
        DisplayRequestState state{};
        state.fullscreen_4bf = 1u;
        state.adapter_refresh_rate_274 = 60u;

        DisplayRequestPayload req{};
        req.view_width_04 = 800u;
        req.view_height_08 = 600u;
        req.backbuffer_width_0c = 800u;
        req.backbuffer_height_10 = 600u;
        req.multisample_18 = 17u; // > 16 -> 0
        req.fullscreen_1c = 0u;
        req.flag_1d = 0u;

        struct MutEnv {
            DisplayRequestState* st = nullptr;
            int get_rect_calls = 0;
        } env{&state, 0};

        DisplayRequestCase2Hooks hooks{};
        hooks.get_window_rect = [](void*, DisplayWindowRect*, void* ud) -> std::int32_t {
            ++static_cast<MutEnv*>(ud)->get_rect_calls;
            return 1;
        };
        hooks.reset_device = [](void*, DisplayPresentParams* pp, void* ud) -> std::int32_t {
            assert(pp->multisample_type == 0u);
            assert(pp->windowed == 1u);
            assert(pp->fullscreen_refresh_rate_hz == 0u);
            static_cast<MutEnv*>(ud)->st->adapter_refresh_rate_274 = 144u;
            return 0;
        };
        hooks.restore_device = [](DisplayRequestState*, void*) -> std::uint8_t { return 1u; };
        hooks.user_data = &env;

        assert(handle_display_request_case2(state, req, hooks));
        assert(env.get_rect_calls == 0);
        assert(state.primary_refresh_rate_24c == 144u);
        assert(state.fullscreen_4bf == 0u);
        assert(state.primary_ratio_x_4a4 == 1.0f);
        assert(state.primary_ratio_y_4a8 == 1.0f);
    }

    // 4. First Reset failure: restores all 56 bytes of present_1b8 and calls
    // set_window_mode with requested width/height and OLD fullscreen_4bf.
    {
        DisplayRequestState state{};
        state.present_1b8.backbuffer_width = 640u;
        state.present_1b8.backbuffer_height = 480u;
        state.present_1b8.multisample_type = 2u;
        state.present_1b8.windowed = 0u;
        state.present_1b8.flags = 0x55aau;
        state.fullscreen_4bf = 1u;
        state.primary_view_width_23c = 640u;

        DisplayRequestPayload req{};
        req.view_width_04 = 1920u;
        req.view_height_08 = 1080u;
        req.backbuffer_width_0c = 1920u;
        req.backbuffer_height_10 = 1080u;
        req.multisample_18 = 4u;
        req.fullscreen_1c = 0u;

        struct FailResetEnv {
            std::uint32_t wm_w = 0;
            std::uint32_t wm_h = 0;
            std::uint8_t wm_fs = 99;
        } env;

        DisplayRequestCase2Hooks hooks{};
        hooks.reset_device = [](void*, DisplayPresentParams*, void*) -> std::int32_t {
            return -2005530520; // D3DERR_DEVICELOST (< 0)
        };
        hooks.set_window_mode = [](DisplayWindowRecord*, std::uint32_t w, std::uint32_t h,
                                   std::uint8_t fs, void* ud) {
            auto* e = static_cast<FailResetEnv*>(ud);
            e->wm_w = w;
            e->wm_h = h;
            e->wm_fs = fs;
        };
        hooks.user_data = &env;

        assert(!handle_display_request_case2(state, req, hooks));
        assert(state.present_1b8.backbuffer_width == 640u);
        assert(state.present_1b8.backbuffer_height == 480u);
        assert(state.present_1b8.multisample_type == 2u);
        assert(state.present_1b8.flags == 0x55aau);
        assert(state.primary_view_width_23c == 640u);
        assert(env.wm_w == 1920u && env.wm_h == 1080u && env.wm_fs == 1u);
    }

    // 5. restore_device failure: rolls back present_1b8, re-Resets, re-updates viewport
    // with restored backbuffer dimensions, and restores all 6 primary fields.
    {
        DisplayRequestState state{};
        state.present_1b8.backbuffer_width = 1024u;
        state.present_1b8.backbuffer_height = 768u;
        state.present_1b8.multisample_type = 4u;
        state.primary_view_width_23c = 1024u;
        state.primary_view_height_240 = 768u;
        state.primary_backbuffer_width_244 = 1024u;
        state.primary_backbuffer_height_248 = 768u;
        state.primary_refresh_rate_24c = 75u;
        state.primary_multisample_250 = 4u;
        state.fullscreen_4bf = 1u;

        DisplayRequestPayload req{};
        req.view_width_04 = 1920u;
        req.view_height_08 = 1080u;
        req.backbuffer_width_0c = 1920u;
        req.backbuffer_height_10 = 1080u;
        req.multisample_18 = 16u;
        req.fullscreen_1c = 1u;

        struct RollbackEnv {
            int reset_calls = 0;
            std::vector<std::uint32_t> vp_widths;
            std::vector<std::uint32_t> vp_heights;
            int set_wm_calls = 0;
        } env;

        DisplayRequestCase2Hooks hooks{};
        hooks.reset_device = [](void*, DisplayPresentParams* pp, void* ud) -> std::int32_t {
            auto* e = static_cast<RollbackEnv*>(ud);
            ++e->reset_calls;
            if (e->reset_calls == 2) {
                assert(pp->backbuffer_width == 1024u);
                assert(pp->backbuffer_height == 768u);
                assert(pp->multisample_type == 4u);
            }
            return 0;
        };
        hooks.update_viewport_dimensions = [](void*, std::uint32_t w, std::uint32_t h, void* ud) {
            auto* e = static_cast<RollbackEnv*>(ud);
            e->vp_widths.push_back(w);
            e->vp_heights.push_back(h);
        };
        hooks.restore_device = [](DisplayRequestState*, void*) -> std::uint8_t { return 0u; };
        hooks.set_window_mode = [](DisplayWindowRecord*, std::uint32_t, std::uint32_t, std::uint8_t,
                                   void* ud) { ++static_cast<RollbackEnv*>(ud)->set_wm_calls; };
        hooks.user_data = &env;

        assert(!handle_display_request_case2(state, req, hooks));
        assert(env.reset_calls == 2);
        assert(env.vp_widths.size() == 2 && env.vp_widths[0] == 1920u && env.vp_widths[1] == 1024u);
        assert(env.vp_heights.size() == 2 && env.vp_heights[0] == 1080u && env.vp_heights[1] == 768u);
        assert(env.set_wm_calls == 0);
        assert(state.primary_view_width_23c == 1024u);
        assert(state.primary_refresh_rate_24c == 75u);
        assert(state.primary_multisample_250 == 4u);
    }
}

void test_handle_display_request_case3() {
    // 1. Fast path when all 6 settings match.
    {
        DisplayRequestState state{};
        state.secondary_view_width_254 = 1280u;
        state.secondary_view_height_258 = 720u;
        state.secondary_backbuffer_width_25c = 1280u;
        state.secondary_backbuffer_height_260 = 720u;
        state.secondary_multisample_268 = 2u;
        state.fullscreen_4bf = 0u;
        state.secondary_ratio_x_4ac = 3.5f;
        state.secondary_ratio_y_4b0 = 4.5f;
        state.secondary_flag_4bb = 0u;

        DisplayRequestPayload req{};
        req.view_width_04 = 1280u;
        req.view_height_08 = 720u;
        req.backbuffer_width_0c = 1280u;
        req.backbuffer_height_10 = 720u;
        req.multisample_18 = 2u;
        req.fullscreen_1c = 0u;
        req.flag_1d = 1u;

        int calls = 0;
        DisplayRequestCase3Hooks hooks{};
        hooks.configure_secondary_window = [](DisplayWindowRecord*, std::uint32_t, std::uint32_t,
                                              std::uint8_t, void* ud) {
            ++*static_cast<int*>(ud);
        };
        hooks.user_data = &calls;

        assert(handle_display_request_case3(state, req, hooks));
        assert(calls == 0);
        assert(state.secondary_ratio_x_4ac == 3.5f);
        assert(state.secondary_ratio_y_4b0 == 4.5f);
        assert(state.secondary_flag_4bb == 1u);
    }

    // 2. Update triggered by fullscreen mismatch; verifies fullscreen_4bf is NOT
    // modified, refresh rate is copied from adapter_refresh_rate_274, and ratios
    // reload dimensions (including mutations done by configure_secondary_window).
    {
        DisplayWindowRecord win{};
        DisplayRequestState state{};
        state.secondary_view_width_254 = 640u;
        state.secondary_view_height_258 = 480u;
        state.secondary_backbuffer_width_25c = 640u;
        state.secondary_backbuffer_height_260 = 480u;
        state.secondary_multisample_268 = 4u;
        state.adapter_refresh_rate_274 = 120u;
        state.fullscreen_4bf = 0u;

        DisplayRequestPayload req{};
        req.view_width_04 = 640u;
        req.view_height_08 = 480u;
        req.backbuffer_width_0c = 640u;
        req.backbuffer_height_10 = 480u;
        req.multisample_18 = 4u;
        req.fullscreen_1c = 1u; // differs from fullscreen_4bf
        req.flag_1d = 1u;

        struct Case3Env {
            DisplayRequestState* st = nullptr;
            int calls = 0;
            std::uint32_t seen_w = 0;
            std::uint32_t seen_h = 0;
            std::uint8_t seen_fs = 0;
        } env{&state, 0, 0, 0, 0};

        DisplayRequestCase3Hooks hooks{};
        hooks.window_singleton = &win;
        hooks.configure_secondary_window = [](DisplayWindowRecord*, std::uint32_t w,
                                              std::uint32_t h, std::uint8_t fs, void* ud) {
            auto* e = static_cast<Case3Env*>(ud);
            ++e->calls;
            e->seen_w = w;
            e->seen_h = h;
            e->seen_fs = fs;
            // Mutate secondary dimensions to prove ratios reload from state.
            e->st->secondary_view_width_254 = 0xc0000000u;
            e->st->secondary_backbuffer_width_25c = 0x40000000u; // ratio 3.0f
            e->st->secondary_view_height_258 = 900u;
            e->st->secondary_backbuffer_height_260 = 450u;       // ratio 2.0f
        };
        hooks.user_data = &env;

        assert(handle_display_request_case3(state, req, hooks));
        assert(env.calls == 1);
        assert(env.seen_w == 640u && env.seen_h == 480u && env.seen_fs == 1u);
        assert(state.fullscreen_4bf == 0u); // deliberately not assigned
        assert(state.secondary_refresh_rate_264 == 120u);
        assert(state.secondary_ratio_x_4ac == 3.0f);
        assert(state.secondary_ratio_y_4b0 == 2.0f);
        assert(state.secondary_flag_4bb == 1u);
    }
}

void test_exe_entry() {
    assert(exe_entry() == 0);

    int tag = -42;
    ExeEntryHooks hooks{};
    hooks.cor_exe_main = [](void* ud) -> std::int32_t { return *static_cast<int*>(ud); };
    hooks.user_data = &tag;
    assert(exe_entry(hooks) == -42);

    tag = 7;
    assert(exe_entry(hooks) == 7);
}

void test_run_application_entry() {
    // 1. Mutex ERROR_ALREADY_EXISTS -> closes handle, keeps closed handle in global, returns -2.
    {
        int mutex_obj = 1;
        void* closed_handle = nullptr;
        struct CloseEnv {
            void* mutex = nullptr;
            void** closed = nullptr;
        } env{&mutex_obj, &closed_handle};

        ApplicationEntryGlobals globals{};
        ApplicationEntryHooks hooks{};
        hooks.create_mutex_a = [](void* sec, std::int32_t own, const char* name, void* ud) -> void* {
            assert(sec == nullptr && own == 1 && std::strcmp(name, kApplicationMutexName) == 0);
            return static_cast<CloseEnv*>(ud)->mutex;
        };
        hooks.get_last_error = [](void*) -> std::uint32_t {
            return kApplicationErrorAlreadyExists;
        };
        hooks.close_handle = [](void* h, void* ud) -> std::int32_t {
            *static_cast<CloseEnv*>(ud)->closed = h;
            return 1;
        };
        hooks.user_data = &env;

        assert(run_application_entry(nullptr, nullptr, "", 1, globals, hooks) == -2);
        assert(globals.mutex_handle_c0d610 == &mutex_obj);
        assert(closed_handle == &mutex_obj);
    }

    // 2. QPF failure -> MessageBoxA("Error", timer msg, 0x10), mutex not closed, returns -1.
    {
        int mutex_obj = 2;
        struct QpfEnv {
            void* mutex = nullptr;
            int close_calls = 0;
            int msgbox_calls = 0;
        } env{&mutex_obj, 0, 0};

        ApplicationEntryGlobals globals{};
        ApplicationEntryHooks hooks{};
        hooks.create_mutex_a = [](void*, std::int32_t, const char*, void* ud) -> void* {
            return static_cast<QpfEnv*>(ud)->mutex;
        };
        hooks.get_last_error = [](void*) -> std::uint32_t { return 0u; };
        hooks.close_handle = [](void*, void* ud) -> std::int32_t {
            ++static_cast<QpfEnv*>(ud)->close_calls;
            return 1;
        };
        hooks.query_performance_frequency = [](std::int64_t*, void*) -> std::int32_t { return 0; };
        hooks.message_box_a = [](void* hwnd, const char* text, const char* caption,
                                 std::uint32_t flags, void* ud) -> std::int32_t {
            assert(hwnd == nullptr);
            assert(std::strcmp(caption, kApplicationTimerErrorCaption) == 0);
            assert(std::strcmp(text, kApplicationTimerErrorMessage) == 0);
            assert(flags == kApplicationMessageBoxErrorFlags);
            ++static_cast<QpfEnv*>(ud)->msgbox_calls;
            return 1;
        };
        hooks.user_data = &env;

        assert(run_application_entry(nullptr, nullptr, "", 1, globals, hooks) == -1);
        assert(env.close_calls == 0);
        assert(env.msgbox_calls == 1);
        assert(globals.mutex_handle_c0d610 == &mutex_obj);
    }

    // 3. Stage missing packfile -> assigns 29-char UTF-16 message, shows MessageBoxW,
    // frees caption, message, and heap command line in exact order, returns -1.
    {
        ApplicationStageObject stage{};
        int messages_obj = 0;
        int svc_storage = 0;
        char16_t heap_msg[32]{};
        char16_t heap_cap[16]{};
        char heap_cmd[32]{};

        struct StageFailEnv {
            ApplicationEntryGlobals* globals = nullptr;
            ApplicationStageObject* stage = nullptr;
            void* messages = nullptr;
            void* svc_mem = nullptr;
            char16_t* heap_msg = nullptr;
            char16_t* heap_cap = nullptr;
            char* heap_cmd = nullptr;
            std::vector<void*> freed;
            int msgbox_w_calls = 0;
            int init_once_calls = 0;
            int assign_error_calls = 0;
            std::string transformed_cmd;
        } env{nullptr, &stage, &messages_obj, &svc_storage, heap_msg, heap_cap, heap_cmd, {}, 0, 0,
              0, {}};

        ApplicationEntryGlobals globals{};
        env.globals = &globals;

        ApplicationEntryHooks hooks{};
        hooks.create_mutex_a = [](void*, std::int32_t, const char*, void*) -> void* {
            return reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x100u));
        };
        hooks.get_last_error = [](void*) -> std::uint32_t { return 0u; };
        hooks.query_performance_frequency = [](std::int64_t* out, void*) -> std::int32_t {
            *out = 3000000;
            return 1;
        };
        hooks.get_current_thread_id = [](void*) -> std::uint32_t { return 4242u; };
        hooks.initialize_once_452d30 = [](void* ud) {
            auto* e = static_cast<StageFailEnv*>(ud);
            assert(e->globals->init_once_flag_c0d428 == 1u); // set BEFORE call
            ++e->init_once_calls;
        };
        hooks.construct_command_string = [](WorkerNarrowText* out, const char* cmd, void* ud) {
            auto* e = static_cast<StageFailEnv*>(ud);
            const std::size_t len = std::strlen(cmd);
            std::memcpy(e->heap_cmd, cmd, len + 1u);
            out->heap_buf = e->heap_cmd;
            out->length = static_cast<std::uint32_t>(len);
            out->capacity = 31u; // >= 16 -> heap
        };
        hooks.allocate_bytes = [](std::size_t bytes, void* ud) -> void* {
            assert(bytes == kApplicationServiceAllocBytes);
            return static_cast<StageFailEnv*>(ud)->svc_mem;
        };
        hooks.construct_service_48ce90 = [](void* p, void*) -> void* { return p; };
        hooks.ensure_stage_5cfbe0 = [](void* ud) {
            auto* e = static_cast<StageFailEnv*>(ud);
            e->globals->stage_bfcd2c = e->stage;
        };
        hooks.check_stage_560310 = [](ApplicationStageObject*, void*) -> bool { return false; };
        hooks.assign_stage_error_44f9b0 = [](WorkerWideText*, const char16_t* text,
                                             std::uint32_t count, void* ud) {
            assert(count == kApplicationMissingPackfileLength);
            assert(text[0] == u'F' && text[28] == u'!');
            ++static_cast<StageFailEnv*>(ud)->assign_error_calls;
        };
        hooks.copy_stage_error_44fb30 = [](WorkerWideText* dst, const WorkerWideText*,
                                           std::uint32_t off, std::uint32_t count, void* ud) {
            assert(off == 0u && count == 0xffffffffu);
            auto* e = static_cast<StageFailEnv*>(ud);
            e->heap_msg[0] = u'M';
            e->heap_msg[1] = u'\0';
            dst->heap_buf = e->heap_msg;
            dst->length = 1u;
            dst->capacity = 16u;
        };
        hooks.get_messages_6d86bb = [](void* ud) -> void* {
            return static_cast<StageFailEnv*>(ud)->messages;
        };
        hooks.messages_get_title_slot0c = [](void*, std::int32_t flag,
                                             void*) -> const char16_t* {
            assert(flag == 1);
            return u"Riff Racer";
        };
        hooks.construct_wide_44f490 = [](WorkerWideText* out, const char16_t*, void* ud) {
            auto* e = static_cast<StageFailEnv*>(ud);
            e->heap_cap[0] = u'C';
            e->heap_cap[1] = u'\0';
            out->heap_buf = e->heap_cap;
            out->length = 1u;
            out->capacity = 12u;
        };
        hooks.message_box_w = [](void* hwnd, const char16_t* msg, const char16_t* cap,
                                 std::uint32_t flags, void* ud) -> std::int32_t {
            assert(hwnd == nullptr && msg[0] == u'M' && cap[0] == u'C' && flags == 0x10u);
            ++static_cast<StageFailEnv*>(ud)->msgbox_w_calls;
            return 1;
        };
        hooks.deallocate_bytes = [](void* ptr, void* ud) {
            static_cast<StageFailEnv*>(ud)->freed.push_back(ptr);
        };
        hooks.user_data = &env;

        assert(run_application_entry(nullptr, nullptr, "-TestFlag --VERBOSE", 5, globals, hooks) ==
               -1);
        assert(globals.qpc_frequency_c00b48 == 3000000);
        assert(globals.qpc_freq_per_us_c00b50 == 3.0);
        assert(globals.main_thread_id_bfcc3c == 4242u);
        assert(globals.service_bfcc2c == &svc_storage);
        assert(env.init_once_calls == 1);
        assert(env.assign_error_calls == 1);
        assert(env.msgbox_w_calls == 1);
        assert(std::strcmp(heap_cmd, "-testflag --verbose") == 0);
        assert(env.freed.size() == 3u);
        assert(env.freed[0] == heap_cap);
        assert(env.freed[1] == heap_msg);
        assert(env.freed[2] == heap_cmd);
    }

    // 4. Graphics start failure -> invokes services->slot40()->slot00() and returns -1.
    {
        ApplicationStageObject stage{};
        stage.directory_18.inline_buf[0] = u'D';
        stage.directory_18.inline_buf[1] = u'\0';
        ApplicationGraphicsObject gfx{};
        ApplicationLifetimeState services{};
        int handler_obj = 0;

        struct GfxFailEnv {
            ApplicationEntryGlobals* globals = nullptr;
            ApplicationStageObject* stage = nullptr;
            ApplicationGraphicsObject* gfx = nullptr;
            ApplicationLifetimeState* services = nullptr;
            void* handler = nullptr;
            int dll_dir_calls = 0;
            int err_handler_invoked = 0;
        } env{nullptr, &stage, &gfx, &services, &handler_obj, 0, 0};

        ApplicationEntryGlobals globals{};
        globals.init_once_flag_c0d428 = 1u; // skip one-time init
        globals.service_bfcc2c = &handler_obj; // skip service alloc
        env.globals = &globals;

        ApplicationEntryHooks hooks{};
        hooks.query_performance_frequency = [](std::int64_t* out, void*) -> std::int32_t {
            *out = 1000000;
            return 1;
        };
        hooks.initialize_lifetime_service_44ebe0 = [](void* ud) {
            auto* e = static_cast<GfxFailEnv*>(ud);
            e->globals->services_bfcbbc = e->services;
        };
        hooks.ensure_stage_5cfbe0 = [](void* ud) {
            auto* e = static_cast<GfxFailEnv*>(ud);
            e->globals->stage_bfcd2c = e->stage;
        };
        hooks.check_stage_560310 = [](ApplicationStageObject*, void*) -> bool { return true; };
        hooks.set_dll_directory_w = [](const char16_t* p, void* ud) -> std::int32_t {
            assert(p[0] == u'D');
            ++static_cast<GfxFailEnv*>(ud)->dll_dir_calls;
            return 1;
        };
        hooks.check_startup_510f30 = [](void*) -> bool { return true; };
        hooks.ensure_graphics_5cfb60 = [](void* ud) {
            auto* e = static_cast<GfxFailEnv*>(ud);
            e->globals->graphics_bfcc44 = e->gfx;
        };
        hooks.start_graphics_4a0480 = [](ApplicationGraphicsObject*, void*, const char*,
                                         std::int32_t, void*) -> bool { return false; };
        hooks.services_get_error_handler_slot40 = [](ApplicationLifetimeState*,
                                                     void* ud) -> void* {
            return static_cast<GfxFailEnv*>(ud)->handler;
        };
        hooks.error_handler_invoke_slot00 = [](void* h, void* ud) {
            auto* e = static_cast<GfxFailEnv*>(ud);
            assert(h == e->handler);
            ++e->err_handler_invoked;
        };
        hooks.user_data = &env;

        assert(run_application_entry(nullptr, nullptr, "", 1, globals, hooks) == -1);
        assert(env.dll_dir_calls == 1);
        assert(env.err_handler_invoked == 1);
    }

    // 5. Full happy path: runs 2 frames (WAIT_TIMEOUT & WAIT_FAILED), exits loop on
    // WAIT_OBJECT_0, signals events[0] then events[1], joins worker with INFINITE,
    // shuts down graphics, and returns 0.
    {
        ApplicationStageObject stage{};
        ApplicationGraphicsObject gfx{};
        int ev0 = 10, ev1 = 20, worker_h = 30, inst = 40;
        gfx.events_460[0] = &ev0;
        gfx.events_460[1] = &ev1;
        ApplicationLifetimeState services{};
        ApplicationWorkerHandle worker{};
        worker.thread_handle_08 = &worker_h;

        struct HappyEnv {
            ApplicationEntryGlobals* globals = nullptr;
            ApplicationStageObject* stage = nullptr;
            ApplicationGraphicsObject* gfx = nullptr;
            ApplicationLifetimeState* services = nullptr;
            ApplicationWorkerHandle* worker = nullptr;
            int poll_count = 0;
            int frames = 0;
            int pumps = 0;
            std::vector<void*> signaled_events;
            std::uint32_t final_wait_timeout = 0;
            int shutdown_calls = 0;
            std::string seen_gfx_cmd;
        } env{nullptr, &stage, &gfx, &services, &worker, 0, 0, 0, {}, 0, 0, {}};

        ApplicationEntryGlobals globals{};
        globals.init_once_flag_c0d428 = 1u;
        globals.service_bfcc2c = &inst;
        env.globals = &globals;

        ApplicationEntryHooks hooks{};
        hooks.query_performance_frequency = [](std::int64_t* out, void*) -> std::int32_t {
            *out = 2000000;
            return 1;
        };
        hooks.initialize_lifetime_service_44ebe0 = [](void* ud) {
            auto* e = static_cast<HappyEnv*>(ud);
            e->globals->services_bfcbbc = e->services;
        };
        hooks.ensure_stage_5cfbe0 = [](void* ud) {
            auto* e = static_cast<HappyEnv*>(ud);
            e->globals->stage_bfcd2c = e->stage;
        };
        hooks.check_stage_560310 = [](ApplicationStageObject*, void*) -> bool { return true; };
        hooks.check_startup_510f30 = [](void*) -> bool { return true; };
        hooks.ensure_graphics_5cfb60 = [](void* ud) {
            auto* e = static_cast<HappyEnv*>(ud);
            e->globals->graphics_bfcc44 = e->gfx;
        };
        hooks.start_graphics_4a0480 = [](ApplicationGraphicsObject*, void* instance,
                                         const char* cmd, std::int32_t show, void* ud) -> bool {
            assert(instance != nullptr && show == 10);
            static_cast<HappyEnv*>(ud)->seen_gfx_cmd = cmd;
            return true;
        };
        hooks.ensure_worker_5cfb10 = [](void* ud) {
            auto* e = static_cast<HappyEnv*>(ud);
            e->globals->worker_bfccfc = e->worker;
        };
        hooks.worker_start_slot04 = [](ApplicationWorkerHandle* w, std::int32_t arg, void*) -> bool {
            assert(arg == 0);
            assert(w->command_line_10 != nullptr && std::strcmp(w->command_line_10, "-nosound") == 0);
            return true;
        };
        hooks.pump_messages_48ce10 = [](void* ud) { ++static_cast<HappyEnv*>(ud)->pumps; };
        hooks.wait_for_single_object = [](void* h, std::uint32_t timeout, void* ud) -> std::uint32_t {
            auto* e = static_cast<HappyEnv*>(ud);
            assert(h == e->worker->thread_handle_08);
            if (timeout == 0xffffffffu) {
                e->final_wait_timeout = timeout;
                return 0u;
            }
            assert(timeout == 0u);
            ++e->poll_count;
            if (e->poll_count == 1) {
                return 0x102u; // WAIT_TIMEOUT -> runs frame 1
            }
            if (e->poll_count == 2) {
                return 0xffffffffu; // WAIT_FAILED -> still runs frame 2
            }
            return 0u; // WAIT_OBJECT_0 -> exits loop
        };
        hooks.run_frame_4a0af0 = [](ApplicationGraphicsObject*, void* ud) {
            ++static_cast<HappyEnv*>(ud)->frames;
        };
        hooks.set_event = [](void* ev, void* ud) -> std::int32_t {
            static_cast<HappyEnv*>(ud)->signaled_events.push_back(ev);
            return 1;
        };
        hooks.shutdown_graphics_4a08e0 = [](ApplicationGraphicsObject* g, void* ud) {
            auto* e = static_cast<HappyEnv*>(ud);
            assert(g == e->gfx && g->stop_ba0 == 1u);
            ++e->shutdown_calls;
        };
        hooks.user_data = &env;

        assert(run_application_entry(&inst, nullptr, "-NoSound", 10, globals, hooks) == 0);
        assert(env.seen_gfx_cmd == "-nosound");
        assert(env.pumps == 3);
        assert(env.frames == 2);
        assert(gfx.stop_ba0 == 1u);
        assert(env.signaled_events.size() == 2u);
        assert(env.signaled_events[0] == &ev0);
        assert(env.signaled_events[1] == &ev1);
        assert(env.final_wait_timeout == 0xffffffffu);
        assert(env.shutdown_calls == 1);
    }
}

void test_destroy_worker_queue_record40_range() {
    struct FreeLog {
        std::vector<void*> freed;
    } log{};
    WorkerRecord40DestroyHooks hooks{};
    hooks.deallocate_text = [](void* ptr, void* ud) {
        static_cast<FreeLog*>(ud)->freed.push_back(ptr);
    };
    hooks.user_data = &log;

    // 1. Empty ranges (null and non-null equal pointers) perform no work.
    destroy_worker_queue_record40_range(nullptr, nullptr, hooks);
    assert(log.freed.empty());

    WorkerQueuedRecord40 recs[6]{};
    auto fill_record = [](WorkerQueuedRecord40& r,
                          std::uint32_t cap,
                          std::uint32_t len,
                          std::uint8_t fill_byte,
                          void* heap_ptr,
                          std::uint32_t tag) {
        std::memset(r.text.buffer, fill_byte, sizeof(r.text.buffer));
        if (heap_ptr != nullptr) {
            std::memcpy(r.text.buffer, &heap_ptr, sizeof(heap_ptr));
        }
        r.text.length = len;
        r.text.capacity = cap;
        r.field_18 = tag + 1u;
        r.second_1c = tag + 2u;
        r.first_20 = tag + 3u;
        r.field_24 = tag + 4u;
    };

    auto* ptr_a = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x10001000u));
    auto* ptr_b = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x20002000u));
    auto* ptr_c = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x30003000u));
    auto* guard_ptr = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x40004000u));

    // recs[0] and recs[5] are guards outside [first, last).
    fill_record(recs[0], 32u, 18u, 0xA0u, guard_ptr, 0x100u);
    fill_record(recs[1], 15u, 5u, 0xA1u, nullptr, 0x200u);          // inline (capacity < 16)
    fill_record(recs[2], 16u, 16u, 0xA2u, ptr_a, 0x300u);           // heap boundary (capacity == 16)
    fill_record(recs[3], 0u, 3u, 0xA3u, nullptr, 0x400u);           // inline (capacity == 0)
    fill_record(recs[4], 0xffffffffu, 25u, 0xA4u, ptr_b, 0x500u);   // unsigned >= 16 (high bit set)
    fill_record(recs[5], 64u, 20u, 0xA5u, ptr_c, 0x600u);

    const WorkerQueuedRecord40 guard0_before = recs[0];
    const WorkerQueuedRecord40 guard5_before = recs[5];

    destroy_worker_queue_record40_range(&recs[1], &recs[1], hooks);
    assert(log.freed.empty());
    assert(recs[1].text.length == 5u && recs[1].text.buffer[0] == 0xA1u);

    destroy_worker_queue_record40_range(&recs[1], &recs[5], hooks);
    assert(log.freed.size() == 2u);
    assert(log.freed[0] == ptr_a);
    assert(log.freed[1] == ptr_b);

    // Guards completely untouched.
    assert(std::memcmp(&recs[0], &guard0_before, sizeof(WorkerQueuedRecord40)) == 0);
    assert(std::memcmp(&recs[5], &guard5_before, sizeof(WorkerQueuedRecord40)) == 0);

    // Visited records have capacity=15, length=0, buffer[0]=0; buffer[1..15] and +0x18..+0x27 preserved.
    for (int i = 1; i <= 4; ++i) {
        assert(recs[i].text.capacity == 15u);
        assert(recs[i].text.length == 0u);
        assert(recs[i].text.buffer[0] == 0u);
        const std::uint32_t expected_tag = static_cast<std::uint32_t>((i + 1) * 0x100u);
        assert(recs[i].field_18 == expected_tag + 1u);
        assert(recs[i].second_1c == expected_tag + 2u);
        assert(recs[i].first_20 == expected_tag + 3u);
        assert(recs[i].field_24 == expected_tag + 4u);
    }
    for (std::size_t b = 1u; b < sizeof(recs[1].text.buffer); ++b) {
        assert(recs[1].text.buffer[b] == 0xA1u);
        assert(recs[3].text.buffer[b] == 0xA3u);
    }
    for (std::size_t b = sizeof(void*); b < sizeof(recs[2].text.buffer); ++b) {
        assert(recs[2].text.buffer[b] == 0xA2u);
        assert(recs[4].text.buffer[b] == 0xA4u);
    }

    // 2. Default ::operator delete path frees real heap allocation cleanly.
    WorkerQueuedRecord40 live{};
    void* real_buf = ::operator new(32u);
    std::memcpy(live.text.buffer, &real_buf, sizeof(real_buf));
    live.text.capacity = 31u;
    live.text.length = 17u;
    destroy_worker_queue_record40_range(&live, &live + 1);
    assert(live.text.capacity == 15u && live.text.length == 0u && live.text.buffer[0] == 0u);
}

} // namespace

int main() {
    test_worker_request();
    test_clear_record_range();
    test_clear_reference_range();
    test_reset_worker_record();
    test_reset_worker_slot();
    test_dispatch_queue_record();
    test_collect_slot();
    test_flush_slot();
    test_prepare_and_stop_cleanup_linked();
    test_worker_dispatch();
    test_destroy_and_delete_worker_thread();
    test_start_worker_thread();
    test_create_application_worker();
    test_construct_worker_state();
    test_construct_worker_embedded();
    test_construct_resource_name_handle();
    test_set_worker_resource_handle();
    test_update_worker_resource_states();
    test_construct_worker_view();
    test_release_worker_view();
    test_copy_and_destroy_worker_view_pointer_range();
    test_worker_view_pointer_vector_reallocate_and_release();
    test_worker_view_pivot_order();
    test_worker_view_heap_and_small_sort();
    test_worker_byte_vector_lifecycle();
    test_worker_narrow_string_helpers();
    test_worker_record12_lifecycle();
    test_worker_pair_vector_reallocate();
    test_worker_opaque_record_ranges();
    test_worker_opaque_record_reallocations();
    test_record12_initializers();
    test_record12_range_copies();
    test_record12_growth_and_vector_lifecycle();
    test_nested_vector12_and_pair_copy();
    test_worker_record64_and_bank_reserve();
    test_worker_pair_pointer_and_quad_vectors();
    test_update_worker_resource_parameter();
    test_initialize_worker_view_owner();
    test_application_worker_lifecycle();
    test_worker_frame_step();
    test_process_worker_queue();
    test_create_secondary_worker_thread();
    test_show_worker_wide_service_error();
    test_append_opaque_record12();
    test_record68_reallocate_and_request_buffers_ensure();
    test_prepare_and_resize_request_resources();
    test_cleanup_and_dispatch_worker_request();
    test_copy_construct_worker_record12_range();
    test_worker_view_pointer_sort();
    test_construct_worker_view_resource();
    test_initialize_worker_resource_paths();
    test_initialize_worker_resources();
    test_worker_frame_update_and_reset_buffers();
    test_run_application_worker();
    test_handle_display_request_case2();
    test_handle_display_request_case3();
    test_exe_entry();
    test_run_application_entry();
    test_destroy_worker_queue_record40_range();
    std::printf("test-worker: all 97 consolidated worker routines passed\n");
    return 0;
}
