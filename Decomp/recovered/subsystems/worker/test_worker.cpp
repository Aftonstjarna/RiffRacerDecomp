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
    std::printf("test-worker: all 10 consolidated worker routines passed\n");
    return 0;
}
