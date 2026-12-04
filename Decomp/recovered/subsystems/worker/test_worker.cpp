#include "worker.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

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
    std::printf("test-worker: all 20 consolidated worker routines passed\n");
    return 0;
}
