#include "decode_worker.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace rr::recovered::decode_worker;

struct ThreadTestEnv {
    std::vector<std::string> events;
    DecodeWorkerThread* deleted = nullptr;
};

void hook_thread_cleanup(DecodeWorkerThread* w, void* user_data) {
    auto* env = static_cast<ThreadTestEnv*>(user_data);
    env->events.push_back("cleanup");
    w->stop = 1;
}

void hook_thread_delete(void* block, void* user_data) {
    auto* env = static_cast<ThreadTestEnv*>(user_data);
    env->events.push_back("delete");
    env->deleted = static_cast<DecodeWorkerThread*>(block);
}

void test_worker_thread_deleting_destructor() {
    ThreadTestEnv env{};
    WorkerThreadHooks hooks{&hook_thread_cleanup, &hook_thread_delete, &env};

    DecodeWorkerThread w{};
    w.priority = 5;
    DecodeWorkerThread* ret = scalar_deleting_destructor(&w, 0xfeu, hooks);
    assert(ret == &w);
    assert(w.stop == 1);
    assert(env.events == (std::vector<std::string>{"cleanup"}));
    assert(env.deleted == nullptr);

    env.events.clear();
    w.stop = 0;
    ret = scalar_deleting_destructor(&w, 1u, hooks);
    assert(ret == &w);
    assert(w.stop == 1);
    assert(env.events == (std::vector<std::string>{"cleanup", "delete"}));
    assert(env.deleted == &w);
}

struct DecoderEnv {
    std::vector<std::string> events;
    std::unique_ptr<AudioDecoder> owned;
    bool fail_alloc = false;
    int init_result = 1;
    void* seen_context = nullptr;
    std::uint8_t* seen_table_before_clear = nullptr;

    std::uint32_t mutate_stream_flags = 0;
    std::uint32_t mutate_meta_state = 0;
    bool mutate_meta = false;
};

AudioDecoder* hook_alloc(std::size_t bytes, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    assert(bytes == sizeof(AudioDecoder));
    env->events.push_back("alloc");
    if (env->fail_alloc) {
        return nullptr;
    }
    env->owned = std::make_unique<AudioDecoder>();
    std::memset(static_cast<void*>(env->owned.get()), 0xAA, sizeof(AudioDecoder));
    return env->owned.get();
}

void hook_dealloc(void* block, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    assert(block == env->owned.get());
    env->events.push_back("dealloc");
    env->owned.reset();
}

void hook_construct(AudioDecoder* decoder, void* context, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    env->events.push_back("construct");
    env->seen_context = context;
    decoder->stream_flags = 0;
    decoder->format_state.format_id = 3;
    decoder->format_state.flags = 0;
    decoder->last_error = 0;
    decoder->metadata_state = 1u;
    decoder->name_storage[0] = 't';
    decoder->metadata_structure[0] = 'm';
}

int hook_initialize(AudioDecoder*, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    env->events.push_back("initialize");
    return env->init_result;
}

void hook_destroy(AudioDecoder*, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    env->events.push_back("destroy");
}

void hook_report_note(const char* message, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    assert(std::strcmp(message, kDisablingFormatsNote) == 0);
    // Report must fire before memset clears format_table.
    assert(env->owned == nullptr || env->owned->format_state.format_table[0] != 0);
    env->events.push_back("note");
}

void hook_clear_table(void* dst, int value, std::size_t bytes, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    env->events.push_back("clear_table");
    std::memset(dst, value, bytes);
}

void hook_decode_meta(AudioDecoder* decoder, void* user_data) {
    auto* env = static_cast<DecoderEnv*>(user_data);
    env->events.push_back("decode_meta");
    if (env->mutate_meta) {
        decoder->stream_flags = env->mutate_stream_flags;
        decoder->metadata_state = env->mutate_meta_state;
    }
}

void test_decoder_lifecycle_and_methods() {
    DecoderEnv env{};
    DecoderFactoryHooks fhooks{
        &hook_alloc, &hook_dealloc, &hook_construct, &hook_initialize, &hook_destroy, &env};
    DecoderResetHooks rhooks{&hook_report_note, &hook_clear_table, &env};
    NameBufferHooks nhooks{&hook_decode_meta, &env};

    int ctx_tag = 42;

    // 1. Not ready -> nullptr, no alloc.
    assert(create_audio_decoder(&ctx_tag, 0u, fhooks) == nullptr);
    assert(env.events.empty());

    // 2. Alloc failure -> nullptr.
    env.fail_alloc = true;
    assert(create_audio_decoder(&ctx_tag, 1u, fhooks) == nullptr);
    assert(env.events == (std::vector<std::string>{"alloc"}));

    // 3. Init failure (!= 1) -> destroy + dealloc + nullptr.
    env.events.clear();
    env.fail_alloc = false;
    env.init_result = 0;
    assert(create_audio_decoder(&ctx_tag, 1u, fhooks) == nullptr);
    assert(env.events == (std::vector<std::string>{"alloc", "construct", "initialize", "destroy", "dealloc"}));

    // 4. Success -> created == 1, neighboring fields untouched, then reset + get_name_buffers.
    env.events.clear();
    env.init_result = 1;
    AudioDecoder* decoder = create_audio_decoder(&ctx_tag, 2u, fhooks);
    assert(decoder != nullptr);
    assert(env.seen_context == &ctx_tag);
    assert(decoder->created == 1u);
    assert(decoder->unknown_6EB8[0] == 0xAA);
    assert(decoder->format_state.format_table[0] == 0xAA);

    assert(reset_format_state(nullptr, rhooks) == -1);
    env.events.clear();
    assert(reset_format_state(decoder, rhooks) == 0);
    assert(env.events == (std::vector<std::string>{"note", "clear_table"}));
    assert(decoder->format_state.format_table[0] == 0);
    assert(decoder->format_state.format_table[0xEF] == 0);
    assert(decoder->unknown_6EB8[0] == 0xAA);
    assert(decoder->last_error == 0);

    // Quiet bit set (0x20) skips note.
    env.events.clear();
    decoder->format_state.flags = 0x20u;
    decoder->format_state.format_table[0] = 0x55;
    assert(reset_format_state(decoder, rhooks) == 0);
    assert(env.events == (std::vector<std::string>{"clear_table"}));
    assert(decoder->format_state.format_table[0] == 0);

    // get_name_buffers: zeroes out-ptrs even on null decoder.
    void* primary = reinterpret_cast<void*>(0x1234);
    void* meta = reinterpret_cast<void*>(0x5678);
    assert(get_name_buffers(nullptr, &primary, &meta, nhooks) == -1);
    assert(primary == nullptr && meta == nullptr);

    // Nonzero metadata_state with helper mutating stream_flags and metadata_state.
    env.events.clear();
    env.mutate_meta = true;
    env.mutate_stream_flags = 0x00000102u;
    env.mutate_meta_state = 0xabcdef01u;
    decoder->metadata_state = 1u;
    assert(get_name_buffers(decoder, &primary, &meta, nhooks) == 0);
    assert(env.events == (std::vector<std::string>{"decode_meta"}));
    assert(primary == decoder->name_storage);
    assert(meta == decoder->metadata_structure);
    assert(decoder->metadata_state == 0xabcdef02u);

    // Subsequent call sees (metadata_state & 3) == 2 (bit 1 set), still refreshes;
    // when bit 0 & bit 1 both clear, returns early without helper.
    env.events.clear();
    decoder->metadata_state = 0x100u;
    primary = reinterpret_cast<void*>(1);
    meta = reinterpret_cast<void*>(1);
    assert(get_name_buffers(decoder, &primary, &meta, nhooks) == 0);
    assert(primary == nullptr && meta == nullptr);
    assert(env.events.empty());
}

struct NameStateUpdateEnv {
    std::vector<std::string> events;
    int step_calls = 0;
    int steps_before_ready = 1;
    std::int32_t step_status = 0;
    std::int32_t fail_on_step = -1;
    bool set_abort_in_step = false;
    std::uint32_t prepare_6cd8 = 0;
    std::uint32_t prepare_6ce0 = 0;
    bool mutate_in_prepare = false;
    std::uint32_t finalize_6cdc = 0;
    std::uint32_t finalize_6ce0 = 0;
    bool mutate_in_finalize = false;
};

std::int32_t hook_step_state(AudioDecoder* decoder, void* user_data) {
    auto* env = static_cast<NameStateUpdateEnv*>(user_data);
    ++env->step_calls;
    env->events.push_back("step");
    assert(decoder->state_6ce0 == 0u);
    assert(decoder->state_6f6c == 0u);
    if (env->fail_on_step == env->step_calls) {
        return env->step_status;
    }
    if (env->step_calls >= env->steps_before_ready) {
        decoder->state_6d04 = 1u;
        if (env->set_abort_in_step) {
            decoder->state_0004 = 1u;
        }
    }
    return 0;
}

void hook_prepare_output(AudioDecoder* decoder, void* user_data) {
    auto* env = static_cast<NameStateUpdateEnv*>(user_data);
    env->events.push_back("prepare");
    if (env->mutate_in_prepare) {
        decoder->state_6cd8 = env->prepare_6cd8;
        decoder->state_6ce0 = env->prepare_6ce0;
    }
}

void hook_finalize_state(AudioDecoder* decoder, void* user_data) {
    auto* env = static_cast<NameStateUpdateEnv*>(user_data);
    env->events.push_back("finalize");
    assert(decoder->state_6d08 == 0u);
    assert(decoder->state_6d04 == 0u);
    if (env->mutate_in_finalize) {
        decoder->state_6cdc = env->finalize_6cdc;
        decoder->state_6ce0 = env->finalize_6ce0;
    }
}

void test_update_name_state() {
    NameStateUpdateEnv env{};
    NameStateUpdateHooks hooks{&hook_step_state, &hook_prepare_output, &hook_finalize_state, &env};

    // 1. Null decoder zeroes out_secondary (leaves out_primary untouched) and returns -1.
    std::uint32_t out_primary = 0x11223344u;
    std::uint32_t out_secondary = 0x55667788u;
    assert(update_name_state(nullptr, &out_primary, &out_secondary, hooks) == -1);
    assert(out_primary == 0x11223344u);
    assert(out_secondary == 0u);
    assert(env.events.empty());

    // Null out_secondary on null decoder also succeeds safely.
    assert(update_name_state(nullptr, nullptr, nullptr, hooks) == -1);

    AudioDecoder decoder{};

    // 2. Unsigned comparison: state_6ce4 < state_6d00 returns 0xe without zeroing state_6ce0/6f6c.
    decoder.state_6ce4 = 0x7fffffffu;
    decoder.state_6d00 = 0x80000000u;
    decoder.state_6ce0 = 99u;
    decoder.state_6f6c = 88u;
    out_primary = 0xaaaaaaaaU;
    out_secondary = 0xbbbbbbbbU;
    assert(update_name_state(&decoder, &out_primary, &out_secondary, hooks) ==
           kNameStateInsufficientBufferStatus);
    assert(out_primary == 0xaaaaaaaaU);
    assert(out_secondary == 0u);
    assert(decoder.state_6ce0 == 99u);
    assert(decoder.state_6f6c == 88u);
    assert(env.events.empty());

    // 3. step_state negative status propagates immediately without clearing state_0004.
    decoder.state_6ce4 = 0x80000000u;
    decoder.state_6d00 = 0x80000000u;
    decoder.state_6d04 = 0u;
    decoder.state_0004 = 7u;
    env.step_calls = 0;
    env.steps_before_ready = 5;
    env.fail_on_step = 2;
    env.step_status = -42;
    assert(update_name_state(&decoder, &out_primary, &out_secondary, hooks) == -42);
    assert(env.events == (std::vector<std::string>{"step", "step"}));
    assert(decoder.state_6ce0 == 0u);
    assert(decoder.state_6f6c == 0u);
    assert(decoder.state_0004 == 7u);
    assert(out_primary == 0xaaaaaaaaU);

    // 4. Multi-iteration step loop ends with state_0004 != 0 -> clears state_0004 and returns -0xb.
    env = NameStateUpdateEnv{};
    env.steps_before_ready = 3;
    env.step_status = 0;
    env.set_abort_in_step = true;
    decoder.state_0004 = 0u;
    decoder.state_6d04 = 0u;
    decoder.state_6ce0 = 123u;
    decoder.state_6f6c = 456u;
    out_secondary = 777u;
    assert(update_name_state(&decoder, &out_primary, &out_secondary, hooks) ==
           kNameStateInterruptedStatus);
    assert(env.events == (std::vector<std::string>{"step", "step", "step"}));
    assert(decoder.state_0004 == 0u);
    assert(out_primary == 0xaaaaaaaaU);
    assert(out_secondary == 0u);

    // 5. state_6d04 already nonzero skips step loop, clears 6d08/6d04, reloads 6cd8->6cdc,
    //    calls finalize_state, and reloads 6cdc/6ce0 into out_primary/out_secondary.
    env = NameStateUpdateEnv{};
    env.mutate_in_prepare = true;
    env.prepare_6cd8 = 0x12345678u;
    env.prepare_6ce0 = 0x400u;
    decoder.state_6d04 = 1u;
    decoder.state_6d08 = 1u;
    decoder.state_0004 = 0u;
    decoder.state_6ce0 = 55u;
    decoder.state_6f6c = 66u;
    decoder.state_6cd8 = 0u;
    decoder.state_6cdc = 0u;
    assert(update_name_state(&decoder, &out_primary, &out_secondary, hooks) == 0);
    assert(env.events == (std::vector<std::string>{"prepare", "finalize"}));
    assert(decoder.state_6d08 == 0u);
    assert(decoder.state_6d04 == 0u);
    assert(decoder.state_6cdc == 0x12345678u);
    assert(out_primary == 0x12345678u);
    assert(out_secondary == 0x400u);

    // 6. Reload after finalize_state and optional null out-parameters.
    env = NameStateUpdateEnv{};
    env.mutate_in_prepare = true;
    env.prepare_6cd8 = 0x01020304u;
    env.prepare_6ce0 = 0x100u;
    env.mutate_in_finalize = true;
    env.finalize_6cdc = 0xdeadbeefu;
    env.finalize_6ce0 = 0x800u;
    decoder.state_6d04 = 0u;
    decoder.state_6d08 = 9u;
    assert(update_name_state(&decoder, &out_primary, &out_secondary, hooks) == 0);
    assert(env.events == (std::vector<std::string>{"step", "prepare", "finalize"}));
    assert(out_primary == 0xdeadbeefu);
    assert(out_secondary == 0x800u);

    env.events.clear();
    decoder.state_6d04 = 1u;
    assert(update_name_state(&decoder, nullptr, nullptr, hooks) == 0);
    assert(env.events == (std::vector<std::string>{"prepare", "finalize"}));
}

void test_audio_unavailable_callback() {
    assert(audio_unavailable_callback(nullptr) == -1);

    AudioDecoder decoder{};
    std::memset(static_cast<void*>(&decoder), 0xAA, sizeof(decoder));
    decoder.last_error = kFormatUnavailableStatus;
    decoder.created = 1u;

    assert(audio_unavailable_callback(&decoder) == -1);
    assert(decoder.last_error == kAudioUnavailableStatus);
    assert(decoder.last_error == 0x18);
    assert(decoder.created == 1u);
    assert(decoder.unknown_6EB8[0] == 0xAA);
    assert(decoder.unknown_6EE0[0] == 0xAA);
}

struct WorkerCtorTestEnv {
    std::vector<std::string> events;
    std::uint32_t next_event_handle = 0x100u;
    std::uint32_t thread_handle_result = 0x300u;
    std::uint32_t thread_id_to_write = 0x9988u;
    bool write_thread_id = true;
    bool override_priority = false;
    std::uint32_t overridden_priority = 1u;
    int seen_priority = 999;
    std::uint32_t seen_priority_handle = 0u;
    DecodeWorkerThread* seen_worker = nullptr;
};

std::uint32_t hook_create_event(void* security_attributes,
                                int manual_reset,
                                int initial_state,
                                const char* name,
                                void* user_data) {
    auto* env = static_cast<WorkerCtorTestEnv*>(user_data);
    assert(security_attributes == nullptr);
    assert(name == nullptr);
    if (env->events.empty()) {
        assert(manual_reset == 0 && initial_state == 0);
        env->events.push_back("create_request_event");
    } else {
        assert(manual_reset == 1 && initial_state == 1);
        env->events.push_back("create_idle_event");
    }
    return env->next_event_handle++;
}

std::uint32_t hook_begin_thread(void* security_attributes,
                                std::uint32_t stack_size,
                                std::uint32_t entry_address,
                                DecodeWorkerThread* worker,
                                std::uint32_t init_flags,
                                std::uint32_t* out_thread_id,
                                void* user_data) {
    auto* env = static_cast<WorkerCtorTestEnv*>(user_data);
    assert(security_attributes == nullptr);
    assert(stack_size == 0u);
    assert(entry_address == kDecodeWorkerEntryAddress);
    assert(init_flags == 0u);
    assert(out_thread_id == &worker->thread_id);
    assert(worker->vtable_address == kDecodeWorkerActiveVtable);
    assert(worker->priority == 1u);
    assert(worker->thread_handle == 0u);
    assert(worker->thread_id == 0u);
    assert(worker->unknown_10 == 0u);
    assert(worker->stop == 0u);
    assert(worker->text.capacity == 15u);
    assert(worker->text.length == 0u);
    assert(worker->text.buffer[0] == 0u);
    assert(worker->unknown_4c[0] == 0u);
    assert(worker->unknown_4c[0x100] == 0u);
    env->events.push_back("begin_thread");
    env->seen_worker = worker;
    if (env->write_thread_id) {
        *out_thread_id = env->thread_id_to_write;
    }
    if (env->override_priority) {
        worker->priority = env->overridden_priority;
    }
    return env->thread_handle_result;
}

int hook_set_thread_priority(std::uint32_t thread_handle, int priority, void* user_data) {
    auto* env = static_cast<WorkerCtorTestEnv*>(user_data);
    env->events.push_back("set_priority");
    env->seen_priority_handle = thread_handle;
    env->seen_priority = priority;
    return 0; // Ignored return value even on failure.
}

void test_construct_decode_worker() {
    WorkerCtorTestEnv env{};
    WorkerConstructHooks hooks{
        &hook_create_event, &hook_begin_thread, &hook_set_thread_priority, &env};

    assert(construct_decode_worker(nullptr, hooks) == nullptr);
    assert(env.events.empty());

    const struct PriorityCase {
        std::uint32_t mode;
        std::uint32_t handle;
        int expected_os_priority;
        bool expects_priority_call;
    } cases[] = {
        {0u, 0x300u, -1, true},
        {1u, 0x301u, 0, true},
        {2u, 0x302u, 1, true},
        {3u, 0x000u, 0, true},          // NULL handle still calls set_thread_priority.
        {0xffffffffu, 0x303u, 0, true}, // Unknown mode maps to 0.
        {2u, 0xffffffffu, 999, false},  // -1 handle skips set_thread_priority.
    };

    for (const PriorityCase& c : cases) {
        env = WorkerCtorTestEnv{};
        env.thread_handle_result = c.handle;
        env.override_priority = true;
        env.overridden_priority = c.mode;

        DecodeWorkerThread w{};
        std::memset(static_cast<void*>(&w), 0xAA, sizeof(w));
        DecodeWorkerThread* ret = construct_decode_worker(&w, hooks);
        assert(ret == &w);
        assert(env.seen_worker == &w);
        assert(w.vtable_address == kDecodeWorkerActiveVtable);
        assert(w.request_event == 0x100u);
        assert(w.idle_event == 0x101u);
        assert(w.thread_handle == c.handle);
        assert(w.thread_id == env.thread_id_to_write);
        assert(w.unknown_38 == 0u && w.unknown_3c == 0u && w.unknown_40 == 0u &&
               w.unknown_44 == 0u && w.unknown_48 == 0u);
        assert(w.unknown_11[0] == 0xAA && w.unknown_11[2] == 0xAA);
        assert(w.unknown_1d[0] == 0xAA && w.unknown_1d[2] == 0xAA);
        assert(w.text.buffer[1] == 0xAA && w.text.buffer[15] == 0xAA);
        assert(w.unknown_4c[1] == 0xAA && w.unknown_4c[0xff] == 0xAA);
        assert(w.unknown_4c[0x101] == 0xAA && w.unknown_4c[0x1ff] == 0xAA);

        if (c.expects_priority_call) {
            assert(env.events == (std::vector<std::string>{
                                     "create_request_event", "create_idle_event", "begin_thread", "set_priority"}));
            assert(env.seen_priority_handle == c.handle);
            assert(env.seen_priority == c.expected_os_priority);
        } else {
            assert(env.events == (std::vector<std::string>{
                                     "create_request_event", "create_idle_event", "begin_thread"}));
            assert(env.seen_priority == 999);
        }
    }
}

struct WorkerCleanupTestEnv {
    std::vector<std::string> events;
    std::vector<std::uint32_t> handles;
    DecodeWorkerThread* worker = nullptr;
    void* deleted_ptr = nullptr;
};

std::uint32_t hook_wait_for_object(std::uint32_t handle,
                                   std::uint32_t timeout_ms,
                                   void* user_data) {
    auto* env = static_cast<WorkerCleanupTestEnv*>(user_data);
    assert(timeout_ms == 0xffffffffu);
    assert(env->worker->vtable_address == kDecodeWorkerActiveVtable);
    if (env->events.empty()) {
        assert(env->worker->stop == 0u);
        env->events.push_back("wait_idle");
    } else {
        assert(env->worker->stop == 1u);
        env->events.push_back("wait_thread");
    }
    env->handles.push_back(handle);
    return 0u;
}

std::int32_t hook_reset_event(std::uint32_t handle, void* user_data) {
    auto* env = static_cast<WorkerCleanupTestEnv*>(user_data);
    assert(env->worker->stop == 1u);
    env->events.push_back("reset_idle");
    env->handles.push_back(handle);
    return 1;
}

std::int32_t hook_set_event(std::uint32_t handle, void* user_data) {
    auto* env = static_cast<WorkerCleanupTestEnv*>(user_data);
    assert(env->worker->stop == 1u);
    env->events.push_back("set_request");
    env->handles.push_back(handle);
    return 1;
}

void hook_delete_text_buffer(void* block, void* user_data) {
    auto* env = static_cast<WorkerCleanupTestEnv*>(user_data);
    env->events.push_back("delete_text");
    env->deleted_ptr = block;
}

std::int32_t hook_close_handle(std::uint32_t handle, void* user_data) {
    auto* env = static_cast<WorkerCleanupTestEnv*>(user_data);
    assert(env->worker->vtable_address == kDecodeWorkerBaseVtable);
    assert(env->worker->text.capacity == 15u);
    assert(env->worker->text.length == 0u);
    assert(env->worker->text.buffer[0] == 0u);
    env->events.push_back("close_thread");
    env->handles.push_back(handle);
    return 1;
}

void test_cleanup_decode_worker() {
    WorkerCleanupTestEnv env{};
    WorkerCleanupHooks hooks{
        &hook_wait_for_object,
        &hook_reset_event,
        &hook_set_event,
        &hook_delete_text_buffer,
        &hook_close_handle,
        &env};

    cleanup_decode_worker(nullptr, hooks);
    assert(env.events.empty());

    // Inline SSO capacity (15): must not invoke delete_text_buffer.
    DecodeWorkerThread w{};
    std::memset(static_cast<void*>(&w), 0xAA, sizeof(w));
    w.vtable_address = 0x11111111u;
    w.priority = 2u;
    w.thread_handle = 0x777u;
    w.thread_id = 0x888u;
    w.request_event = 0x444u;
    w.idle_event = 0x555u;
    w.stop = 0u;
    w.text.length = 5u;
    w.text.capacity = 15u;
    env.worker = &w;

    cleanup_decode_worker(&w, hooks);
    assert(env.events == (std::vector<std::string>{
                             "wait_idle", "reset_idle", "set_request", "wait_thread", "close_thread"}));
    assert(env.handles == (std::vector<std::uint32_t>{0x555u, 0x555u, 0x444u, 0x777u, 0x777u}));
    assert(env.deleted_ptr == nullptr);
    assert(w.vtable_address == kDecodeWorkerBaseVtable);
    assert(w.stop == 1u);
    assert(w.text.capacity == 15u);
    assert(w.text.length == 0u);
    assert(w.text.buffer[0] == 0u);
    assert(w.text.buffer[1] == 0xAA && w.text.buffer[15] == 0xAA);
    assert(w.priority == 2u && w.thread_handle == 0x777u && w.thread_id == 0x888u);

    // Heap capacity (>= 16, including high-bit unsigned values): must free 32-bit heap token.
    const std::uint32_t heap_capacities[] = {16u, 0x80000000u, 0xffffffffu};
    for (std::uint32_t cap : heap_capacities) {
        env = WorkerCleanupTestEnv{};
        std::memset(static_cast<void*>(&w), 0xAA, sizeof(w));
        w.request_event = 0x11u;
        w.idle_event = 0x22u;
        w.thread_handle = 0x33u;
        w.stop = 0u;
        w.text.length = 32u;
        w.text.capacity = cap;
        const std::uint32_t heap_token = 0x12345678u;
        std::memcpy(w.text.buffer, &heap_token, sizeof(heap_token));
        env.worker = &w;

        cleanup_decode_worker(&w, hooks);
        assert(env.events == (std::vector<std::string>{
                                 "wait_idle", "reset_idle", "set_request", "wait_thread", "delete_text", "close_thread"}));
        assert(reinterpret_cast<std::uintptr_t>(env.deleted_ptr) == heap_token);
        assert(w.text.capacity == 15u);
        assert(w.text.length == 0u);
        assert(w.text.buffer[0] == 0u);
        assert(w.text.buffer[4] == 0xAA && w.text.buffer[15] == 0xAA);
    }
}

struct MemoryCopyTestEnv {
    int calls = 0;
    void* last_dst = nullptr;
    const void* last_src = nullptr;
    std::size_t last_bytes = 999u;
};

void* hook_memory_copy(void* dst, const void* src, std::size_t bytes, void* user_data) {
    auto* env = static_cast<MemoryCopyTestEnv*>(user_data);
    ++env->calls;
    env->last_dst = dst;
    env->last_src = src;
    env->last_bytes = bytes;
    if (bytes > 0u) {
        std::memcpy(dst, src, bytes);
    }
    return dst;
}

void test_audio_memory_seek_and_read() {
    assert(audio_memory_seek_callback(nullptr, 10, 0) == 0u);
    assert(audio_memory_read_callback(nullptr, nullptr, 10u) == 0u);

    const std::uint8_t payload[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    AudioMemoryState state{};
    std::memset(state.opaque, 0x5A, sizeof(state.opaque));
    state.data = payload;
    state.length = 8u;
    state.position = 2u;

    // Seek origins: 0=set, 1=cur, 2=end, invalid=unchanged, plus modulo-2^32 wrapping.
    assert(audio_memory_seek_callback(&state, 5, 0) == 5u);
    assert(audio_memory_seek_callback(&state, -3, 1) == 2u);
    assert(audio_memory_seek_callback(&state, -1, 2) == 7u);
    assert(audio_memory_seek_callback(&state, 4, 2) == 12u);
    assert(audio_memory_seek_callback(&state, -20, 0) == 0xffffffecu);
    assert(audio_memory_seek_callback(&state, 24, 1) == 4u);
    assert(audio_memory_seek_callback(&state, 99, 3) == 4u);
    assert(audio_memory_seek_callback(&state, 99, -1) == 4u);
    assert(state.length == 8u);
    assert(state.opaque[0] == 0x5A && state.opaque[0x2b] == 0x5A);

    // Bounded reads using default memcpy and audited hook (including 0-byte copy).
    std::uint8_t out[8]{};
    assert(audio_memory_read_callback(&state, out, 3u) == 3u);
    assert(state.position == 7u);
    assert(out[0] == 50 && out[1] == 60 && out[2] == 70);

    MemoryCopyTestEnv env{};
    AudioMemoryReadHooks hooks{&hook_memory_copy, &env};
    assert(audio_memory_read_callback(&state, out, 10u, hooks) == 1u);
    assert(env.calls == 1 && env.last_bytes == 1u);
    assert(out[0] == 80);
    assert(state.position == 8u);

    // Zero-byte copy at EOF still invokes copy_bytes hook.
    assert(audio_memory_read_callback(&state, out, 5u, hooks) == 0u);
    assert(env.calls == 2 && env.last_bytes == 0u && env.last_src == payload + 8);
    assert(state.position == 8u);

    // Wraparound when position > length.
    state.position = 0xfffffffcu;
    std::uint8_t wrap_buf[4]{};
    const std::uint8_t dummy_src[16]{};
    state.data = dummy_src;
    state.length = 2u;
    // remaining = 2 - 0xfffffffc = 6; request 0 -> count 0 without invalid pointer read.
    assert(audio_memory_read_callback(&state, wrap_buf, 0u, hooks) == 0u);
    assert(env.calls == 3 && env.last_bytes == 0u);

    // Destination aliasing state->position: post-copy increment observes copied position.
    std::uint32_t new_pos_payload = 0x100u;
    AudioMemoryState alias_state{};
    alias_state.data = reinterpret_cast<const std::uint8_t*>(&new_pos_payload);
    alias_state.length = sizeof(new_pos_payload);
    alias_state.position = 0u;
    assert(audio_memory_read_callback(&alias_state, &alias_state.position, sizeof(new_pos_payload)) ==
           sizeof(new_pos_payload));
    assert(alias_state.position == 0x100u + sizeof(new_pos_payload));
}

void test_audio_backend_reset() {
    audio_backend_reset(nullptr);

    AudioDecoder decoder{};
    std::memset(static_cast<void*>(&decoder), 0xAA, sizeof(decoder));
    audio_backend_reset(&decoder);

    assert(decoder.backend_table_address == kAudioBackendResetTableAddress);
    assert(decoder.state_6d40 == -1);
    assert(decoder.stream_flags == 0u);
    assert(decoder.buffer.head == 0u);
    assert(decoder.buffer.tail == 0u);
    assert(decoder.buffer.buffered_bytes == 0u);
    assert(decoder.buffer.position == 0u);
    assert(decoder.buffer.checkpoint == 0u);
    assert(decoder.buffer.committed_base == 0u);

    // Adjacent fields must stay untouched.
    assert(decoder.unknown_6D0C[0] == 0xAA);
    assert(decoder.cached_position == 0xAAAAAAAAu);
    assert(decoder.unknown_6D48[0] == 0xAA);
    assert(decoder.unknown_6D54[0] == 0xAA);
    assert(decoder.buffer.unknown_18 == 0xAAAAAAAAu);
    assert(decoder.buffer.recycle_limit == 0xAAAAAAAAu);
    assert(decoder.buffer.recycled_count == 0xAAAAAAAAu);
    assert(decoder.buffer.recycled == 0xAAAAAAAAu);
    assert(decoder.unknown_6DA4[0] == 0xAA);

    // Idempotent second reset.
    audio_backend_reset(&decoder);
    assert(decoder.backend_table_address == kAudioBackendResetTableAddress);
    assert(decoder.state_6d40 == -1);
}

struct CommitTestEnv {
    int calls = 0;
    AudioBuffer32* seen_buffer = nullptr;
    std::uint32_t new_base = 0u;
    std::uint32_t new_pos = 0u;
};

void hook_commit_consumed(AudioBuffer32* buffer, void* user_data) {
    auto* env = static_cast<CommitTestEnv*>(user_data);
    ++env->calls;
    env->seen_buffer = buffer;
    buffer->committed_base = env->new_base;
    buffer->position = env->new_pos;
}

void test_audio_stream_commit_and_query_position() {
    CommitTestEnv env{};
    AudioStreamCommitHooks hooks{&hook_commit_consumed, &env};

    assert(audio_stream_commit_position(nullptr, hooks) == 0u);
    assert(audio_stream_query_position(nullptr) == 0u);

    AudioDecoder decoder{};
    decoder.buffer.committed_base = 10u;
    decoder.buffer.position = 20u;
    env.new_base = 0xfffffff0u;
    env.new_pos = 0x24u; // Modulo-2^32 sum == 0x14.

    const std::uint32_t committed = audio_stream_commit_position(&decoder, hooks);
    assert(env.calls == 1 && env.seen_buffer == &decoder.buffer);
    assert(committed == 0x14u);
    assert(decoder.cached_position == 0x14u);

    // Query with bit 3 clear (even if other bits are set) returns cached_position unchanged.
    decoder.stream_flags = 0xffffff07u;
    decoder.buffer.committed_base = 0x1000u;
    decoder.buffer.position = 0x200u;
    assert(audio_stream_query_position(&decoder) == 0x14u);
    assert(decoder.cached_position == 0x14u);

    // Query with bit 3 (0x08) set refreshes cached_position modulo 2^32.
    decoder.stream_flags = 0x08u;
    assert(audio_stream_query_position(&decoder) == 0x1200u);
    assert(decoder.cached_position == 0x1200u);
}

struct StreamReadTestEnv {
    int calls = 0;
    std::uint32_t seen_table = 0u;
    AudioDecoder* seen_decoder = nullptr;
    void* seen_dst = nullptr;
    std::uint32_t seen_count = 0u;
    std::int32_t return_value = 0;
    std::uint8_t byte_to_write = 0u;
    bool write_byte = true;
    std::uint32_t* mutate_accumulator = nullptr;
    std::uint32_t new_accumulator = 0u;
};

std::int32_t hook_stream_read(AudioDecoder* decoder,
                              void* destination,
                              std::uint32_t count,
                              void* user_data) {
    auto* env = static_cast<StreamReadTestEnv*>(user_data);
    ++env->calls;
    env->seen_decoder = decoder;
    env->seen_dst = destination;
    env->seen_count = count;
    if (env->write_byte && count == 1u && destination != nullptr) {
        *static_cast<std::uint8_t*>(destination) = env->byte_to_write;
    }
    if (env->mutate_accumulator != nullptr) {
        *env->mutate_accumulator = env->new_accumulator;
    }
    return env->return_value;
}

StreamReadFn hook_resolve_read(std::uint32_t backend_table_address, void* user_data) {
    auto* env = static_cast<StreamReadTestEnv*>(user_data);
    env->seen_table = backend_table_address;
    return &hook_stream_read;
}

void test_audio_stream_read_exact_and_shift_byte() {
    StreamReadTestEnv env{};
    AudioStreamReadHooks hooks{nullptr, &hook_resolve_read, &env};

    assert(audio_stream_read_exact(nullptr, nullptr, 4u, hooks) == kStreamReadExactMismatchStatus);
    assert(audio_stream_read_exact(nullptr, nullptr, 0u, AudioStreamReadHooks{}) ==
           kStreamReadExactMismatchStatus);

    AudioDecoder decoder{};
    decoder.backend_table_address = 0x00baf500u;
    std::uint8_t buf[8]{};

    env.return_value = 4;
    assert(audio_stream_read_exact(&decoder, buf, 4u, hooks) == 4);
    assert(env.calls == 1 && env.seen_table == 0x00baf500u && env.seen_dst == buf &&
           env.seen_count == 4u);

    env.return_value = 0;
    assert(audio_stream_read_exact(&decoder, nullptr, 0u, hooks) == 0);

    // High-bit unsigned count == 0x80000000 matches signed INT32_MIN bit pattern.
    env.return_value = std::numeric_limits<std::int32_t>::min();
    assert(audio_stream_read_exact(&decoder, buf, 0x80000000u, hooks) ==
           std::numeric_limits<std::int32_t>::min());

    // Short read or error maps to -10.
    env.return_value = 3;
    assert(audio_stream_read_exact(&decoder, buf, 4u, hooks) == kStreamReadExactMismatchStatus);
    env.return_value = -1;
    assert(audio_stream_read_exact(&decoder, buf, 4u, hooks) == kStreamReadExactMismatchStatus);

    // Shift byte tests.
    std::uint32_t acc = 0x12345678u;
    assert(audio_stream_shift_byte(nullptr, &acc, hooks) == kStreamReadExactMismatchStatus);

    env.return_value = kStreamReadExactMismatchStatus;
    assert(audio_stream_shift_byte(&decoder, &acc, hooks) == kStreamReadExactMismatchStatus);
    assert(acc == 0x12345678u);

    const std::int32_t non_one_statuses[] = {
        0, 2, -1, -11, std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max()};
    for (std::int32_t status : non_one_statuses) {
        env.return_value = status;
        assert(audio_stream_shift_byte(&decoder, &acc, hooks) == 0);
        assert(acc == 0x12345678u);
    }

    // Success shifts byte into low 8 bits and reads accumulator after callback.
    env.return_value = 1;
    env.byte_to_write = 0xABu;
    assert(audio_stream_shift_byte(&decoder, &acc, hooks) == 1);
    assert(acc == 0x345678ABu);

    env.mutate_accumulator = &acc;
    env.new_accumulator = 0x000000CDu;
    env.byte_to_write = 0xEFu;
    assert(audio_stream_shift_byte(&decoder, &acc, hooks) == 1);
    assert(acc == 0x0000CDEFu);
}

struct AppendTestEnv {
    int append_calls = 0;
    int diag_calls = 0;
    std::int32_t append_status = 0;
    AudioBuffer32* seen_buffer = nullptr;
    const void* seen_source = nullptr;
    std::int32_t seen_count = 0;
    const char* seen_format = nullptr;
    std::int32_t seen_line = 0;
    std::int32_t seen_result = 0;
};

std::int32_t hook_append_buffer(AudioBuffer32* buffer,
                                const void* source,
                                std::int32_t count,
                                void* user_data) {
    auto* env = static_cast<AppendTestEnv*>(user_data);
    ++env->append_calls;
    env->seen_buffer = buffer;
    env->seen_source = source;
    env->seen_count = count;
    buffer->buffered_bytes += 4u; // Side effect must survive failure.
    return env->append_status;
}

void hook_append_diagnostic(const char* format,
                            std::int32_t line,
                            std::int32_t result,
                            void* user_data) {
    auto* env = static_cast<AppendTestEnv*>(user_data);
    ++env->diag_calls;
    env->seen_format = format;
    env->seen_line = line;
    env->seen_result = result;
}

void test_audio_stream_append_buffer() {
    AppendTestEnv env{};
    AudioStreamAppendHooks hooks{&hook_append_buffer, &hook_append_diagnostic, &env};

    assert(audio_stream_append_buffer(nullptr, nullptr, 0, hooks) == -1);
    assert(env.append_calls == 0 && env.diag_calls == 0);

    AudioDecoder decoder{};
    const char payload[4] = {'a', 'b', 'c', 'd'};

    // Success -> 0, no diagnostic.
    env.append_status = 0;
    assert(audio_stream_append_buffer(&decoder, payload, 4, hooks) == 0);
    assert(env.append_calls == 1 && env.diag_calls == 0);
    assert(env.seen_buffer == &decoder.buffer && env.seen_source == payload && env.seen_count == 4);
    assert(decoder.buffer.buffered_bytes == 4u);

    // Failure with quiet bit (0x20) clear -> diagnostic logged, returns -1, side effect retained.
    env.append_status = 7;
    decoder.format_state.flags = 0u;
    assert(audio_stream_append_buffer(&decoder, payload, 4, hooks) == -1);
    assert(env.diag_calls == 1);
    assert(std::strcmp(env.seen_format, kStreamAppendDiagnosticFormat) == 0);
    assert(env.seen_line == kStreamAppendDiagnosticLine);
    assert(env.seen_result == -1);
    assert(decoder.buffer.buffered_bytes == 8u);

    // Failure with quiet bit (0x20) set -> diagnostic suppressed, returns -1.
    env.append_status = -5;
    decoder.format_state.flags = 0x20u;
    assert(audio_stream_append_buffer(&decoder, nullptr, -1, hooks) == -1);
    assert(env.diag_calls == 1);
}

void test_metadata_state_init_and_clear_decoder_metadata() {
    initialize_metadata_state(nullptr);
    clear_decoder_metadata(nullptr);

    AudioMetadataState meta{};
    std::memset(static_cast<void*>(&meta), 0xA5, sizeof(meta));
    initialize_metadata_state(&meta);
    assert(meta.field_00 == 0u);
    assert(meta.field_02 == 0u);
    assert(meta.field_03 == 0u);
    assert(meta.preserved_07 == 0xA5u);
    assert(meta.field_08 == 0u && meta.field_0c == 0u && meta.field_10 == 0u);
    assert(meta.field_14 == 0u && meta.field_18 == 0u && meta.field_1c == 0u);

    AudioDecoder decoder{};
    std::memset(static_cast<void*>(&decoder), 0xCC, sizeof(decoder));
    clear_decoder_metadata(&decoder);
    assert(decoder.metadata_structure[0] == 0u);
    assert(decoder.metadata_structure[1] == 0xCCu);
    assert(decoder.metadata_structure[2] == 0xCCu);
    assert(decoder.metadata_structure[3] == 0xCCu);
    for (std::size_t i = 4u; i < 4u + 14u * 4u; ++i) {
        assert(decoder.metadata_structure[i] == 0u);
    }
    assert(decoder.metadata_structure[0x3c] == 0xCCu);
    assert(decoder.metadata_structure[sizeof(decoder.metadata_structure) - 1u] == 0xCCu);
    assert(decoder.state_6f6c == 0xCCCCCCCCu);
}

struct StereoBridgeTestEnv {
    std::vector<std::uint32_t> resolved_addrs;
    std::vector<std::uint32_t> inputs;
    std::vector<std::uint32_t> channels;
    std::vector<std::uint32_t> lanes;
    std::uint32_t first_result = 0u;
    std::uint32_t second_result = 0u;
    bool switch_on_first = false;
    std::uint32_t next_callback_addr = 0u;
};

std::uint32_t hook_stereo_first(std::uint32_t input,
                                std::uint32_t channel,
                                AudioDecoder* decoder,
                                std::uint32_t lane,
                                void* user_data) {
    auto* env = static_cast<StereoBridgeTestEnv*>(user_data);
    env->inputs.push_back(input);
    env->channels.push_back(channel);
    env->lanes.push_back(lane);
    if (env->switch_on_first) {
        decoder->stereo_callback_address = env->next_callback_addr;
    }
    return env->first_result;
}

std::uint32_t hook_stereo_second(std::uint32_t input,
                                 std::uint32_t channel,
                                 AudioDecoder*,
                                 std::uint32_t lane,
                                 void* user_data) {
    auto* env = static_cast<StereoBridgeTestEnv*>(user_data);
    env->inputs.push_back(input);
    env->channels.push_back(channel);
    env->lanes.push_back(lane);
    return env->second_result;
}

StereoChannelCallbackFn hook_resolve_stereo(std::uint32_t callback_address, void* user_data) {
    auto* env = static_cast<StereoBridgeTestEnv*>(user_data);
    env->resolved_addrs.push_back(callback_address);
    if (callback_address == 1u) {
        return &hook_stereo_first;
    }
    return &hook_stereo_second;
}

void test_audio_stereo_callback_bridge() {
    StereoBridgeTestEnv env{};
    AudioStereoBridgeHooks hooks{nullptr, &hook_resolve_stereo, &env};

    assert(audio_stereo_callback_bridge(1u, 2u, nullptr, hooks) == 0u);

    AudioDecoder decoder{};
    decoder.stereo_callback_address = 1u;
    env.first_result = 0xfffffff6u;  // -10
    env.second_result = 0x00000014u; // +20 -> wraparound sum == 10
    env.switch_on_first = true;
    env.next_callback_addr = 2u;

    const std::uint32_t sum = audio_stereo_callback_bridge(0x1111u, 0x2222u, &decoder, hooks);
    assert(sum == 10u);
    assert(env.resolved_addrs == (std::vector<std::uint32_t>{1u, 2u}));
    assert(env.inputs == (std::vector<std::uint32_t>{0x1111u, 0x2222u}));
    assert(env.channels == (std::vector<std::uint32_t>{0u, 1u}));
    assert(env.lanes == (std::vector<std::uint32_t>{0u, 1u}));
}

void test_audio_resample_output_count() {
    assert(audio_resample_output_count(nullptr, 100) == 0);

    AudioDecoder decoder{};
    // Nonpositive input returns 0 even with chunk_input_limit == 0.
    decoder.resample_step_q15 = 0x8000;
    decoder.resample_chunk_input_limit = 0;
    assert(audio_resample_output_count(&decoder, 0) == 0);
    assert(audio_resample_output_count(&decoder, -5) == 0);
    assert(audio_resample_output_count(&decoder, std::numeric_limits<std::int32_t>::min()) == 0);

    // 1.0x Q15 step (0x8000), rounding threshold at phase 0x4000.
    decoder.resample_chunk_input_limit = 0x480;
    assert(audio_resample_output_count(&decoder, 1) == 1);
    assert(audio_resample_output_count(&decoder, 1000) == 1000);
    assert(audio_resample_output_count(&decoder, 5000) == 5000);

    decoder.resample_step_q15 = 0x4000; // 0.5x
    assert(audio_resample_output_count(&decoder, 1) == 1); // (0x4000 + 0x4000) / 0x8000 = 1
    assert(audio_resample_output_count(&decoder, 2) == 1); // (0x4000 + 0x8000) / 0x8000 = 1

    decoder.resample_step_q15 = 0x3fff;
    assert(audio_resample_output_count(&decoder, 1) == 0); // 0x7fff / 0x8000 = 0

    // Negative step truncates toward zero.
    decoder.resample_step_q15 = -0x8000;
    decoder.resample_chunk_input_limit = 2;
    assert(audio_resample_output_count(&decoder, 1) == 0);  // (0x4000 - 0x8000) = -0x4000 -> 0
    // chunk 1 (2): phase = 0x4000 - 0x10000 = -0xc000 -> -1, rem -0x4000
    // chunk 2 (1): phase = -0x4000 - 0x8000 = -0xc000 -> -1, total = -2
    assert(audio_resample_output_count(&decoder, 3) == -2);

    // Per-chunk 32-bit wrapping differs from a single multiply (-32765 vs -32764).
    decoder.resample_step_q15 = 0x20004000;
    decoder.resample_chunk_input_limit = 4;
    assert(audio_resample_output_count(&decoder, 6) == -32765);
}

void test_audio_buffer_adjust_and_advance_position() {
    constexpr std::int32_t kInt32Min = std::numeric_limits<std::int32_t>::min();

    // Null guards (advance rejects negative amounts without dereferencing decoder).
    assert(audio_buffer_adjust_position(nullptr, 0) == -1);
    assert(audio_buffer_adjust_position(nullptr, -1) == -1);
    assert(audio_buffer_advance_position(nullptr, -1) == -1);
    assert(audio_buffer_advance_position(nullptr, kInt32Min) == -1);
    assert(audio_buffer_advance_position(nullptr, 0) == -1);

    auto run_adjust = [](std::uint32_t end,
                         std::uint32_t pos,
                         std::uint32_t saved,
                         std::uint32_t base,
                         std::int32_t amount,
                         std::int32_t expected_status,
                         std::uint32_t expected_pos) {
        AudioDecoder decoder{};
        std::memset(static_cast<void*>(&decoder), 0xA5, sizeof(decoder));
        decoder.buffer.buffered_bytes = end;
        decoder.buffer.position = pos;
        decoder.buffer.checkpoint = saved;
        decoder.buffer.committed_base = base;
        const std::int32_t got = audio_buffer_adjust_position(&decoder, amount);
        assert(got == expected_status);
        assert(decoder.buffer.position == expected_pos);
        assert(decoder.buffer.buffered_bytes == end);
        assert(decoder.buffer.checkpoint == saved);
        assert(decoder.buffer.committed_base == base);
        assert(decoder.buffer.head == 0xA5A5A5A5u);
        assert(decoder.buffer.unknown_18 == 0xA5A5A5A5u);
    };

    // Exact oracle cases from source-929.
    run_adjust(100u, 20u, 7u, 0u, 5, 0, 15u);
    run_adjust(100u, 20u, 7u, 0u, 21, -1, 20u);
    run_adjust(100u, 20u, 7u, 0u, 20, 0, 0u);
    run_adjust(100u, 20u, 7u, 0u, -80, 0, 100u);
    run_adjust(100u, 20u, 7u, 0u, -81, -1, 7u);
    run_adjust(100u, 20u, 7u, 0u, kInt32Min, -1, 20u);
    run_adjust(100u, 20u, 7u, 0x7fffffffu, -1, -1, 21u);
    run_adjust(0x80000000u, 0x7fffffffu, 7u, 0u, -1, -1, 0x80000000u);
    run_adjust(0u, 0xffffffffu, 7u, 0u, -1, 0, 0u);
    run_adjust(100u, 0xffffffffu, 7u, 0u, 0, -1, 0xffffffffu);

    auto run_advance = [](std::uint32_t end,
                          std::uint32_t pos,
                          std::uint32_t saved,
                          std::uint32_t base,
                          std::int32_t amount,
                          std::int32_t expected_result,
                          std::uint32_t expected_pos) {
        AudioDecoder decoder{};
        std::memset(static_cast<void*>(&decoder), 0x5A, sizeof(decoder));
        decoder.buffer.buffered_bytes = end;
        decoder.buffer.position = pos;
        decoder.buffer.checkpoint = saved;
        decoder.buffer.committed_base = base;
        const std::int32_t got = audio_buffer_advance_position(&decoder, amount);
        assert(got == expected_result);
        assert(decoder.buffer.position == expected_pos);
        assert(decoder.buffer.buffered_bytes == end);
        assert(decoder.buffer.checkpoint == saved);
        assert(decoder.buffer.committed_base == base);
        assert(decoder.buffer.head == 0x5A5A5A5Au);
        assert(decoder.buffer.unknown_18 == 0x5A5A5A5Au);
    };

    // Exact oracle cases from source-930.
    run_advance(100u, 20u, 7u, 1000u, 5, 1025, 25u);
    run_advance(100u, 20u, 7u, 0u, 80, 100, 100u);
    run_advance(100u, 20u, 7u, 0u, 81, kStreamReadExactMismatchStatus, 7u);
    run_advance(100u, 20u, 7u, 0u, 0, 20, 20u);
    run_advance(100u, 20u, 7u, 0u, -1, -1, 20u);
    run_advance(100u, 20u, 7u, 0u, kInt32Min, -1, 20u);
    run_advance(0x80000000u, 0x7fffffffu, 7u, 100u, 1, kInt32Min, 0x80000000u);
    run_advance(0u, 0xffffffffu, 7u, 100u, 1, 100, 0u);
    run_advance(0x80000000u, 0u, 7u, 0u, 0, kStreamReadExactMismatchStatus, 7u);
    run_advance(100u, 20u, 7u, 0x7fffffffu, 1, kInt32Min + 20, 21u);
}

struct ChunkCopyAuditEnv {
    std::vector<std::size_t> sizes;
};

void* hook_chunk_copy(void* dst, const void* src, std::size_t bytes, void* user_data) {
    auto* env = static_cast<ChunkCopyAuditEnv*>(user_data);
    env->sizes.push_back(bytes);
    if (bytes > 0u) {
        std::memcpy(dst, src, bytes);
    }
    return dst;
}

struct ExactOverrideEnv {
    int calls = 0;
    AudioChunkBuffer* seen_buffer = nullptr;
    void* seen_dst = nullptr;
    std::int32_t seen_count = 0;
    std::int32_t return_value = 0;
};

std::int32_t hook_read_range_override(AudioChunkBuffer* buffer,
                                      void* destination,
                                      std::int32_t count,
                                      void* user_data) {
    auto* env = static_cast<ExactOverrideEnv*>(user_data);
    ++env->calls;
    env->seen_buffer = buffer;
    env->seen_dst = destination;
    env->seen_count = count;
    return env->return_value;
}

void test_audio_buffer_read_range_and_exact_callback() {
    assert(audio_buffer_read_range(nullptr, nullptr, 4) == kStreamReadExactMismatchStatus);
    assert(audio_buffered_read_exact_callback(nullptr, nullptr, 4) == -1);

    std::uint8_t data[32]{};
    for (std::size_t i = 0u; i < sizeof(data); ++i) {
        data[i] = static_cast<std::uint8_t>(i * 7u + 3u);
    }

    // 4 chunks: lengths 5, 0 (empty intermediate), 7, 3 -> total 15 bytes.
    AudioChunk nodes[4]{
        {data, 5, 8, nullptr},
        {data + 8, 0, 8, nullptr},
        {data + 16, 7, 8, nullptr},
        {data + 24, 3, 8, nullptr},
    };
    nodes[0].next = &nodes[1];
    nodes[1].next = &nodes[2];
    nodes[2].next = &nodes[3];

    // Multi-chunk read crossing the 0-length middle chunk, auditing copy sizes.
    AudioChunkBuffer buf{&nodes[0], &nodes[3], 15, 2, 99, {11u, 22u, 33u, 44u, 55u}};
    std::uint8_t out[32]{};
    std::memset(out, 0xCD, sizeof(out));
    ChunkCopyAuditEnv audit{};
    AudioBufferCopyHooks copy_hooks{&hook_chunk_copy, &audit};

    const std::int32_t got = audio_buffer_read_range(&buf, out, 11, copy_hooks);
    assert(got == 11);
    assert(buf.cursor == 13);
    assert(buf.first == &nodes[0] && buf.last == &nodes[3] && buf.length == 15 &&
           buf.saved_cursor == 99);
    assert(buf.other[0] == 11u && buf.other[4] == 55u);
    // 3 bytes from chunk 0, 0 bytes from empty chunk 1, 7 bytes from chunk 2, 1 byte from chunk 3.
    assert(audit.sizes == (std::vector<std::size_t>{3u, 0u, 7u, 1u}));
    assert(std::memcmp(out, data + 2, 3u) == 0);
    assert(std::memcmp(out + 3, data + 16, 7u) == 0);
    assert(out[10] == data[24]);
    assert(out[11] == 0xCDu);

    // Insufficient bytes restores saved_cursor and returns -10 without copying.
    audit.sizes.clear();
    std::memset(out, 0xCD, sizeof(out));
    assert(audio_buffer_read_range(&buf, out, 3, copy_hooks) == kStreamReadExactMismatchStatus);
    assert(buf.cursor == 99);
    assert(audit.sizes.empty());
    assert(out[0] == 0xCDu);

    // Huge signed request fails with -10 and restores negative saved_cursor literally.
    buf.cursor = 3;
    buf.saved_cursor = -9;
    assert(audio_buffer_read_range(&buf, out, std::numeric_limits<std::int32_t>::max(), copy_hooks) ==
           kStreamReadExactMismatchStatus);
    assert(buf.cursor == -9);
    assert(audit.sizes.empty());

    // Nonpositive count returns 0 without moving cursor or copying.
    buf.cursor = 4;
    assert(audio_buffer_read_range(&buf, out, 0, copy_hooks) == 0);
    assert(audio_buffer_read_range(&buf, out, -3, copy_hooks) == 0);
    assert(buf.cursor == 4);
    assert(audit.sizes.empty());

    // Linked exact-read callback via BufferedAudioStream (default delegates to audio_buffer_read_range).
    auto stream = std::make_unique<BufferedAudioStream>();
    std::memset(stream->opaque_prefix, 0xA7, sizeof(stream->opaque_prefix));
    stream->buffer = AudioChunkBuffer{&nodes[0], &nodes[3], 15, 0, 2, {11u, 22u, 33u, 44u, 55u}};

    // Exact read succeeds and returns count.
    std::memset(out, 0xCD, sizeof(out));
    assert(audio_buffered_read_exact_callback(stream.get(), out, 15) == 15);
    assert(stream->buffer.cursor == 15);
    assert(std::memcmp(out, data, 5u) == 0);
    assert(std::memcmp(out + 5, data + 16, 7u) == 0);
    assert(std::memcmp(out + 12, data + 24, 3u) == 0);
    assert(stream->opaque_prefix[0] == 0xA7u &&
           stream->opaque_prefix[sizeof(stream->opaque_prefix) - 1u] == 0xA7u);

    // Insufficient bytes preserves -10 and restores saved_cursor.
    stream->buffer.cursor = 10;
    stream->buffer.saved_cursor = 2;
    assert(audio_buffered_read_exact_callback(stream.get(), out, 6) == kStreamReadExactMismatchStatus);
    assert(stream->buffer.cursor == 2);

    // Negative count when length - cursor >= count -> read_range returns 0 != count -> maps to -1.
    stream->buffer.cursor = 4;
    assert(audio_buffered_read_exact_callback(stream.get(), out, -2) == -1);
    assert(audio_buffered_read_exact_callback(stream.get(), out, std::numeric_limits<std::int32_t>::min()) == -1);
    assert(stream->buffer.cursor == 4);

    // Truncated chain causes short read: returns -1 and preserves cursor advancement (no rollback).
    AudioChunk short_node{data, 5, 8, nullptr};
    stream->buffer = AudioChunkBuffer{&short_node, &short_node, 15, 1, 0, {}};
    std::memset(out, 0xCD, sizeof(out));
    assert(audio_buffered_read_exact_callback(stream.get(), out, 8) == -1);
    assert(stream->buffer.cursor == 5); // Advanced by 4 copied bytes, not rolled back.
    assert(std::memcmp(out, data + 1, 4u) == 0);
    assert(out[4] == 0xCDu);

    // Custom read_range hook override verifies exact/negative/short mapping directly.
    ExactOverrideEnv override_env{};
    BufferedReadExactHooks exact_hooks{&hook_read_range_override, {}, &override_env};
    override_env.return_value = -7;
    assert(audio_buffered_read_exact_callback(stream.get(), out, 4, exact_hooks) == -7);
    assert(override_env.calls == 1 && override_env.seen_buffer == &stream->buffer &&
           override_env.seen_dst == out && override_env.seen_count == 4);
    override_env.return_value = 3;
    assert(audio_buffered_read_exact_callback(stream.get(), out, 4, exact_hooks) == -1);
    override_env.return_value = 4;
    assert(audio_buffered_read_exact_callback(stream.get(), out, 4, exact_hooks) == 4);
}

struct InputDispatchTestEnv {
    int calls = 0;
    int selected = 0; // 1 = default, 2 = alternate
    void* seen_context = nullptr;
    void* seen_buffer = nullptr;
    std::int32_t seen_count = 0;
    std::int32_t return_value = 0;
    AudioDecoder* mutate_decoder = nullptr;
};

std::int32_t hook_default_input_read(void* context,
                                     void* buffer,
                                     std::int32_t count,
                                     void* user_data) {
    auto* env = static_cast<InputDispatchTestEnv*>(user_data);
    ++env->calls;
    env->selected = 1;
    env->seen_context = context;
    env->seen_buffer = buffer;
    env->seen_count = count;
    if (env->mutate_decoder != nullptr) {
        env->mutate_decoder->stream_flags ^= 0xffffffffu;
    }
    return env->return_value;
}

std::int32_t hook_alternate_input_read(void* context,
                                       void* buffer,
                                       std::int32_t count,
                                       void* user_data) {
    auto* env = static_cast<InputDispatchTestEnv*>(user_data);
    ++env->calls;
    env->selected = 2;
    env->seen_context = context;
    env->seen_buffer = buffer;
    env->seen_count = count;
    return env->return_value;
}

void test_audio_input_read_dispatch() {
    InputDispatchTestEnv env{};
    int default_ctx = 1;
    int alternate_ctx = 2;
    AudioInputDispatchHooks hooks{
        &default_ctx,
        &alternate_ctx,
        &hook_alternate_input_read,
        &hook_default_input_read,
        &env};

    assert(audio_input_read_dispatch(nullptr, nullptr, 16, hooks) == -1);
    assert(env.calls == 0);

    AudioDecoder decoder{};
    std::uint8_t buf[8]{};

    // Flag bit 0x40 clear -> default path even when alternate_read is null and other bits are set.
    decoder.stream_flags = 0xffffffbfu;
    hooks.alternate_read = nullptr;
    env.return_value = 17;
    assert(audio_input_read_dispatch(&decoder, buf, 32, hooks) == 17);
    assert(env.calls == 1 && env.selected == 1 && env.seen_context == &default_ctx &&
           env.seen_buffer == buf && env.seen_count == 32);

    // Flag bit 0x40 set with null alternate_read -> -1 without calling default_read.
    decoder.stream_flags = kStreamFlagAlternateInput;
    env.calls = 0;
    assert(audio_input_read_dispatch(&decoder, buf, 32, hooks) == -1);
    assert(env.calls == 0);

    // Flag bit 0x40 set with alternate_read present -> alternate path even when default_read is null.
    hooks.alternate_read = &hook_alternate_input_read;
    hooks.default_read = nullptr;
    env.return_value = std::numeric_limits<std::int32_t>::min();
    assert(audio_input_read_dispatch(&decoder, nullptr, -5, hooks) ==
           std::numeric_limits<std::int32_t>::min());
    assert(env.calls == 1 && env.selected == 2 && env.seen_context == &alternate_ctx &&
           env.seen_buffer == nullptr && env.seen_count == -5);

    // Callback-induced mutations on decoder survive untouched.
    hooks.default_read = &hook_default_input_read;
    decoder.stream_flags = 0x12345600u;
    env.mutate_decoder = &decoder;
    env.return_value = 0;
    assert(audio_input_read_dispatch(&decoder, buf, 0, hooks) == 0);
    assert(decoder.stream_flags == ~0x12345600u);
}

struct InputLoopTestEnv {
    struct Visit {
        std::uintptr_t destination;
        std::int32_t remaining;
        std::uint32_t position_before;
        std::uint32_t flags_before;
        int which;
    };
    std::vector<Visit> visits;
    std::vector<std::int32_t> script;
    bool write_buffer = true;
    bool toggle_suppress_flag = false;
    bool switch_to_second = false;
    bool use_second = false;
};

std::int32_t hook_loop_read_common(AudioDecoder* decoder,
                                   void* destination,
                                   std::int32_t remaining,
                                   void* user_data,
                                   int which) {
    auto* env = static_cast<InputLoopTestEnv*>(user_data);
    const std::size_t idx = env->visits.size();
    env->visits.push_back({reinterpret_cast<std::uintptr_t>(destination),
                           remaining,
                           decoder->cached_position,
                           decoder->stream_flags,
                           which});
    if (env->write_buffer && remaining > 0) {
        *static_cast<std::uint8_t*>(destination) = static_cast<std::uint8_t>(0x30u + idx);
    }
    if (env->toggle_suppress_flag) {
        decoder->stream_flags ^= kStreamFlagSuppressPositionAccounting;
    }
    if (env->switch_to_second) {
        env->use_second = true;
    }
    return idx < env->script.size() ? env->script[idx] : 0;
}

std::int32_t hook_loop_primary(AudioDecoder* decoder,
                               void* destination,
                               std::int32_t remaining,
                               void* user_data) {
    return hook_loop_read_common(decoder, destination, remaining, user_data, 1);
}

std::int32_t hook_loop_secondary(AudioDecoder* decoder,
                                 void* destination,
                                 std::int32_t remaining,
                                 void* user_data) {
    return hook_loop_read_common(decoder, destination, remaining, user_data, 2);
}

AudioInputReadFn hook_resolve_loop_read(const AudioDecoder*, void* user_data) {
    auto* env = static_cast<InputLoopTestEnv*>(user_data);
    return env->use_second ? &hook_loop_secondary : &hook_loop_primary;
}

struct LinkedInputEnv {
    const std::uint8_t* payload = nullptr;
    std::size_t length = 0u;
    std::size_t offset = 0u;
    std::size_t max_chunk = 3u;
};

std::int32_t hook_linked_backend_read(void* context,
                                      void* buffer,
                                      std::int32_t count,
                                      void*) {
    auto* env = static_cast<LinkedInputEnv*>(context);
    if (env->offset >= env->length || count <= 0) {
        return 0;
    }
    const std::size_t left = env->length - env->offset;
    std::size_t take = static_cast<std::size_t>(count);
    if (take > left) {
        take = left;
    }
    if (take > env->max_chunk) {
        take = env->max_chunk;
    }
    std::memcpy(buffer, env->payload + env->offset, take);
    env->offset += take;
    return static_cast<std::int32_t>(take);
}

std::int32_t hook_loop_via_dispatch(AudioDecoder* decoder,
                                    void* buffer,
                                    std::int32_t count,
                                    void* user_data) {
    const auto* dispatch_hooks = static_cast<const AudioInputDispatchHooks*>(user_data);
    return audio_input_read_dispatch(decoder, buffer, count, *dispatch_hooks);
}

void test_audio_input_read_loop() {
    InputLoopTestEnv env{};
    AudioInputReadLoopHooks hooks{nullptr, &hook_resolve_loop_read, &env};

    // Nonpositive counts exit early without dereferencing decoder or buffer.
    assert(audio_input_read_loop(nullptr, nullptr, 0, hooks) == 0);
    assert(audio_input_read_loop(nullptr, nullptr, -1, hooks) == 0);
    assert(audio_input_read_loop(nullptr, nullptr, std::numeric_limits<std::int32_t>::min(), hooks) == 0);
    assert(env.visits.empty());

    // Multi-chunk read with EOF, callback swap, post-callback flag toggle, and position wrap.
    AudioDecoder decoder{};
    decoder.cached_position = 0xfffffffdu;
    decoder.stream_flags = kStreamFlagSuppressPositionAccounting; // First call toggles bit 0x08 off!
    std::uint8_t buffer[32]{};
    std::memset(buffer, 0xEE, sizeof(buffer));

    env.script = {2, 3, 0};
    env.toggle_suppress_flag = true;
    env.switch_to_second = true;
    const std::int32_t got = audio_input_read_loop(&decoder, buffer, 10, hooks);
    assert(got == 5);
    assert(env.visits.size() == 3u);
    assert(env.visits[0].which == 1 && env.visits[0].remaining == 10 &&
           env.visits[0].destination == reinterpret_cast<std::uintptr_t>(buffer));
    // Call 1 toggled bit 0x08 clear -> position advanced from 0xfffffffd by 2 to 0xffffffff.
    assert(env.visits[1].which == 2 && env.visits[1].remaining == 8 &&
           env.visits[1].destination == reinterpret_cast<std::uintptr_t>(buffer + 2) &&
           env.visits[1].position_before == 0xffffffffu);
    // Call 2 toggled bit 0x08 back on -> position stayed 0xffffffff.
    assert(env.visits[2].which == 2 && env.visits[2].remaining == 5 &&
           env.visits[2].destination == reinterpret_cast<std::uintptr_t>(buffer + 5) &&
           env.visits[2].position_before == 0xffffffffu);
    assert(decoder.cached_position == 0xffffffffu);
    assert(buffer[0] == 0x30u && buffer[2] == 0x31u && buffer[5] == 0x32u);

    // Negative callback status maps to -1 immediately without accounting.
    env = InputLoopTestEnv{};
    env.script = {2, -57};
    decoder.cached_position = 100u;
    decoder.stream_flags = 0u;
    assert(audio_input_read_loop(&decoder, buffer, 10, hooks) == -1);
    assert(env.visits.size() == 2u);
    assert(decoder.cached_position == 102u);

    // Oversized / exact-exceeding total terminates once signed(total) >= count.
    env = InputLoopTestEnv{};
    env.script = {3, 3, 3, 3};
    decoder.cached_position = 0u;
    decoder.stream_flags = 0u;
    assert(audio_input_read_loop(&decoder, buffer, 10, hooks) == 12);
    assert(env.visits.size() == 4u);
    assert(decoder.cached_position == 12u);

    // Signed 32-bit total wraparound with opaque non-dereferenced address (from source-953).
    env = InputLoopTestEnv{};
    env.write_buffer = false;
    env.script = {2147483646, 5, 0};
    decoder.cached_position = 10u;
    decoder.stream_flags = 0u;
    void* const opaque_dest = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0xf0000000u));
    assert(audio_input_read_loop(&decoder, opaque_dest, 2147483647, hooks) == -2147483645);
    assert(env.visits.size() == 3u);
    assert(env.visits[2].remaining == -4); // (2147483647 - 2147483651) in 32-bit two's complement.

    // Integrated loop -> dispatch -> backend reader chain.
    const std::uint8_t source_bytes[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    LinkedInputEnv linked_env{source_bytes, sizeof(source_bytes), 0u, 3u};
    AudioInputDispatchHooks dispatch_hooks{
        nullptr,
        &linked_env,
        &hook_linked_backend_read,
        nullptr,
        nullptr};
    AudioInputReadLoopHooks linked_loop_hooks{&hook_loop_via_dispatch, nullptr, &dispatch_hooks};
    decoder.cached_position = 50u;
    decoder.stream_flags = kStreamFlagAlternateInput; // Alternate path with position accounting enabled.
    std::uint8_t out_bytes[8]{};
    assert(audio_input_read_loop(&decoder, out_bytes, 8, linked_loop_hooks) == 8);
    assert(std::memcmp(out_bytes, source_bytes, sizeof(source_bytes)) == 0);
    assert(decoder.cached_position == 58u);
}

void test_audio_bitstream_read16() {
    assert(audio_bitstream_read16(nullptr) == 0u);
    AudioBitstreamState empty{};
    assert(audio_bitstream_read16(&empty) == 0u);

    // Sequential reads across all initial bit offsets 0..7.
    std::uint8_t data[16]{};
    for (std::size_t i = 0; i < sizeof(data); ++i) {
        data[i] = static_cast<std::uint8_t>(0x11u * (i + 1u));
    }
    std::uint8_t saved[16]{};
    std::memcpy(saved, data, sizeof(data));

    for (std::uint32_t bit = 0u; bit < 8u; ++bit) {
        AudioBitstreamState bs{bit, data};
        for (std::uint32_t step = 0u; step < 6u; ++step) {
            const std::uint8_t* const expected_ptr = data + 2u * step;
            assert(bs.cursor == expected_ptr);
            assert(bs.bit_offset == bit);

            const std::uint32_t w = (static_cast<std::uint32_t>(expected_ptr[0]) << 16u) |
                                    (static_cast<std::uint32_t>(expected_ptr[1]) << 8u) |
                                    static_cast<std::uint32_t>(expected_ptr[2]);
            const std::uint32_t expected_val = ((w << bit) & 0x00ffffffu) >> 8u;
            const std::uint32_t got = audio_bitstream_read16(&bs);
            assert(got == expected_val);
            assert(got <= 0xffffu);
            assert(bs.bit_offset == bit);
            assert(bs.cursor == expected_ptr + 2);
        }
    }

    // Final accessible 3-byte window (bytes 13..15) for bit_offset == 0 and 7.
    {
        AudioBitstreamState bs{0u, data + 13};
        assert(audio_bitstream_read16(&bs) ==
               ((static_cast<std::uint32_t>(data[13]) << 8u) | data[14]));
        assert(bs.bit_offset == 0u && bs.cursor == data + 15);
    }
    {
        AudioBitstreamState bs{7u, data + 13};
        const std::uint32_t w = (static_cast<std::uint32_t>(data[13]) << 16u) |
                                (static_cast<std::uint32_t>(data[14]) << 8u) |
                                static_cast<std::uint32_t>(data[15]);
        assert(audio_bitstream_read16(&bs) == (((w << 7u) & 0x00ffffffu) >> 8u));
        assert(bs.bit_offset == 7u && bs.cursor == data + 15);
    }

    // Edge 32-bit offsets: masked shift count, wrapping addition, and SAR-by-3 advance.
    const struct OffsetCase {
        std::uint32_t offset;
        std::uint32_t expected_bit_offset;
        std::int32_t expected_advance;
    } edge_cases[] = {
        {8u, 0u, 3},
        {24u, 0u, 5},
        {32u, 0u, 6},
        {33u, 1u, 6},
        {0x7fffffefu, 7u, 0x0fffffff},
        {0x7ffffff0u, 0u, -0x10000000}, // wraps to 0x80000000 -> SAR 3 = -0x10000000
        {0x7fffffffu, 7u, -0x0fffffff}, // wraps to 0x8000000f -> SAR 3 = -0x0fffffff
        {0x80000000u, 0u, -0x0ffffffe}, // 0x80000010 -> SAR 3 = -0x0ffffffe
        {0xfffffff0u, 0u, 0},           // wraps to 0
        {0xfffffff7u, 7u, 0},           // wraps to 7
        {0xfffffff8u, 0u, 1},           // wraps to 8
        {0xffffffffu, 7u, 1},           // wraps to 15
    };
    const std::uint8_t* const base = data + 1;
    const std::uint32_t base_w = (static_cast<std::uint32_t>(base[0]) << 16u) |
                                 (static_cast<std::uint32_t>(base[1]) << 8u) |
                                 static_cast<std::uint32_t>(base[2]);
    for (const OffsetCase& c : edge_cases) {
        AudioBitstreamState bs{c.offset, base};
        const std::uint32_t got = audio_bitstream_read16(&bs);
        const std::uint32_t expected = ((base_w << (c.offset & 31u)) & 0x00ffffffu) >> 8u;
        assert(got == expected);
        assert(bs.bit_offset == c.expected_bit_offset);
        const std::uintptr_t expected_addr =
            reinterpret_cast<std::uintptr_t>(base) +
            static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(c.expected_advance));
        assert(reinterpret_cast<std::uintptr_t>(bs.cursor) == expected_addr);
    }
    assert(std::memcmp(data, saved, sizeof(data)) == 0);
}

void test_audio_frame_header_plausible() {
    // Representative accepted headers (including bitrate index 0).
    assert(audio_frame_header_plausible(0xffe20000u) == 1);
    assert(audio_frame_header_plausible(0xfffb9000u) == 1);
    assert(audio_frame_header_plausible(0xffffffffu ^ 0x0000f400u) == 1);

    // Exhaust all 8192 combinations of the 13 ignored bits on accepted + 4 rejected bases.
    const std::uint32_t bases[5] = {
        0xffe20000u, // valid
        0xffc20000u, // missing sync bit 21
        0xffe00000u, // layer == 0
        0xffe2f000u, // bitrate index == 15
        0xffe20c00u, // sample-rate index == 3
    };
    for (std::uint32_t bits = 0u; bits < 8192u; ++bits) {
        const std::uint32_t extra =
            (bits & 0x3ffu) | ((bits & 0x400u) << 6u) | ((bits & 0x1800u) << 8u);
        for (std::size_t b = 0; b < 5u; ++b) {
            assert(audio_frame_header_plausible(bases[b] | extra) == (b == 0u ? 1 : 0));
        }
    }

    // Verify each of the 11 sync bits is required.
    for (unsigned bit = 21u; bit < 32u; ++bit) {
        assert(audio_frame_header_plausible(0xffe20000u ^ (1u << bit)) == 0);
    }
    // Verify layers 1, 2, 3 pass while 0 fails; bitrates 0..14 pass; rates 0..2 pass.
    for (std::uint32_t layer = 0u; layer < 4u; ++layer) {
        for (std::uint32_t br = 0u; br < 16u; ++br) {
            for (std::uint32_t sr = 0u; sr < 4u; ++sr) {
                const std::uint32_t hdr =
                    0xffe00000u | (layer << 17u) | (br << 12u) | (sr << 10u);
                const int want = (layer != 0u && br != 15u && sr != 3u) ? 1 : 0;
                assert(audio_frame_header_plausible(hdr) == want);
            }
        }
    }
}

void test_audio_frame_headers_compatible() {
    assert(audio_frame_headers_compatible(0u, 0u) == 1);
    assert(audio_frame_headers_compatible(0xffffffffu, 0xffffffffu) == 1);
    assert(audio_frame_headers_compatible(0u, 0xffffffffu) == 0);
    assert(audio_frame_headers_compatible(0xfffb9000u, 0xfffba200u) == 1);

    // Every individual differing bit on zero and all-ones backgrounds.
    for (unsigned bit = 0u; bit < 32u; ++bit) {
        const std::uint32_t delta = 1u << bit;
        const bool in_eq_mask = (delta & 0xfffe0c00u) != 0u;
        // On background 0, flipping one bit of 0xc0 keeps mono false (0 vs 1/2 -> compatible).
        const int want_on_zero = in_eq_mask ? 0 : 1;
        // On background ~0, flipping one bit of 0xc0 turns mono (3) into non-mono (1/2 -> incompatible).
        const int want_on_ones = (in_eq_mask || (delta & 0xc0u) != 0u) ? 0 : 1;
        assert(audio_frame_headers_compatible(0u, delta) == want_on_zero);
        assert(audio_frame_headers_compatible(delta, 0u) == want_on_zero);
        assert(audio_frame_headers_compatible(~0u, ~delta) == want_on_ones);
        assert(audio_frame_headers_compatible(~delta, ~0u) == want_on_ones);
    }

    // All 16 channel-mode pairs with arbitrary ignored-bit differences.
    const std::uint32_t ignored_mask = ~(0xfffe0c00u | 0xc0u);
    for (std::uint32_t a = 0u; a < 4u; ++a) {
        for (std::uint32_t b = 0u; b < 4u; ++b) {
            const std::uint32_t h1 = 0xfffa0800u | (a << 6u);
            const std::uint32_t h2 = 0xfffa0800u | (b << 6u) | ignored_mask;
            assert(audio_frame_headers_compatible(h1, h2) == ((a == 3u) == (b == 3u) ? 1 : 0));
        }
    }

    // Breaking any bit in 0xfffe0c00 rejects across all channel modes.
    for (unsigned bit = 0u; bit < 32u; ++bit) {
        if (((1u << bit) & 0xfffe0c00u) == 0u) {
            continue;
        }
        for (std::uint32_t a = 0u; a < 4u; ++a) {
            for (std::uint32_t b = 0u; b < 4u; ++b) {
                assert(audio_frame_headers_compatible(
                           0xfffa0800u | (a << 6u),
                           (0xfffa0800u ^ (1u << bit)) | (b << 6u)) == 0);
            }
        }
    }
}

struct FrameReuseTestEnv {
    std::vector<std::string> events;
    std::size_t last_copy_size = 999u;
    std::uint8_t seen_first_byte_in_read16 = 0u;
    std::uint32_t read16_override = 0xbeefu;
};

void* hook_frame_copy(void* dst, const void* src, std::size_t bytes, void* user_data) {
    auto* env = static_cast<FrameReuseTestEnv*>(user_data);
    env->events.push_back("copy");
    env->last_copy_size = bytes;
    if (bytes > 0u) {
        std::memcpy(dst, src, bytes);
    }
    return dst;
}

std::uint32_t hook_frame_read16(AudioDecoder* decoder,
                                AudioBitstreamState* bs,
                                void* user_data) {
    auto* env = static_cast<FrameReuseTestEnv*>(user_data);
    env->events.push_back("read16");
    assert(decoder->state_6d04 == 1u && decoder->state_6d08 == 1u);
    assert(decoder->bitstream_bit_offset == 0u && bs->bit_offset == 0u);
    assert(bs->cursor != nullptr);
    env->seen_first_byte_in_read16 = bs->cursor[0];
    bs->bit_offset = 4u;
    return env->read16_override;
}

void test_audio_frame_reuse_buffered() {
    assert(audio_frame_reuse_buffered(nullptr) == 0);

    AudioDecoder decoder{};
    std::uint8_t buffer[64]{};
    std::memset(buffer, 0xEE, sizeof(buffer));
    AudioBitstreamState bs{7u, buffer + 30};
    AudioFrameReuseHooks hooks{buffer + 8, &bs, nullptr, nullptr, nullptr};

    // 1. frame_count == 0 -> returns 0 with zero writes to decoder, bitstream, or buffer.
    std::memset(static_cast<void*>(&decoder), 0xAA, sizeof(decoder));
    decoder.format_state.frame_count = 0u;
    decoder.frame_repeats = 5u;
    AudioDecoder snapshot = decoder;
    assert(audio_frame_reuse_buffered(&decoder, hooks) == 0);
    assert(std::memcmp(&decoder, &snapshot, sizeof(decoder)) == 0);
    assert(bs.bit_offset == 7u && bs.cursor == buffer + 30);
    assert(buffer[8] == 0xEE);

    // 2. repeats == 0 with nonzero frame_count -> seeds repeats = frame_count - 1 and returns 0.
    const std::uint32_t seed_counts[] = {1u, 2u, 0x80000000u, 0xffffffffu};
    for (std::uint32_t fc : seed_counts) {
        std::memset(static_cast<void*>(&decoder), 0xAA, sizeof(decoder));
        decoder.format_state.frame_count = fc;
        decoder.frame_repeats = 0u;
        bs = AudioBitstreamState{5u, buffer + 20};
        snapshot = decoder;
        assert(audio_frame_reuse_buffered(&decoder, hooks) == 0);
        snapshot.frame_repeats = fc - 1u;
        assert(std::memcmp(&decoder, &snapshot, sizeof(decoder)) == 0);
        assert(bs.bit_offset == 5u && bs.cursor == buffer + 20);
    }

    // 3. Nonzero repeats with mode == 3 and read_prefix != 0 using default memcpy + audio_bitstream_read16.
    std::memset(static_cast<void*>(&decoder), 0xAA, sizeof(decoder));
    std::memset(buffer, 0xCC, sizeof(buffer));
    for (std::size_t i = 0; i < sizeof(decoder.saved_frame_bytes); ++i) {
        decoder.saved_frame_bytes[i] = static_cast<std::uint8_t>(0x20u + i);
    }
    decoder.format_state.frame_count = 3u;
    decoder.frame_repeats = 0x80000000u;
    decoder.frame_mode = 3u;
    decoder.frame_copy_size = 16u;
    decoder.frame_read_prefix = 0xffffffffu;
    decoder.bitstream_bit_offset = 7u;
    bs = AudioBitstreamState{7u, buffer + 40};

    snapshot = decoder;
    assert(audio_frame_reuse_buffered(&decoder, hooks) == 1);
    assert(decoder.frame_repeats == 0x7fffffffu);
    assert(decoder.state_6d04 == 1u && decoder.state_6d08 == 1u);
    assert(decoder.bitstream_bit_offset == 0u);
    assert(decoder.frame_prefix == 0x2021u); // Big-endian first 16 bits of saved_frame_bytes!
    assert(bs.bit_offset == 0u && bs.cursor == buffer + 10);
    assert(std::memcmp(buffer + 8, decoder.saved_frame_bytes, 16u) == 0);
    assert(buffer[7] == 0xCC && buffer[24] == 0xCC);
    // Verify no other bytes of AudioDecoder changed.
    snapshot.frame_repeats = 0x7fffffffu;
    snapshot.state_6d04 = 1u;
    snapshot.state_6d08 = 1u;
    snapshot.bitstream_bit_offset = 0u;
    snapshot.frame_prefix = 0x2021u;
    assert(std::memcmp(&decoder, &snapshot, sizeof(decoder)) == 0);

    // 4. Non-mode-3 skips copy; read_prefix == 0 skips read16.
    std::memset(buffer, 0x77, sizeof(buffer));
    decoder.frame_repeats = 1u;
    decoder.frame_mode = 2u;
    decoder.frame_read_prefix = 0u;
    decoder.frame_prefix = 0x12345678u;
    bs = AudioBitstreamState{3u, buffer + 50};
    assert(audio_frame_reuse_buffered(&decoder, hooks) == 1);
    assert(decoder.frame_repeats == 0u);
    assert(decoder.frame_prefix == 0x12345678u);
    assert(bs.bit_offset == 0u && bs.cursor == buffer + 8);
    assert(buffer[8] == 0x77);

    // 5. Hook ordering: copy_bytes (including copy_size == 0) executes before read16 hook.
    FrameReuseTestEnv env{};
    AudioFrameReuseHooks audited_hooks{
        buffer + 8, &bs, &hook_frame_copy, &hook_frame_read16, &env};
    decoder.frame_repeats = 2u;
    decoder.frame_mode = 3u;
    decoder.frame_copy_size = 0u;
    decoder.frame_read_prefix = 1u;
    buffer[8] = 0x99u;
    assert(audio_frame_reuse_buffered(&decoder, audited_hooks) == 1);
    assert(env.events == (std::vector<std::string>{"copy", "read16"}));
    assert(env.last_copy_size == 0u);
    assert(env.seen_first_byte_in_read16 == 0x99u);
    assert(decoder.frame_prefix == 0xbeefu);
    assert(decoder.bitstream_bit_offset == 4u);
}

void test_audio_unity_arrays_initialize() {
    audio_unity_arrays_initialize(nullptr);

    AudioDecoder decoder{};
    AudioDecoder initial{};
    for (unsigned mode = 0u; mode < 4u; ++mode) {
        auto* raw = reinterpret_cast<std::uint8_t*>(&decoder);
        for (std::size_t i = 0; i < sizeof(decoder); ++i) {
            raw[i] = mode == 0u ? 0x00u
                   : mode == 1u ? 0xffu
                   : static_cast<std::uint8_t>((i * (mode == 2u ? 37u : 131u) + 19u) ^ (i >> 3u));
        }
        initial = decoder;

        for (unsigned repeat = 0u; repeat < 2u; ++repeat) {
            audio_unity_arrays_initialize(&decoder);
            assert(decoder.unity_word_2448 == 0u);
            for (std::size_t j = 0; j < 32u; ++j) {
                std::uint32_t bits_first = 0u;
                std::uint32_t bits_second = 0u;
                std::memcpy(&bits_first, &decoder.unity_first[j], sizeof(bits_first));
                std::memcpy(&bits_second, &decoder.unity_second[j], sizeof(bits_second));
                assert(bits_first == 0x3f800000u);
                assert(bits_second == 0x3f800000u);
            }
            // Every byte outside [0x2448, 0x254C) must remain identical to initial.
            const auto* init_raw = reinterpret_cast<const std::uint8_t*>(&initial);
            for (std::size_t i = 0; i < sizeof(decoder); ++i) {
                if (i < 0x2448u || i >= 0x254cu) {
                    assert(raw[i] == init_raw[i]);
                }
            }
        }
    }
}

void test_audio_index_compact_even() {
    audio_index_compact_even(nullptr);

    // Null entries with count 0 or 1 must return safely without mutating fields.
    for (std::uint32_t n = 0u; n < 2u; ++n) {
        AudioIndex idx{nullptr, 0xffffffffu, 0x89abcdefu, 0x13579bdfu, n, 0xfedcba98u};
        audio_index_compact_even(&idx);
        assert(idx.entries == nullptr && idx.stride == 0xffffffffu &&
               idx.covered_units == 0x89abcdefu && idx.capacity == 0x13579bdfu &&
               idx.count == n && idx.growth == 0xfedcba98u);
    }

    // Compact counts 0..65 across wrapping stride boundaries, repeating 10 passes each.
    const std::uint32_t strides[] = {0u, 1u, 2u, 3u, 0x7fffffffu, 0x80000000u, 0xffffffffu, 0x12345678u};
    for (std::uint32_t stride : strides) {
        for (std::uint32_t n = 0u; n <= 65u; ++n) {
            std::uint32_t storage[70]{};
            std::uint32_t before[70]{};
            for (std::uint32_t i = 0u; i < 70u; ++i) {
                storage[i] = (i + n * 313u + stride) ^ 0xa5a55a5au;
            }
            AudioIndex idx{storage + 2, stride, 0x89abcdefu, 0x13579bdfu, n, 0xfedcba98u};
            for (unsigned pass = 0u; pass < 10u; ++pass) {
                const std::uint32_t old_count = idx.count;
                const std::uint32_t old_stride = idx.stride;
                const std::uint32_t old_covered = idx.covered_units;
                std::memcpy(before, storage, sizeof(storage));

                audio_index_compact_even(&idx);

                const std::uint32_t exp_count = old_count < 2u ? old_count : (old_count >> 1u);
                const std::uint32_t exp_stride = old_count < 2u ? old_stride : (old_stride * 2u);
                const std::uint32_t exp_covered =
                    old_count < 2u ? old_covered : (exp_count * exp_stride);
                assert(idx.entries == storage + 2);
                assert(idx.count == exp_count);
                assert(idx.stride == exp_stride);
                assert(idx.covered_units == exp_covered);
                assert(idx.capacity == 0x13579bdfu);
                assert(idx.growth == 0xfedcba98u);
                for (std::uint32_t i = 0u; i < 70u; ++i) {
                    const std::uint32_t expected =
                        (old_count >= 2u && i >= 2u && i < exp_count + 2u)
                            ? before[2u + (i - 2u) * 2u]
                            : before[i];
                    assert(storage[i] == expected);
                }
            }
        }
    }
}

void test_audio_resample_phase_at_count() {
    // Nonpositive counts return 0x4000 even for null decoder.
    assert(audio_resample_phase_at_count(nullptr, 0) == 0x4000);
    assert(audio_resample_phase_at_count(nullptr, -1) == 0x4000);
    assert(audio_resample_phase_at_count(nullptr, std::numeric_limits<std::int32_t>::min()) == 0x4000);
    assert(audio_resample_phase_at_count(nullptr, 5) == 0x4000);

    AudioDecoder decoder{};
    std::memset(static_cast<void*>(&decoder), 0x5A, sizeof(decoder));

    // Zero increment holds phase at 0x4000 across all positive counts.
    decoder.resample_step_q15 = 0;
    decoder.resample_chunk_input_limit = 1152;
    assert(audio_resample_phase_at_count(&decoder, 10) == 0x4000);

    // Unity 1:1 step (32768) wraps cleanly modulo 32768 back to 0x4000.
    decoder.resample_step_q15 = 32768;
    decoder.resample_chunk_input_limit = 1152;
    assert(audio_resample_phase_at_count(&decoder, 1) == 0x4000);
    assert(audio_resample_phase_at_count(&decoder, 17) == 0x4000);

    // 1.5x step (49152) with chunk limit 1: 0x4000 + 0xc000 = 0x10000 -> 0 -> 0x4000 -> ...
    decoder.resample_step_q15 = 49152;
    decoder.resample_chunk_input_limit = 1;
    assert(audio_resample_phase_at_count(&decoder, 1) == 0);
    assert(audio_resample_phase_at_count(&decoder, 2) == 0x4000);
    assert(audio_resample_phase_at_count(&decoder, 3) == 0);

    // Negative / signed-overflow 32-bit wraparound cases (matches source-982 semantics).
    // increment = 0x7fffffff * 1 = 0x7fffffff:
    // step 1: sum = 0x4000 + 0x7fffffff = 0x80003fff (negative in i32: -0x7fffc001)
    //         -(0x7fffc001 % 0x8000) = -0x4001 = -16385.
    decoder.resample_step_q15 = 0x7fffffff;
    decoder.resample_chunk_input_limit = 1;
    const AudioDecoder before = decoder;
    assert(audio_resample_phase_at_count(&decoder, 1) == -16385);
    // step 2: sum = (-16385 as u32 = 0xffffbfff) + 0x7fffffff = 0x7fffbffe -> % 0x8000 = 0x3ffe (16382).
    assert(audio_resample_phase_at_count(&decoder, 2) == 16382);
    // Boundary sum == 0x80000000 -> negative remainder 0.
    decoder.resample_step_q15 = static_cast<std::int32_t>(0x7fffc000u);
    decoder.resample_chunk_input_limit = 1;
    assert(audio_resample_phase_at_count(&decoder, 1) == 0);
    // Negative increment (-1): 0x4000 - 1 = 0x3fff; after 0x4001 steps reaches -1.
    decoder.resample_step_q15 = -1;
    decoder.resample_chunk_input_limit = 1;
    assert(audio_resample_phase_at_count(&decoder, 1) == 0x3fff);
    assert(audio_resample_phase_at_count(&decoder, 0x4000) == 0);
    assert(audio_resample_phase_at_count(&decoder, 0x4001) == -1);
    assert(audio_resample_phase_at_count(&decoder, 0x4002) == -2);

    // Ensure non-positive counts also leave decoder completely untouched.
    decoder.resample_step_q15 = 0x7fffffff;
    decoder.resample_chunk_input_limit = 1;
    assert(audio_resample_phase_at_count(&decoder, 0) == 0x4000);
    assert(audio_resample_phase_at_count(&decoder, -5) == 0x4000);
    assert(std::memcmp(&decoder, &before, sizeof(decoder)) == 0);
}

void test_buffer_pack_high_three_bytes() {
    buffer_pack_high_three_bytes(nullptr);

    // Null data pointer is valid for sizes 0..3 and only clears size to 0.
    for (std::uint32_t sz = 0u; sz <= 3u; ++sz) {
        AudioByteBuffer b{nullptr, 0x13579bdfu, sz};
        buffer_pack_high_three_bytes(&b);
        assert(b.data == nullptr);
        assert(b.unknown_04 == 0x13579bdfu);
        assert(b.size == 0u);
    }

    // Exercise lengths 0..67 and 1027 with external guards and untouched trailing bytes.
    std::vector<std::uint32_t> lengths;
    for (std::uint32_t len = 0u; len <= 67u; ++len) {
        lengths.push_back(len);
    }
    lengths.push_back(1027u);

    for (const std::uint32_t len : lengths) {
        std::vector<std::uint8_t> storage(len + 16u, 0xEEu);
        for (std::uint32_t i = 0u; i < len; ++i) {
            storage[8u + i] = static_cast<std::uint8_t>((i * 37u + 13u) & 0xffu);
        }
        const std::vector<std::uint8_t> original = storage;
        AudioByteBuffer b{storage.data() + 8u, 0xCAFEBABEu, len};
        buffer_pack_high_three_bytes(&b);

        const std::uint32_t groups = len / 4u;
        const std::uint32_t expected_size = groups * 3u;
        assert(b.data == storage.data() + 8u);
        assert(b.unknown_04 == 0xCAFEBABEu);
        assert(b.size == expected_size);

        // External guards intact.
        for (std::size_t i = 0u; i < 8u; ++i) {
            assert(storage[i] == 0xEEu);
            assert(storage[8u + len + i] == 0xEEu);
        }
        // Packed bytes match bytes 1,2,3 of each 4-byte group.
        for (std::uint32_t g = 0u; g < groups; ++g) {
            assert(storage[8u + g * 3u + 0u] == original[8u + g * 4u + 1u]);
            assert(storage[8u + g * 3u + 1u] == original[8u + g * 4u + 2u]);
            assert(storage[8u + g * 3u + 2u] == original[8u + g * 4u + 3u]);
        }
        // Discarded tail bytes remain unchanged.
        for (std::uint32_t i = expected_size; i < len; ++i) {
            assert(storage[8u + i] == original[8u + i]);
        }
    }

    // Consecutive in-place conversions: 16 -> 12 -> 9 bytes.
    std::uint8_t seq[16]{};
    for (std::uint32_t i = 0u; i < 16u; ++i) {
        seq[i] = static_cast<std::uint8_t>(i + 1u);
    }
    AudioByteBuffer chained{seq, 77u, 16u};
    buffer_pack_high_three_bytes(&chained);
    assert(chained.size == 12u);
    const std::uint8_t after_first[12] = {2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15, 16};
    assert(std::memcmp(seq, after_first, sizeof(after_first)) == 0);
    buffer_pack_high_three_bytes(&chained);
    assert(chained.size == 9u);
    const std::uint8_t after_second[9] = {3, 4, 6, 8, 10, 11, 14, 15, 16};
    assert(std::memcmp(seq, after_second, sizeof(after_second)) == 0);
    assert(chained.unknown_04 == 77u);
}

void test_audio_flag_selected_product() {
    assert(audio_flag_selected_product(nullptr, 7u) == 0u);

    auto decoder = std::make_unique<AudioDecoder>();
    std::memset(static_cast<void*>(decoder.get()), 0xA5, sizeof(AudioDecoder));
    decoder->output_flags = 0u;
    decoder->output_ordinary_factor = 3u;
    decoder->output_common_factor = 5u;
    const AudioDecoder snapshot = *decoder;
    assert(audio_flag_selected_product(decoder.get(), 7u) == 105u);
    assert(std::memcmp(decoder.get(), &snapshot, sizeof(AudioDecoder)) == 0);

    // Unrelated bits set, bit 0x4000 clear -> ordinary path.
    decoder->output_flags = 0xffffbfffu;
    assert(audio_flag_selected_product(decoder.get(), 7u) == 105u);

    // Isolated 0x4000 bit -> (common * multiplier) << 2 = (5 * 7) * 4 = 140.
    decoder->output_flags = kAudioFlag24BitOutput;
    assert(audio_flag_selected_product(decoder.get(), 7u) == 140u);

    // All flags set -> shift path, wrapping modulo 2^32.
    decoder->output_flags = 0xffffffffu;
    decoder->output_common_factor = 0x40000001u;
    decoder->output_ordinary_factor = 0xdeadbeefu;
    assert(audio_flag_selected_product(decoder.get(), 3u) == 12u);

    // Ordinary path 32-bit wraparound.
    decoder->output_flags = 0u;
    decoder->output_common_factor = 0x10001u;
    decoder->output_ordinary_factor = 0x10001u;
    assert(audio_flag_selected_product(decoder.get(), 0x10001u) == 0x00030001u);
}

struct ResetCallRecord {
    void* dst = nullptr;
    int value = 0;
    std::size_t bytes = 0;
};

struct ResetTestEnv {
    std::vector<std::string> events;
    std::vector<ResetCallRecord> fills;
    std::vector<void*> freed;
    std::uint32_t resolved_backend_addr = 0;
    bool close_mutates_state_0004 = false;
    std::uint32_t new_state_0004 = 0;
};

void* spy_fill_memory(void* dst, int value, std::size_t bytes, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("fill");
    env->fills.push_back(ResetCallRecord{dst, value, bytes});
    if (dst != nullptr && bytes != 0u) {
        std::memset(dst, value, bytes);
    }
    return dst;
}

std::int32_t spy_reset_buffers(AudioDecoder* /*decoder*/, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("reset_buffers");
    return 0;
}

void spy_reset_stream(AudioDecoder* /*decoder*/, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("reset_stream");
}

void spy_reset_free(void* block, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("free");
    env->freed.push_back(block);
}

void spy_close_callback(AudioDecoder* decoder, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("close_cb");
    if (env->close_mutates_state_0004) {
        decoder->state_0004 = env->new_state_0004;
    }
}

AudioCloseCallbackFn spy_resolve_close(std::uint32_t backend_addr, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("resolve_close");
    env->resolved_backend_addr = backend_addr;
    return &spy_close_callback;
}

std::int32_t spy_reset_state(AudioDecoder* /*decoder*/, void* user_data) {
    auto* env = static_cast<ResetTestEnv*>(user_data);
    env->events.push_back("reset_state");
    return 0;
}

void test_audio_decoder_reset_buffers_state_and_close() {
    assert(audio_decoder_reset_buffers(nullptr) == -1);
    assert(audio_decoder_reset_state(nullptr) == -1);
    assert(audio_decoder_close_reset(nullptr) == -1);

    // 1. audio_decoder_reset_buffers: exact regions, order, and preserved sentinels.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        std::memset(static_cast<void*>(decoder.get()), 0xCC, sizeof(AudioDecoder));
        std::uint8_t external_buf[40];
        std::memset(external_buf, 0xDD, sizeof(external_buf));
        decoder->external_buffer_size_2434 = 32u;

        std::uint8_t* ptr_6ca8 = nullptr;
        std::uint8_t* ptr_6cac = nullptr;
        ResetTestEnv env{};
        AudioDecoderResetBuffersHooks hooks{};
        hooks.external_buffer = external_buf;
        hooks.self_address_32 = 0x10000000u;
        hooks.out_buffered_6ca8 = &ptr_6ca8;
        hooks.out_buffered_6cac = &ptr_6cac;
        hooks.fill_memory = &spy_fill_memory;
        hooks.user_data = &env;

        assert(audio_decoder_reset_buffers(decoder.get(), hooks) == 0);
        assert(env.fills.size() == 3u);
        assert(env.fills[0].dst == external_buf && env.fills[0].value == 0 && env.fills[0].bytes == 32u);
        assert(env.fills[1].dst == decoder->decode_buffer_4da8 && env.fills[1].value == 0 &&
               env.fills[1].bytes == 0x1f00u);
        assert(env.fills[2].dst == decoder->decode_buffer_0008 && env.fills[2].value == 0 &&
               env.fills[2].bytes == 0x2400u);

        for (std::size_t i = 0u; i < 32u; ++i) {
            assert(external_buf[i] == 0u);
        }
        for (std::size_t i = 32u; i < 40u; ++i) {
            assert(external_buf[i] == 0xDDu);
        }
        assert(decoder->state_6ce0 == 0u);
        assert(decoder->state_6cb0 == 0u);
        assert(decoder->state_4da4 == 0u);
        assert(decoder->state_2408 == 0u);
        assert(decoder->state_240c == 0u);
        assert(decoder->buffered_ptr_6ca8 == 0x10005d28u);
        assert(decoder->buffered_ptr_6cac == 0x10005d28u);
        assert(ptr_6ca8 == &decoder->decode_buffer_4da8[0x5d28u - 0x4da8u]);
        assert(ptr_6cac == &decoder->decode_buffer_4da8[0x5d28u - 0x4da8u]);
        for (std::size_t i = 0u; i < 0x22u; ++i) {
            assert(decoder->saved_frame_bytes[i] == 0u);
        }
        // Bytes +0x256E..+0x256F must remain untouched.
        assert(decoder->saved_frame_bytes[0x22u] == 0xCCu);
        assert(decoder->saved_frame_bytes[0x23u] == 0xCCu);
        // Untouched sentinels around cleared fields.
        assert(decoder->state_0004 == 0xCCCCCCCCu);
        assert(decoder->frame_repeats == 0xCCCCCCCCu);
        assert(decoder->state_6cd8 == 0xCCCCCCCCu);
        assert(decoder->state_6cdc == 0xCCCCCCCCu);
        assert(decoder->state_6ce4 == 0xCCCCCCCCu);
    }

    // 2. audio_decoder_reset_state: call order and conditional +0x4D40 free.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        std::memset(static_cast<void*>(decoder.get()), 0xAA, sizeof(AudioDecoder));
        int dummy_heap = 42;
        void* heap_ptr = &dummy_heap;
        decoder->heap_buffer_addr_4d40 = 0x00443322u;

        ResetTestEnv env{};
        AudioDecoderResetStateHooks hooks{};
        hooks.reset_buffers = &spy_reset_buffers;
        hooks.reset_stream = &spy_reset_stream;
        hooks.heap_buffer_4d40 = &heap_ptr;
        hooks.free_block = &spy_reset_free;
        hooks.user_data = &env;

        assert(audio_decoder_reset_state(decoder.get(), hooks) == 0);
        assert(env.events.size() == 3u);
        assert(env.events[0] == "reset_buffers");
        assert(env.events[1] == "reset_stream");
        assert(env.events[2] == "free");
        assert(env.freed.size() == 1u && env.freed[0] == &dummy_heap);
        assert(heap_ptr == nullptr);
        assert(decoder->heap_buffer_addr_4d40 == 0u);
        assert(decoder->state_6cd0 == 0u);
        assert(decoder->state_6cc4 == 1u);
        assert(decoder->state_6cc8 == 0u);
        assert(decoder->unknown_6ccc == 0xAAAAAAAAu);

        // When heap_ptr is null, free_block must not be called.
        env.events.clear();
        env.freed.clear();
        assert(audio_decoder_reset_state(decoder.get(), hooks) == 0);
        assert(env.events.size() == 2u);
        assert(env.freed.empty());
    }

    // 3. audio_decoder_close_reset: state_0004 != 0 vs == 0, callback resolution, full chain.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        std::memset(static_cast<void*>(decoder.get()), 0x77, sizeof(AudioDecoder));
        decoder->backend_table_address = kAudioCallbackBackendTableAddress;
        decoder->state_0004 = 1u;
        decoder->output_flags = 0x4001u;
        decoder->output_ordinary_factor = 9u;
        decoder->output_common_factor = 11u;
        decoder->state_6cf8 = 13u;

        ResetTestEnv env{};
        AudioDecoderCloseHooks hooks{};
        hooks.resolve_close_callback = &spy_resolve_close;
        hooks.reset_state = &spy_reset_state;
        hooks.user_data = &env;

        assert(audio_decoder_close_reset(decoder.get(), hooks) == 0);
        assert(env.resolved_backend_addr == kAudioCallbackBackendTableAddress);
        assert(env.events.size() == 3u);
        assert(env.events[0] == "resolve_close");
        assert(env.events[1] == "close_cb");
        assert(env.events[2] == "reset_state");
        assert(decoder->output_flags == 0u);
        assert(decoder->state_6cf8 == 0u);
        assert(decoder->output_common_factor == 0u);
        assert(decoder->state_0004 == 0u);
        assert(decoder->output_ordinary_factor == 9u); // preserved
    }

    // When state_0004 is 0 (or cleared by close_cb), output format fields are preserved.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        decoder->state_0004 = 1u;
        decoder->output_flags = 0x1234u;
        decoder->output_common_factor = 0x5678u;
        decoder->state_6cf8 = 0x9abcu;
        decoder->external_buffer_size_2434 = 0u;
        decoder->heap_buffer_addr_4d40 = 0u;

        ResetTestEnv env{};
        env.close_mutates_state_0004 = true;
        env.new_state_0004 = 0u;
        AudioDecoderCloseHooks hooks{};
        hooks.close_callback = &spy_close_callback;
        hooks.user_data = &env;

        // Default reset_state chains directly to audio_decoder_reset_state -> reset_buffers.
        assert(audio_decoder_close_reset(decoder.get(), hooks) == 0);
        assert(decoder->output_flags == 0x1234u);
        assert(decoder->output_common_factor == 0x5678u);
        assert(decoder->state_6cf8 == 0x9abcu);
        assert(decoder->state_6cc4 == 1u);
        assert(decoder->state_6cc8 == 0u);
        assert(decoder->state_6cd0 == 0u);
        assert(decoder->buffered_ptr_6ca8 == kAudioDecoderInternalBufferOffset);
        assert(decoder->buffered_ptr_6cac == kAudioDecoderInternalBufferOffset);
    }
}

struct CacheAllocEnv {
    std::vector<void*> freed;
    std::vector<std::size_t> alloc_sizes;
    std::size_t fail_after = std::numeric_limits<std::size_t>::max();
    std::size_t alloc_calls = 0;
};

void* spy_cache_alloc(std::size_t bytes, void* user_data) {
    auto* env = static_cast<CacheAllocEnv*>(user_data);
    env->alloc_sizes.push_back(bytes);
    if (env->alloc_calls >= env->fail_after) {
        ++env->alloc_calls;
        return nullptr;
    }
    ++env->alloc_calls;
    return std::malloc(bytes == 0u ? 1u : bytes);
}

void spy_cache_free(void* block, void* user_data) {
    auto* env = static_cast<CacheAllocEnv*>(user_data);
    env->freed.push_back(block);
    std::free(block);
}

void spy_cache_record_only_free(void* block, void* user_data) {
    auto* env = static_cast<CacheAllocEnv*>(user_data);
    env->freed.push_back(block);
}

std::int32_t spy_rebalance_fail(AudioChunkBuffer* /*buffer*/, void* user_data) {
    auto* called = static_cast<int*>(user_data);
    ++(*called);
    return -1;
}

void test_audio_buffer_cache_dispose_rebalance_and_reset() {
    audio_buffer_dispose_cached(nullptr);
    assert(audio_buffer_rebalance_cache(nullptr) == -1);
    assert(audio_buffer_reset(nullptr) == -1);

    // 1. audio_buffer_dispose_cached: exact data-before-node free order, including null data.
    {
        std::uint8_t payload0[4]{};
        std::uint8_t payload2[4]{};
        AudioChunk n2{payload2, 3, 4, nullptr};
        AudioChunk n1{nullptr, 0, 0, &n2};
        AudioChunk n0{payload0, 2, 4, &n1};
        AudioChunkBuffer buf{};
        buf.other[kAudioChunkBufferCachedCountIndex] = 3u;
        buf.other[kAudioChunkBufferRecycledRawIndex] = 0xdeadbeefu;
        buf.cached_head = &n0;

        CacheAllocEnv env{};
        AudioBufferCacheHooks hooks{nullptr, &spy_cache_record_only_free, &env};
        audio_buffer_dispose_cached(&buf, hooks);

        assert(buf.cached_head == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 0u);
        assert(buf.other[kAudioChunkBufferRecycledRawIndex] == 0u);
        assert(env.freed.size() == 6u);
        assert(env.freed[0] == payload0);
        assert(env.freed[1] == &n0);
        assert(env.freed[2] == nullptr);
        assert(env.freed[3] == &n1);
        assert(env.freed[4] == payload2);
        assert(env.freed[5] == &n2);
    }

    // 2. audio_buffer_rebalance_cache: grow, trim, node failure, payload failure, standalone.
    {
        AudioChunkBuffer buf{};
        buf.other[kAudioChunkBufferChunkSizeIndex] = 64u;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 3u;

        CacheAllocEnv env{};
        AudioBufferCacheHooks hooks{&spy_cache_alloc, &spy_cache_free, &env};
        assert(audio_buffer_rebalance_cache(&buf, hooks) == 0);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 3u);
        assert(env.alloc_sizes.size() == 6u);

        std::size_t count = 0u;
        for (AudioChunk* p = buf.cached_head; p != nullptr; p = p->next) {
            assert(p->data != nullptr);
            assert(p->length == 0);
            assert(p->capacity == 64);
            ++count;
        }
        assert(count == 3u);

        // Trim from 3 down to 1: verifies head-first data-then-node free order.
        AudioChunk* const head0 = buf.cached_head;
        const void* const head0_data = head0->data;
        AudioChunk* const head1 = head0->next;
        const void* const head1_data = head1->data;
        AudioChunk* const head2 = head1->next;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 1u;
        assert(audio_buffer_rebalance_cache(&buf, hooks) == 0);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 1u);
        assert(buf.cached_head == head2);
        assert(head2->next == nullptr);
        assert(env.freed.size() == 4u);
        assert(env.freed[0] == head0_data);
        assert(env.freed[1] == head0);
        assert(env.freed[2] == head1_data);
        assert(env.freed[3] == head1);

        // Failure on payload malloc frees the freshly allocated node and returns -1.
        env.freed.clear();
        env.alloc_calls = 0u;
        env.fail_after = 1u; // node succeeds (call 0), payload fails (call 1)
        buf.other[kAudioChunkBufferCacheLimitIndex] = 2u;
        assert(audio_buffer_rebalance_cache(&buf, hooks) == -1);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 1u);
        assert(buf.cached_head == head2);
        assert(env.freed.size() == 1u && env.freed[0] != nullptr);

        // Failure on node malloc returns -1 without freeing anything.
        env.freed.clear();
        env.alloc_calls = 0u;
        env.fail_after = 0u;
        assert(audio_buffer_rebalance_cache(&buf, hooks) == -1);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 1u);
        assert(env.freed.empty());

        // Cleanup via dispose_cached.
        audio_buffer_dispose_cached(&buf, hooks);
        assert(buf.cached_head == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 0u);
    }

    // Standalone default-hook (std::malloc / std::free) round-trip.
    {
        AudioChunkBuffer buf{};
        buf.other[kAudioChunkBufferChunkSizeIndex] = 32u;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 4u;
        assert(audio_buffer_rebalance_cache(&buf) == 0);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 4u);
        buf.other[kAudioChunkBufferCacheLimitIndex] = 2u;
        assert(audio_buffer_rebalance_cache(&buf) == 0);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 2u);
        audio_buffer_dispose_cached(&buf);
        assert(buf.cached_head == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 0u);
    }

    // 3. audio_buffer_reset: recycles up to cache_limit, frees overflow, zeroes active fields.
    {
        std::uint8_t d0[8]{}, d1[8]{}, d2[8]{}, d3[8]{}, dc[8]{};
        AudioChunk c0{dc, 0, 8, nullptr};
        AudioChunk a3{d3, 4, 8, nullptr};
        AudioChunk a2{d2, 3, 8, &a3};
        AudioChunk a1{d1, 2, 8, &a2};
        AudioChunk a0{d0, 1, 8, &a1};

        AudioChunkBuffer buf{};
        buf.first = &a0;
        buf.last = &a3;
        buf.length = 10;
        buf.cursor = 5;
        buf.saved_cursor = 2;
        buf.other[kAudioChunkBufferCommittedBaseIndex] = 100u;
        buf.other[kAudioChunkBufferChunkSizeIndex] = 8u;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 3u;
        buf.other[kAudioChunkBufferCachedCountIndex] = 1u;
        buf.cached_head = &c0;

        CacheAllocEnv env{};
        AudioBufferResetHooks hooks{};
        hooks.cache_hooks.free_block = &spy_cache_record_only_free;
        hooks.cache_hooks.user_data = &env;

        assert(audio_buffer_reset(&buf, hooks) == 0);
        assert(buf.first == nullptr);
        assert(buf.last == nullptr);
        assert(buf.length == 0);
        assert(buf.cursor == 0);
        assert(buf.saved_cursor == 0);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 0u);
        assert(buf.other[kAudioChunkBufferChunkSizeIndex] == 8u);
        assert(buf.other[kAudioChunkBufferCacheLimitIndex] == 3u);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 3u);
        // a0 and a1 were pushed onto cached_head (LIFO: a1 -> a0 -> c0); a2 and a3 were freed.
        assert(buf.cached_head == &a1);
        assert(a1.next == &a0);
        assert(a0.next == &c0);
        assert(c0.next == nullptr);
        assert(a0.length == 1 && a1.length == 2); // detached nodes keep fields intact
        assert(env.freed.size() == 4u);
        assert(env.freed[0] == d2 && env.freed[1] == &a2);
        assert(env.freed[2] == d3 && env.freed[3] == &a3);
    }

    // Rebalance failure status survives active-field zeroing.
    {
        AudioChunkBuffer buf{};
        buf.last = reinterpret_cast<AudioChunk*>(0x1234u);
        buf.length = 99;
        buf.cursor = 11;
        buf.saved_cursor = 7;
        buf.other[kAudioChunkBufferCommittedBaseIndex] = 55u;
        int rebalance_calls = 0;
        AudioBufferResetHooks hooks{};
        hooks.rebalance_cache = &spy_rebalance_fail;
        hooks.user_data = &rebalance_calls;

        assert(audio_buffer_reset(&buf, hooks) == -1);
        assert(rebalance_calls == 1);
        assert(buf.first == nullptr);
        assert(buf.last == nullptr);
        assert(buf.length == 0);
        assert(buf.cursor == 0);
        assert(buf.saved_cursor == 0);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 0u);
    }
}

struct BackendInitSpy {
    int rebalance_calls = 0;
    AudioBuffer32* seen_buf = nullptr;
    AudioBuffer32 snapshot_at_call{};
};

std::int32_t spy_backend_rebalance_fail(AudioBuffer32* buf, void* user_data) {
    auto* spy = static_cast<BackendInitSpy*>(user_data);
    ++spy->rebalance_calls;
    spy->seen_buf = buf;
    spy->snapshot_at_call = *buf;
    return -1; // Failure must be ignored by audio_buffered_backend_initialize.
}

struct CallbackSelectSpy {
    int calls = 0;
    std::uint32_t seen_table_addr = 0;
    std::int32_t seen_state_6d40 = 0;
    std::uint32_t seen_flags = 0;
    std::uint32_t seen_default_handle = 0;
    std::uint32_t seen_alt_handle = 0;
    std::int32_t return_value = 0;
};

std::uint32_t read_u32_le_test(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

std::int32_t spy_callback_backend_init(AudioDecoder* decoder, void* user_data) {
    auto* spy = static_cast<CallbackSelectSpy*>(user_data);
    ++spy->calls;
    spy->seen_table_addr = decoder->backend_table_address;
    spy->seen_state_6d40 = decoder->state_6d40;
    spy->seen_flags = decoder->stream_flags;
    spy->seen_default_handle = read_u32_le_test(&decoder->unknown_6D48[0]);
    spy->seen_alt_handle = read_u32_le_test(&decoder->unknown_6D48[4]);
    return spy->return_value;
}

AudioBackendInitFn spy_resolve_backend_init(std::uint32_t table_addr, void* user_data) {
    auto* spy = static_cast<CallbackSelectSpy*>(user_data);
    spy->seen_table_addr = table_addr;
    return &spy_callback_backend_init;
}

void test_audio_buffered_backend_initialize_and_callback_select() {
    assert(audio_buffered_backend_initialize(nullptr) == -1);
    assert(audio_callback_backend_select(nullptr, 0u) == -1);

    // 1. audio_buffered_backend_initialize: zeroes active fields, preserves cache config,
    //    ignores rebalance failure, ORs stream_flags |= 8, clears state_6d40 & cached_position.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        decoder->buffer.head = 0x1111u;
        decoder->buffer.tail = 0x2222u;
        decoder->buffer.buffered_bytes = 0x3333u;
        decoder->buffer.position = 0x4444u;
        decoder->buffer.checkpoint = 0x5555u;
        decoder->buffer.committed_base = 0x6666u;
        decoder->buffer.unknown_18 = 4096u;
        decoder->buffer.recycle_limit = 4u;
        decoder->buffer.recycled_count = 2u;
        decoder->buffer.recycled = 0x7777u;
        decoder->stream_flags = 0x41u;
        decoder->state_6d40 = 99;
        decoder->cached_position = 12345u;

        BackendInitSpy spy{};
        AudioBufferedBackendInitHooks hooks{};
        hooks.rebalance_cache = &spy_backend_rebalance_fail;
        hooks.user_data = &spy;

        assert(audio_buffered_backend_initialize(decoder.get(), hooks) == 0);
        assert(spy.rebalance_calls == 1);
        assert(spy.seen_buf == &decoder->buffer);
        // Active fields were zeroed BEFORE rebalance_cache was invoked.
        assert(spy.snapshot_at_call.head == 0u && spy.snapshot_at_call.tail == 0u &&
               spy.snapshot_at_call.buffered_bytes == 0u && spy.snapshot_at_call.position == 0u &&
               spy.snapshot_at_call.checkpoint == 0u && spy.snapshot_at_call.committed_base == 0u);
        assert(decoder->buffer.unknown_18 == 4096u);
        assert(decoder->buffer.recycle_limit == 4u);
        assert(decoder->buffer.recycled_count == 2u);
        assert(decoder->buffer.recycled == 0x7777u);
        assert(decoder->stream_flags == 0x49u);
        assert(decoder->state_6d40 == 0);
        assert(decoder->cached_position == 0u);
    }

    // Portable chunk_buffer path: chains into audio_buffer_rebalance_cache and syncs count.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        AudioChunkBuffer chunk_buf{};
        chunk_buf.length = 50;
        chunk_buf.cursor = 10;
        chunk_buf.other[kAudioChunkBufferCommittedBaseIndex] = 77u;
        chunk_buf.other[kAudioChunkBufferChunkSizeIndex] = 16u;
        chunk_buf.other[kAudioChunkBufferCacheLimitIndex] = 2u;

        AudioBufferedBackendInitHooks hooks{};
        hooks.chunk_buffer = &chunk_buf;
        assert(audio_buffered_backend_initialize(decoder.get(), hooks) == 0);
        assert(chunk_buf.length == 0 && chunk_buf.cursor == 0);
        assert(chunk_buf.other[kAudioChunkBufferCommittedBaseIndex] == 0u);
        assert(chunk_buf.other[kAudioChunkBufferCachedCountIndex] == 2u);
        assert(decoder->buffer.recycled_count == 2u);
        assert(decoder->stream_flags == kStreamFlagSuppressPositionAccounting);
        audio_buffer_dispose_cached(&chunk_buf);
    }

    // 2. audio_callback_backend_select: state setup before callback and sign normalization.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        decoder->stream_flags = 0x12345678u;
        decoder->state_6d40 = 77;
        decoder->backend_table_address = 0x11111111u;

        CallbackSelectSpy spy{};
        spy.return_value = 0;
        AudioCallbackBackendSelectHooks hooks{};
        hooks.resolve_init_backend = &spy_resolve_backend_init;
        hooks.user_data = &spy;

        assert(audio_callback_backend_select(decoder.get(), 0x89abcdefu, hooks) == 0);
        assert(spy.calls == 1);
        assert(spy.seen_table_addr == kAudioCallbackBackendTableAddress);
        assert(spy.seen_state_6d40 == -1);
        assert(spy.seen_flags == kStreamFlagAlternateInput);
        assert(spy.seen_default_handle == 0xffffffffu);
        assert(spy.seen_alt_handle == 0x89abcdefu);

        // Positive values normalize to 0; negative values normalize to -1.
        spy.return_value = 42;
        assert(audio_callback_backend_select(decoder.get(), 1u, hooks) == 0);
        spy.return_value = std::numeric_limits<std::int32_t>::max();
        assert(audio_callback_backend_select(decoder.get(), 2u, hooks) == 0);
        spy.return_value = -1;
        assert(audio_callback_backend_select(decoder.get(), 3u, hooks) == -1);
        spy.return_value = std::numeric_limits<std::int32_t>::min();
        assert(audio_callback_backend_select(decoder.get(), 4u, hooks) == -1);

        // Null callback returns -1 after applying fields.
        assert(audio_callback_backend_select(decoder.get(), 0x55aa55aau) == -1);
        assert(decoder->backend_table_address == kAudioCallbackBackendTableAddress);
        assert(read_u32_le_test(&decoder->unknown_6D48[4]) == 0x55aa55aau);
    }
}

struct AudioAllocSpy {
    std::vector<std::string> events;
    std::vector<void*> freed;
    std::vector<std::size_t> alloc_sizes;
    std::vector<std::size_t> realloc_sizes;
    bool fail_alloc = false;
    bool fail_realloc = false;
    std::uint8_t fill_byte = 0u;
    bool fill_new_memory = false;
};

void* spy_audio_alloc(std::size_t bytes, void* user_data) {
    auto* env = static_cast<AudioAllocSpy*>(user_data);
    env->events.push_back("malloc");
    env->alloc_sizes.push_back(bytes);
    if (env->fail_alloc) {
        return nullptr;
    }
    const std::size_t alloc_bytes = bytes == 0u ? 1u : bytes;
    void* const ptr = std::malloc(alloc_bytes);
    if (ptr != nullptr && env->fill_new_memory && bytes > 0u) {
        std::memset(ptr, env->fill_byte, bytes);
    }
    return ptr;
}

void* spy_audio_realloc(void* block, std::size_t bytes, void* user_data) {
    auto* env = static_cast<AudioAllocSpy*>(user_data);
    env->events.push_back("realloc");
    env->realloc_sizes.push_back(bytes);
    if (env->fail_realloc) {
        return nullptr;
    }
    return std::realloc(block, bytes == 0u ? 1u : bytes);
}

void spy_audio_free(void* block, void* user_data) {
    auto* env = static_cast<AudioAllocSpy*>(user_data);
    env->events.push_back("free");
    env->freed.push_back(block);
    std::free(block);
}

void spy_audio_free_record_only(void* block, void* user_data) {
    auto* env = static_cast<AudioAllocSpy*>(user_data);
    env->events.push_back("free");
    env->freed.push_back(block);
}

void test_audio_storage_resize() {
    assert(audio_storage_resize(nullptr, 16u) == 0);

    AudioAllocSpy env{};
    AudioAllocatorHooks hooks{&spy_audio_alloc, &spy_audio_realloc, &spy_audio_free, &env};

    // 1. new_size == 0 when size == 0 skips free even if data != nullptr, clears all 3 fields.
    {
        std::uint8_t dummy[4]{};
        AudioStorage st{dummy, 0u, 9u};
        assert(audio_storage_resize(&st, 0u, hooks) == 1);
        assert(env.events.empty());
        assert(st.data == nullptr && st.size == 0u && st.fill == 0u);
    }

    // 2. new_size == 0 when size != 0 and data == nullptr skips free, clears all 3 fields.
    {
        AudioStorage st{nullptr, 12u, 5u};
        assert(audio_storage_resize(&st, 0u, hooks) == 1);
        assert(env.events.empty());
        assert(st.data == nullptr && st.size == 0u && st.fill == 0u);
    }

    // 3. Initial grow via malloc, same-size no-op, realloc grow, failure preservation, zero free.
    {
        AudioStorage st{nullptr, 0u, 7u};
        env.fail_alloc = true;
        assert(audio_storage_resize(&st, 16u, hooks) == 0);
        assert(env.events == (std::vector<std::string>{"malloc"}));
        assert(st.data == nullptr && st.size == 0u && st.fill == 7u);

        env.events.clear();
        env.fail_alloc = false;
        assert(audio_storage_resize(&st, 16u, hooks) == 1);
        assert(env.events == (std::vector<std::string>{"malloc"}));
        assert(st.data != nullptr && st.size == 16u && st.fill == 7u);
        std::uint8_t* const first_ptr = st.data;

        // Same size returns 1 with no allocation.
        env.events.clear();
        assert(audio_storage_resize(&st, 16u, hooks) == 1);
        assert(env.events.empty());
        assert(st.data == first_ptr && st.size == 16u && st.fill == 7u);

        // Failed realloc preserves existing pointer/size/fill.
        env.fail_realloc = true;
        assert(audio_storage_resize(&st, 32u, hooks) == 0);
        assert(env.events == (std::vector<std::string>{"realloc"}));
        assert(st.data == first_ptr && st.size == 16u && st.fill == 7u);

        // Successful realloc updates data/size and preserves fill.
        env.events.clear();
        env.fail_realloc = false;
        assert(audio_storage_resize(&st, 32u, hooks) == 1);
        assert(env.events == (std::vector<std::string>{"realloc"}));
        assert(st.data != nullptr && st.size == 32u && st.fill == 7u);
        void* const second_ptr = st.data;

        // Resize to 0 frees and clears all fields.
        env.events.clear();
        env.freed.clear();
        assert(audio_storage_resize(&st, 0u, hooks) == 1);
        assert(env.events == (std::vector<std::string>{"free"}));
        assert(env.freed.size() == 1u && env.freed[0] == second_ptr);
        assert(st.data == nullptr && st.size == 0u && st.fill == 0u);
    }

    // 4. Default hooks round-trip.
    {
        AudioStorage st{};
        assert(audio_storage_resize(&st, 24u) == 1);
        assert(st.data != nullptr && st.size == 24u);
        st.fill = 10u;
        assert(audio_storage_resize(&st, 48u) == 1);
        assert(st.data != nullptr && st.size == 48u && st.fill == 10u);
        assert(audio_storage_resize(&st, 0u) == 1);
        assert(st.data == nullptr && st.size == 0u && st.fill == 0u);
    }
}

struct RecordDisposeSpy {
    int calls = 0;
    void* last_record = nullptr;
    std::uint32_t* mutate_count_target = nullptr;
    std::uint32_t mutate_count_value = 0u;
};

void spy_dispose_record32(AudioRecord32* record, void* user_data) {
    auto* spy = static_cast<RecordDisposeSpy*>(user_data);
    ++spy->calls;
    spy->last_record = record;
    if (spy->mutate_count_target != nullptr) {
        *spy->mutate_count_target = spy->mutate_count_value;
    }
}

void spy_dispose_record36(AudioRecord36* record, void* user_data) {
    auto* spy = static_cast<RecordDisposeSpy*>(user_data);
    ++spy->calls;
    spy->last_record = record;
    if (spy->mutate_count_target != nullptr) {
        *spy->mutate_count_target = spy->mutate_count_value;
    }
}

void test_audio_record32_lifecycle() {
    // Null guards.
    audio_record32_dispose_buffers(nullptr);
    audio_record32_array_clear(nullptr, nullptr);
    assert(audio_record32_append(nullptr, nullptr) == nullptr);
    audio_record32_remove_last(nullptr, nullptr);

    // 1. dispose_buffers frees second (+0x14) before first (+0x08), preserving +0x00..+0x07.
    {
        std::uint8_t first_buf[4]{};
        std::uint8_t second_buf[4]{};
        AudioRecord32 rec{};
        rec.field_00 = 0x1234u;
        rec.field_02 = 0x56u;
        rec.field_03[0] = 'T';
        rec.field_03[3] = '2';
        rec.preserved_07 = 0x7eu;
        rec.first = {first_buf, 4u, 2u};
        rec.second = {second_buf, 8u, 5u};

        AudioAllocSpy env{};
        AudioAllocatorHooks hooks{nullptr, nullptr, &spy_audio_free_record_only, &env};
        audio_record32_dispose_buffers(&rec, hooks);
        assert(env.freed.size() == 2u);
        assert(env.freed[0] == second_buf);
        assert(env.freed[1] == first_buf);
        assert(rec.first.data == nullptr && rec.first.size == 0u && rec.first.fill == 0u);
        assert(rec.second.data == nullptr && rec.second.size == 0u && rec.second.fill == 0u);
        assert(rec.field_00 == 0x1234u && rec.field_02 == 0x56u);
        assert(rec.field_03[0] == 'T' && rec.field_03[3] == '2' && rec.preserved_07 == 0x7eu);

        // Null pointers are skipped cleanly.
        env.freed.clear();
        audio_record32_dispose_buffers(&rec, hooks);
        assert(env.freed.empty());
    }

    // 2. append, remove_last, failure paths, and array_clear.
    {
        AudioAllocSpy env{};
        env.fill_new_memory = true;
        env.fill_byte = 0x5au;
        AudioAllocatorHooks alloc_hooks{&spy_audio_alloc, &spy_audio_realloc, &spy_audio_free, &env};

        AudioRecord32* arr = nullptr;
        std::uint32_t count = 0u;

        // Failed initial append leaves array/count unchanged.
        env.fail_alloc = true;
        assert(audio_record32_append(&arr, &count, alloc_hooks) == nullptr);
        assert(arr == nullptr && count == 0u);

        // First append uses malloc and preserves byte +7 (0x5a).
        env.events.clear();
        env.fail_alloc = false;
        AudioRecord32* r0 = audio_record32_append(&arr, &count, alloc_hooks);
        assert(r0 == &arr[0] && count == 1u);
        assert(env.events == (std::vector<std::string>{"malloc"}));
        assert(r0->field_00 == 0u && r0->field_02 == 0u);
        assert(r0->field_03[0] == 0u && r0->field_03[3] == 0u);
        assert(r0->preserved_07 == 0x5au);
        assert(r0->first.data == nullptr && r0->second.data == nullptr);

        // Failed second append (realloc failure) leaves existing array and count intact.
        env.events.clear();
        env.fail_realloc = true;
        assert(audio_record32_append(&arr, &count, alloc_hooks) == nullptr);
        assert(env.events == (std::vector<std::string>{"realloc"}));
        assert(count == 1u && arr != nullptr);

        // Successful second append uses realloc.
        env.events.clear();
        env.fail_realloc = false;
        AudioRecord32* r1 = audio_record32_append(&arr, &count, alloc_hooks);
        assert(r1 == &arr[1] && count == 2u);
        assert(env.events == (std::vector<std::string>{"realloc"}));
        assert(audio_storage_resize(&r1->first, 8u, alloc_hooks) == 1);
        assert(audio_storage_resize(&r1->second, 12u, alloc_hooks) == 1);
        void* const r1_first = r1->first.data;
        void* const r1_second = r1->second.data;

        // remove_last when realloc fails: last element's buffers ARE disposed, count stays 2.
        AudioRecord32RemoveHooks rm_hooks{};
        rm_hooks.allocator_hooks = alloc_hooks;
        env.events.clear();
        env.freed.clear();
        env.fail_realloc = true;
        audio_record32_remove_last(&arr, &count, rm_hooks);
        assert(count == 2u);
        assert(env.freed.size() == 2u && env.freed[0] == r1_second && env.freed[1] == r1_first);
        assert(arr[1].first.data == nullptr && arr[1].second.data == nullptr);

        // remove_last succeeds: shrinks from 2 to 1.
        env.events.clear();
        env.freed.clear();
        env.fail_realloc = false;
        audio_record32_remove_last(&arr, &count, rm_hooks);
        assert(count == 1u && arr != nullptr);
        assert(env.events == (std::vector<std::string>{"realloc"}));

        // remove_last on count == 1 frees array and zeroes outputs.
        assert(audio_storage_resize(&arr[0].first, 6u, alloc_hooks) == 1);
        void* const r0_first = arr[0].first.data;
        void* const arr_ptr = arr;
        env.events.clear();
        env.freed.clear();
        audio_record32_remove_last(&arr, &count, rm_hooks);
        assert(arr == nullptr && count == 0u);
        assert(env.freed.size() == 2u && env.freed[0] == r0_first && env.freed[1] == arr_ptr);

        // remove_last on empty array is a no-op.
        env.events.clear();
        audio_record32_remove_last(&arr, &count, rm_hooks);
        assert(env.events.empty());

        // Custom dispose hook lowering count to 1 triggers release_array.
        assert(audio_record32_append(&arr, &count, alloc_hooks) != nullptr);
        assert(audio_record32_append(&arr, &count, alloc_hooks) != nullptr);
        assert(count == 2u);
        RecordDisposeSpy dspy{};
        dspy.mutate_count_target = &count;
        dspy.mutate_count_value = 1u;
        AudioRecord32RemoveHooks custom_rm{};
        custom_rm.dispose_record = &spy_dispose_record32;
        custom_rm.allocator_hooks = alloc_hooks;
        custom_rm.user_data = &dspy;
        AudioRecord32* const expected_last = &arr[1];
        audio_record32_remove_last(&arr, &count, custom_rm);
        assert(dspy.calls == 1 && dspy.last_record == expected_last);
        assert(arr == nullptr && count == 0u);
    }

    // 3. array_clear: per-element order and unconditional free when count == 0.
    {
        AudioAllocSpy env{};
        AudioAllocatorHooks hooks{&spy_audio_alloc, &spy_audio_realloc, &spy_audio_free, &env};
        AudioRecord32* arr = nullptr;
        std::uint32_t count = 0u;

        // count == 0 still passes *records (nullptr) to free.
        audio_record32_array_clear(&arr, &count, hooks);
        assert(env.freed.size() == 1u && env.freed[0] == nullptr);

        // Two populated elements cleared in ascending index order, second before first, then array.
        AudioRecord32* e0 = audio_record32_append(&arr, &count, hooks);
        assert(e0 != nullptr);
        assert(audio_storage_resize(&arr[0].first, 4u, hooks) == 1);
        assert(audio_storage_resize(&arr[0].second, 8u, hooks) == 1);
        AudioRecord32* e1 = audio_record32_append(&arr, &count, hooks);
        assert(e1 != nullptr);
        assert(audio_storage_resize(&arr[1].first, 6u, hooks) == 1);
        assert(audio_storage_resize(&arr[1].second, 10u, hooks) == 1);
        void* const p0_first = arr[0].first.data;
        void* const p0_second = arr[0].second.data;
        void* const p1_first = arr[1].first.data;
        void* const p1_second = arr[1].second.data;
        void* const arr_ptr = arr;

        env.freed.clear();
        audio_record32_array_clear(&arr, &count, hooks);
        assert(arr == nullptr && count == 0u);
        assert(env.freed.size() == 5u);
        assert(env.freed[0] == p0_second);
        assert(env.freed[1] == p0_first);
        assert(env.freed[2] == p1_second);
        assert(env.freed[3] == p1_first);
        assert(env.freed[4] == arr_ptr);
    }
}

void test_audio_record36_lifecycle() {
    // Null guards.
    audio_record36_dispose_buffers(nullptr);
    audio_record36_array_clear(nullptr, nullptr);
    assert(audio_record36_append(nullptr, nullptr) == nullptr);
    audio_record36_remove_last(nullptr, nullptr);

    // 1. dispose_buffers frees second (+0x10), first (+0x04), then data (+0x20),
    //    and preserves data/data_size and +0x00..+0x03.
    {
        std::uint8_t first_buf[4]{};
        std::uint8_t second_buf[4]{};
        std::uint8_t pic_buf[8]{};
        AudioRecord36 rec{};
        rec.field_00 = 3u;
        rec.preserved_01[0] = 0x11u;
        rec.preserved_01[1] = 0x22u;
        rec.preserved_01[2] = 0x33u;
        rec.first = {first_buf, 4u, 2u};
        rec.second = {second_buf, 8u, 5u};
        rec.data_size = 8u;
        rec.data = pic_buf;

        AudioAllocSpy env{};
        AudioAllocatorHooks hooks{nullptr, nullptr, &spy_audio_free_record_only, &env};
        audio_record36_dispose_buffers(&rec, hooks);
        assert(env.freed.size() == 3u);
        assert(env.freed[0] == second_buf);
        assert(env.freed[1] == first_buf);
        assert(env.freed[2] == pic_buf);
        assert(rec.first.data == nullptr && rec.first.size == 0u && rec.first.fill == 0u);
        assert(rec.second.data == nullptr && rec.second.size == 0u && rec.second.fill == 0u);
        // Exact original behavior: data and data_size are NOT cleared by dispose_buffers.
        assert(rec.data == pic_buf && rec.data_size == 8u);
        assert(rec.field_00 == 3u);
        assert(rec.preserved_01[0] == 0x11u && rec.preserved_01[1] == 0x22u &&
               rec.preserved_01[2] == 0x33u);
    }

    // 2. append, remove_last, failure paths, and array_clear.
    {
        AudioAllocSpy env{};
        env.fill_new_memory = true;
        env.fill_byte = 0xa5u;
        AudioAllocatorHooks alloc_hooks{&spy_audio_alloc, &spy_audio_realloc, &spy_audio_free, &env};

        AudioRecord36* arr = nullptr;
        std::uint32_t count = 0u;

        env.fail_alloc = true;
        assert(audio_record36_append(&arr, &count, alloc_hooks) == nullptr);
        assert(arr == nullptr && count == 0u);

        env.events.clear();
        env.fail_alloc = false;
        AudioRecord36* r0 = audio_record36_append(&arr, &count, alloc_hooks);
        assert(r0 == &arr[0] && count == 1u);
        assert(env.events == (std::vector<std::string>{"malloc"}));
        assert(r0->field_00 == 0u && r0->data_size == 0u && r0->data == nullptr);
        assert(r0->preserved_01[0] == 0xa5u && r0->preserved_01[1] == 0xa5u &&
               r0->preserved_01[2] == 0xa5u);

        AudioRecord36* r1 = audio_record36_append(&arr, &count, alloc_hooks);
        assert(r1 == &arr[1] && count == 2u);
        assert(audio_storage_resize(&r1->first, 4u, alloc_hooks) == 1);
        assert(audio_storage_resize(&r1->second, 6u, alloc_hooks) == 1);
        r1->data = static_cast<std::uint8_t*>(std::malloc(16u));
        r1->data_size = 16u;
        void* const r1_first = r1->first.data;
        void* const r1_second = r1->second.data;
        void* const r1_data = r1->data;

        AudioRecord36RemoveHooks rm_hooks{};
        rm_hooks.allocator_hooks = alloc_hooks;
        env.freed.clear();
        env.fail_realloc = true;
        audio_record36_remove_last(&arr, &count, rm_hooks);
        assert(count == 2u);
        assert(env.freed.size() == 3u && env.freed[0] == r1_second && env.freed[1] == r1_first &&
               env.freed[2] == r1_data);
        // Clear dangling data pointer before retry so it is not double-freed.
        arr[1].data = nullptr;

        env.fail_realloc = false;
        audio_record36_remove_last(&arr, &count, rm_hooks);
        assert(count == 1u && arr != nullptr);

        // Custom dispose hook check.
        assert(audio_record36_append(&arr, &count, alloc_hooks) != nullptr);
        RecordDisposeSpy dspy{};
        dspy.mutate_count_target = &count;
        dspy.mutate_count_value = 1u;
        AudioRecord36RemoveHooks custom_rm{};
        custom_rm.dispose_record = &spy_dispose_record36;
        custom_rm.allocator_hooks = alloc_hooks;
        custom_rm.user_data = &dspy;
        AudioRecord36* const expected_last = &arr[1];
        audio_record36_remove_last(&arr, &count, custom_rm);
        assert(dspy.calls == 1 && dspy.last_record == expected_last);
        assert(arr == nullptr && count == 0u);

        // array_clear on empty and populated arrays.
        env.freed.clear();
        audio_record36_array_clear(&arr, &count, alloc_hooks);
        assert(env.freed.size() == 1u && env.freed[0] == nullptr);

        AudioRecord36* p0 = audio_record36_append(&arr, &count, alloc_hooks);
        assert(p0 != nullptr);
        assert(audio_storage_resize(&p0->first, 5u, alloc_hooks) == 1);
        assert(audio_storage_resize(&p0->second, 7u, alloc_hooks) == 1);
        p0->data = static_cast<std::uint8_t*>(std::malloc(9u));
        p0->data_size = 9u;
        void* const f0 = p0->first.data;
        void* const s0 = p0->second.data;
        void* const d0 = p0->data;
        void* const arr_ptr = arr;
        env.freed.clear();
        audio_record36_array_clear(&arr, &count, alloc_hooks);
        assert(arr == nullptr && count == 0u);
        assert(env.freed.size() == 4u);
        assert(env.freed[0] == s0 && env.freed[1] == f0 && env.freed[2] == d0 &&
               env.freed[3] == arr_ptr);
    }
}

struct ResetStreamSpy {
    std::vector<std::string> events;
    AudioDecoderMetadataArrays* arrays = nullptr;
};

void spy_stream_backend_reset(AudioDecoder* decoder, void* user_data) {
    auto* spy = static_cast<ResetStreamSpy*>(user_data);
    spy->events.push_back("backend_reset");
    audio_backend_reset(decoder);
}

void spy_stream_clear36(AudioRecord36** records, std::uint32_t* count, void* user_data) {
    auto* spy = static_cast<ResetStreamSpy*>(user_data);
    assert(spy->arrays != nullptr && records == &spy->arrays->pictures &&
           count == &spy->arrays->picture_count);
    spy->events.push_back("clear_pictures");
}

void spy_stream_clear32(AudioRecord32** records, std::uint32_t* count, void* user_data) {
    auto* spy = static_cast<ResetStreamSpy*>(user_data);
    assert(spy->arrays != nullptr);
    if (records == &spy->arrays->comments && count == &spy->arrays->comment_count) {
        spy->events.push_back("clear_comments");
    } else if (records == &spy->arrays->extras && count == &spy->arrays->extra_count) {
        spy->events.push_back("clear_extras");
    } else if (records == &spy->arrays->texts && count == &spy->arrays->text_count) {
        spy->events.push_back("clear_texts");
    } else {
        assert(false && "unexpected record32 array pointer");
    }
}

void spy_stream_clear_meta(AudioDecoder* decoder, void* user_data) {
    auto* spy = static_cast<ResetStreamSpy*>(user_data);
    spy->events.push_back("clear_metadata");
    // Trailing stores (+0x2570, +0x4cf4, +0x4d48) must happen AFTER clear_metadata.
    assert(decoder->frame_repeats == 0xCCCCCCCCu);
    assert(decoder->frame_read_prefix == 0xCCCCCCCCu);
    assert(read_u32_le_test(&decoder->unknown_4D44[0x4d48u - 0x4d44u]) == 0xCCCCCCCCu);
    clear_decoder_metadata(decoder);
}

double read_f64_test(const std::uint8_t* src) {
    double v = 0.0;
    std::memcpy(&v, src, sizeof(v));
    return v;
}

void test_audio_decoder_reset_stream() {
    audio_decoder_reset_stream(nullptr);

    // 1. Full field and call-order verification against 0xCC sentinel memory.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        std::memset(static_cast<void*>(decoder.get()), 0xCC, sizeof(AudioDecoder));
        const std::uint32_t seed_6ec8 = 0x12345678u;
        decoder->unknown_6EB8[0x10u] = static_cast<std::uint8_t>(seed_6ec8 & 0xffu);
        decoder->unknown_6EB8[0x11u] = static_cast<std::uint8_t>((seed_6ec8 >> 8u) & 0xffu);
        decoder->unknown_6EB8[0x12u] = static_cast<std::uint8_t>((seed_6ec8 >> 16u) & 0xffu);
        decoder->unknown_6EB8[0x13u] = static_cast<std::uint8_t>((seed_6ec8 >> 24u) & 0xffu);

        AudioDecoderMetadataArrays arrays{};
        ResetStreamSpy spy{};
        spy.arrays = &arrays;
        AudioDecoderResetStreamHooks hooks{};
        hooks.backend_reset = &spy_stream_backend_reset;
        hooks.clear_record36_array = &spy_stream_clear36;
        hooks.clear_record32_array = &spy_stream_clear32;
        hooks.clear_metadata = &spy_stream_clear_meta;
        hooks.metadata_arrays = &arrays;
        hooks.user_data = &spy;

        audio_decoder_reset_stream(decoder.get(), hooks);

        assert(spy.events == (std::vector<std::string>{
                                 "backend_reset",
                                 "clear_pictures",
                                 "clear_comments",
                                 "clear_extras",
                                 "clear_texts",
                                 "clear_metadata"}));

        assert(decoder->backend_table_address == kAudioBackendResetTableAddress);
        assert(read_u32_le_test(&decoder->unknown_0000[0]) == 1u);
        assert(decoder->state_0004 == 0u);
        assert(read_u32_le_test(&decoder->unknown_2438[0]) == 1u);
        assert(decoder->frame_repeats == 0u);
        assert(read_u32_le_test(&decoder->unknown_4CB8[0x4ce4u - 0x4cb8u]) == 0u);
        assert(decoder->frame_read_prefix == 0u);

        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d1cu - 0x4cf8u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d20u - 0x4cf8u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d24u - 0x4cf8u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d28u - 0x4cf8u]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d2cu - 0x4cf8u]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d30u - 0x4cf8u]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d34u - 0x4cf8u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d38u - 0x4cf8u]) == 1u);
        assert(decoder->unknown_4CF8[0x4d3cu - 0x4cf8u] == 0u);
        // Bytes +0x4d3d..+0x4d3f remain untouched.
        assert(decoder->unknown_4CF8[0x4d3du - 0x4cf8u] == 0xCCu);
        assert(decoder->unknown_4CF8[0x4d3eu - 0x4cf8u] == 0xCCu);
        assert(decoder->unknown_4CF8[0x4d3fu - 0x4cf8u] == 0xCCu);

        assert(read_u32_le_test(&decoder->unknown_4D44[0x4d48u - 0x4d44u]) == 0xffffffffu);
        assert(read_f64_test(&decoder->unknown_4D50[0x4d68u - 0x4d50u]) == -1.0);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d70u - 0x4d50u]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d74u - 0x4d50u]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d78u - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d7cu - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d80u - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d84u - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d88u - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d8cu - 0x4d50u]) == 0xffffffffu);
        assert(read_f64_test(&decoder->unknown_4D50[0x4d90u - 0x4d50u]) == 0.0);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d98u - 0x4d50u]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_4D50[0x4d9cu - 0x4d50u]) == 0u);

        assert(read_u32_le_test(&decoder->unknown_6CB4[0]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6CB4[4]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6CB4[8]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6CB4[12]) == 0xCCCCCCCCu);

        assert(decoder->state_6d00 == 0u);
        assert(decoder->state_6d04 == 0u);
        assert(decoder->state_6d08 == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d0cu - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d10u - 0x6d0cu]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d14u - 0x6d0cu]) == (0u - seed_6ec8));
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d18u - 0x6d0cu]) == 0xffffffffu);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d1cu - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d20u - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d24u - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d28u - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d2cu - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d30u - 0x6d0cu]) == 0u);
        assert(read_u32_le_test(&decoder->unknown_6D0C[0x6d34u - 0x6d0cu]) == 0u);

        assert(read_u32_le_test(&decoder->unknown_6EE0[0x6ee4u - 0x6ee0u]) == 0u);
        assert(decoder->metadata_state == 0u);
        assert(decoder->metadata_structure[0] == 0u);
        assert(decoder->metadata_structure[1] == 0xCCu);
        assert(read_u32_le_test(&decoder->metadata_structure[4]) == 0u);
        assert(read_u32_le_test(&decoder->metadata_structure[0x38u]) == 0u);

        // Untouched sentinels.
        assert(read_u32_le_test(&decoder->unknown_4CF8[0x4d18u - 0x4cf8u]) == 0xCCCCCCCCu);
        assert(decoder->heap_buffer_addr_4d40 == 0xCCCCCCCCu);
        assert(read_u32_le_test(&decoder->unknown_6EB8[0x10u]) == seed_6ec8);
        assert(decoder->created == 0xCCCCCCCCu);
    }

    // 2. Default-hook chain through audio_decoder_reset_state with live metadata arrays.
    {
        auto decoder = std::make_unique<AudioDecoder>();
        AudioDecoderMetadataArrays arrays{};
        AudioRecord36* pic = audio_record36_append(&arrays.pictures, &arrays.picture_count);
        assert(pic != nullptr && audio_storage_resize(&pic->first, 8u) == 1);
        pic->data = static_cast<std::uint8_t*>(std::malloc(12u));
        AudioRecord32* com = audio_record32_append(&arrays.comments, &arrays.comment_count);
        assert(com != nullptr && audio_storage_resize(&com->second, 10u) == 1);
        AudioRecord32* ext = audio_record32_append(&arrays.extras, &arrays.extra_count);
        assert(ext != nullptr && audio_storage_resize(&ext->first, 6u) == 1);
        AudioRecord32* txt = audio_record32_append(&arrays.texts, &arrays.text_count);
        assert(txt != nullptr && audio_storage_resize(&txt->second, 14u) == 1);

        AudioDecoderResetStateHooks state_hooks{};
        state_hooks.reset_stream_hooks.metadata_arrays = &arrays;
        assert(audio_decoder_reset_state(decoder.get(), state_hooks) == 0);

        assert(arrays.pictures == nullptr && arrays.picture_count == 0u);
        assert(arrays.comments == nullptr && arrays.comment_count == 0u);
        assert(arrays.extras == nullptr && arrays.extra_count == 0u);
        assert(arrays.texts == nullptr && arrays.text_count == 0u);
        assert(decoder->backend_table_address == kAudioBackendResetTableAddress);
        assert(read_f64_test(&decoder->unknown_4D50[0x4d68u - 0x4d50u]) == -1.0);
        assert(decoder->state_6cc4 == 1u);
    }
}

void test_audio_buffer_append_and_commit_consumed() {
    // Null and non-positive guards.
    assert(audio_buffer_append(nullptr, "abc", 3) == kAudioBufferAppendAllocFailureStatus);
    audio_buffer_commit_consumed(nullptr);

    {
        AudioChunkBuffer buf{};
        CacheAllocEnv env{};
        AudioBufferAppendHooks hooks{};
        hooks.cache_hooks = {&spy_cache_alloc, &spy_cache_free, &env};
        assert(audio_buffer_append(&buf, nullptr, 0, hooks) == 0);
        assert(audio_buffer_append(&buf, nullptr, -1, hooks) == 0);
        assert(audio_buffer_append(&buf, nullptr, std::numeric_limits<std::int32_t>::min(), hooks) == 0);
        assert(env.alloc_sizes.empty());
        assert(buf.first == nullptr && buf.last == nullptr && buf.length == 0);
    }

    // 1. Append uses tail space, recycled cache (preserving capacity), and fresh allocations
    //    sized max(remaining, chunk_size); handles node & payload allocation failures cleanly.
    {
        AudioChunkBuffer buf{};
        buf.other[kAudioChunkBufferChunkSizeIndex] = 8u;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 2u;

        // Pre-populate cache with 1 chunk of capacity 4.
        std::uint8_t cached_payload[4]{};
        AudioChunk cached_node{cached_payload, 3, 4, nullptr};
        buf.cached_head = &cached_node;
        buf.other[kAudioChunkBufferCachedCountIndex] = 1u;

        CacheAllocEnv env{};
        AudioBufferAppendHooks hooks{};
        hooks.cache_hooks = {&spy_cache_alloc, &spy_cache_free, &env};

        // Append 10 bytes: takes 4 into recycled cached_node, then allocates fresh chunk of size
        // max(6, 8) = 8 and writes remaining 6 bytes.
        const std::uint8_t src1[10]{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        assert(audio_buffer_append(&buf, src1, 10, hooks) == 0);
        assert(buf.length == 10);
        assert(buf.first == &cached_node);
        assert(buf.first->length == 4 && buf.first->capacity == 4);
        assert(buf.last != &cached_node && buf.last == buf.first->next);
        assert(buf.last->length == 6 && buf.last->capacity == 8);
        assert(buf.cached_head == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 0u);
        assert(env.alloc_sizes.size() == 2u);
        assert(env.alloc_sizes[0] == sizeof(AudioChunk) && env.alloc_sizes[1] == 8u);

        // Append 14 more bytes: fills 2 bytes left in tail, then allocates max(12, 8) = 12.
        env.alloc_sizes.clear();
        const std::uint8_t src2[14]{10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
        assert(audio_buffer_append(&buf, src2, 14, hooks) == 0);
        assert(buf.length == 24);
        assert(buf.first->next->length == 8);
        assert(buf.last->length == 12 && buf.last->capacity == 12);
        assert(env.alloc_sizes.size() == 2u && env.alloc_sizes[1] == 12u);

        // Payload allocation failure frees freshly allocated node and returns -2.
        env.freed.clear();
        env.alloc_calls = 0u;
        env.fail_after = 1u; // node succeeds, payload fails
        const std::uint8_t src3[3]{24, 25, 26};
        assert(audio_buffer_append(&buf, src3, 3, hooks) == kAudioBufferAppendAllocFailureStatus);
        assert(buf.length == 24);
        assert(env.freed.size() == 1u && env.freed[0] != nullptr);

        // Node allocation failure returns -2 without freeing anything.
        env.freed.clear();
        env.alloc_calls = 0u;
        env.fail_after = 0u;
        assert(audio_buffer_append(&buf, src3, 3, hooks) == kAudioBufferAppendAllocFailureStatus);
        assert(env.freed.empty());

        // Read all 24 bytes back with audio_buffer_read_range to confirm byte integrity.
        std::uint8_t out[24]{};
        assert(audio_buffer_read_range(&buf, out, 24) == 24);
        for (std::size_t i = 0u; i < 24u; ++i) {
            assert(out[i] == static_cast<std::uint8_t>(i));
        }

        // Cleanup heap-allocated chunks (leave stack cached_node out of std::free).
        AudioChunk* n1 = buf.first->next;
        AudioChunk* n2 = n1->next;
        std::free(const_cast<std::uint8_t*>(n1->data));
        std::free(n1);
        std::free(const_cast<std::uint8_t*>(n2->data));
        std::free(n2);
    }

    // 2. audio_buffer_commit_consumed: partial, multi-chunk recycle/free, wraparound, empty drain.
    {
        std::uint8_t d0[4]{}, d1[6]{}, d2[8]{};
        AudioChunk c2{d2, 8, 8, nullptr};
        AudioChunk c1{d1, 6, 6, &c2};
        AudioChunk c0{d0, 4, 4, &c1};

        AudioChunkBuffer buf{};
        buf.first = &c0;
        buf.last = &c2;
        buf.length = 18;
        buf.cursor = 3; // less than c0.length (4)
        buf.saved_cursor = 0;
        buf.other[kAudioChunkBufferCommittedBaseIndex] = 0xfffffffcu;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 1u;
        buf.other[kAudioChunkBufferCachedCountIndex] = 0u;

        CacheAllocEnv env{};
        AudioBufferCacheHooks hooks{nullptr, &spy_cache_record_only_free, &env};

        // Partial first chunk: nothing committed, saved_cursor latched to 3.
        audio_buffer_commit_consumed(&buf, hooks);
        assert(buf.first == &c0 && buf.last == &c2);
        assert(buf.length == 18 && buf.cursor == 3 && buf.saved_cursor == 3);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 0xfffffffcu);
        assert(env.freed.empty());

        // Advance cursor to 12 (consumes c0 (4) + c1 (6) = 10; leaves cursor = 2 inside c2).
        // c0 is recycled (cached_count 0 -> 1), c1 exceeds cache_limit=1 so it is freed.
        buf.cursor = 12;
        audio_buffer_commit_consumed(&buf, hooks);
        assert(buf.first == &c2 && buf.last == &c2);
        assert(buf.cursor == 2 && buf.saved_cursor == 2);
        assert(buf.length == 8);
        // 0xfffffffc + 4 + 6 wraps modulo 2^32 to 6.
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 6u);
        assert(buf.cached_head == &c0 && c0.next == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 1u);
        assert(env.freed.size() == 2u && env.freed[0] == d1 && env.freed[1] == &c1);

        // Drain final chunk c2 (cursor == 8 == c2.length): last cleared to nullptr, c2 freed.
        env.freed.clear();
        buf.cursor = 8;
        audio_buffer_commit_consumed(&buf, hooks);
        assert(buf.first == nullptr && buf.last == nullptr);
        assert(buf.cursor == 0 && buf.saved_cursor == 0 && buf.length == 0);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 14u);
        assert(env.freed.size() == 2u && env.freed[0] == d2 && env.freed[1] == &c2);
    }

    // 3. End-to-end default-hook append -> read_range -> commit_consumed -> reset -> dispose.
    {
        AudioChunkBuffer buf{};
        buf.other[kAudioChunkBufferChunkSizeIndex] = 8u;
        buf.other[kAudioChunkBufferCacheLimitIndex] = 2u;

        const std::uint8_t stream_bytes[20]{
            1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
        // First append creates an 8-byte chunk; second append creates a 12-byte chunk (max(12, 8)).
        assert(audio_buffer_append(&buf, stream_bytes, 8) == 0);
        assert(audio_buffer_append(&buf, stream_bytes + 8, 12) == 0);
        assert(buf.length == 20);

        std::uint8_t first_half[10]{};
        assert(audio_buffer_read_range(&buf, first_half, 10) == 10);
        assert(std::memcmp(first_half, stream_bytes, 10) == 0);
        audio_buffer_commit_consumed(&buf);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 8u);
        assert(buf.cursor == 2 && buf.saved_cursor == 2 && buf.length == 12);

        std::uint8_t second_half[10]{};
        assert(audio_buffer_read_range(&buf, second_half, 10) == 10);
        assert(std::memcmp(second_half, stream_bytes + 10, 10) == 0);
        audio_buffer_commit_consumed(&buf);
        assert(buf.first == nullptr && buf.last == nullptr && buf.length == 0);
        assert(buf.other[kAudioChunkBufferCommittedBaseIndex] == 20u);

        assert(audio_buffer_reset(&buf) == 0);
        audio_buffer_dispose_cached(&buf);
        assert(buf.cached_head == nullptr);
        assert(buf.other[kAudioChunkBufferCachedCountIndex] == 0u);
    }
}

void write_u32_le_test(std::uint8_t* dst, std::uint32_t value) {
    dst[0] = static_cast<std::uint8_t>(value & 0xffu);
    dst[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    dst[2] = static_cast<std::uint8_t>((value >> 16u) & 0xffu);
    dst[3] = static_cast<std::uint8_t>((value >> 24u) & 0xffu);
}

void write_f64_test(std::uint8_t* dst, double value) {
    std::memcpy(dst, &value, sizeof(value));
}

void test_audio_sample_rate_index_and_configuration_select() {
    DecodeFormatState fmt{};
    assert(audio_sample_rate_index(&fmt, 8000) == 0);
    assert(audio_sample_rate_index(&fmt, 44100) == 7);
    assert(audio_sample_rate_index(&fmt, 48000) == 8);
    assert(audio_sample_rate_index(&fmt, 96000) == -1);
    assert(audio_sample_rate_index(nullptr, 96000) == -1);
    assert(audio_sample_rate_index(&fmt, 0) == -1);

    // Custom rate at format_state +0x08 returns index 9.
    write_u32_le_test(&fmt.unknown_08[0], 96000u);
    assert(audio_sample_rate_index(&fmt, 96000) == 9);
    assert(audio_sample_rate_index(&fmt, 32000) == 6);
    assert(audio_sample_rate_index(&fmt, 88200) == -1);

    // Custom sample-rate and encoding tables.
    const std::int32_t custom_rates[kAudioSampleRateCount] = {
        1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000};
    const std::uint32_t custom_encs[kAudioEncodingCount] = {
        0x101u, 0x102u, 0x103u, 0x104u, 0x105u, 0x106u,
        0x107u, 0x108u, 0x109u, 0x10au, 0x10bu, 0x10cu};
    AudioFormatTables tables{custom_rates, custom_encs};
    assert(audio_sample_rate_index(&fmt, 5000, tables) == 4);

    auto decoder = std::make_unique<AudioDecoder>();
    write_u32_le_test(&decoder->format_state.unknown_08[0], 96000u);

    // Enable stereo (channels=2 -> channel_index=1), custom rate (rate_index=9), encoding slot 5.
    // Offset = (1 * 10 + 9) * 12 + 5 = 233.
    decoder->format_state.format_table[233] = 1u;
    // Also enable mono (channels=1 -> channel_index=0), rate 44100 (index 7), encoding slots 3 and 7.
    decoder->format_state.format_table[(0 * 10 + 7) * 12 + 3] = 1u;
    decoder->format_state.format_table[(0 * 10 + 7) * 12 + 7] = 1u;

    AudioConfigurationRequest req{};
    req.encoding = 0xdeadbeefu;
    req.channels = 2;
    req.sample_rate = 96000;
    assert(audio_configuration_select(decoder.get(), &req, 0, 12, tables) == 1);
    assert(req.encoding == 0x106u);

    // Range excluding slot 5 fails and preserves req.encoding.
    req.encoding = 0x12345678u;
    assert(audio_configuration_select(decoder.get(), &req, 0, 5, tables) == 0);
    assert(req.encoding == 0x12345678u);
    assert(audio_configuration_select(decoder.get(), &req, 6, 6, tables) == 0);

    // Default tables: mono 44100 picks first enabled slot in [4, 10) -> slot 7 (0x0004u).
    req.channels = 1;
    req.sample_rate = 44100;
    assert(audio_configuration_select(decoder.get(), &req, 4, 10) == 1);
    assert(req.encoding == 0x0004u);

    // Unknown rate returns 0 and leaves req.encoding untouched.
    req.sample_rate = 12345;
    req.encoding = 0xfeedfaceu;
    assert(audio_configuration_select(decoder.get(), &req, 0, 12) == 0);
    assert(req.encoding == 0xfeedfaceu);
}

struct CallbackDiagEnv {
    std::vector<std::int32_t> lines;
    int init_diag_calls = 0;
};

void spy_callback_diag(std::int32_t line, void* user_data) {
    auto* env = static_cast<CallbackDiagEnv*>(user_data);
    env->lines.push_back(line);
}

void spy_init_diag(void* user_data) {
    auto* env = static_cast<CallbackDiagEnv*>(user_data);
    env->init_diag_calls += 1;
}

void test_audio_callback_table_validate_and_init() {
    const std::uint32_t table16[kAudioCallbackTableEntries] = {
        0x1000u, 0x1004u, 0x1008u, 0x100cu,
        0x2000u, 0x2004u, 0x2008u, 0x200cu,
        0x3000u, 0x3004u, 0x3008u, 0x300cu,
        0x4000u, 0x4004u, 0x4008u, 0x400cu,
    };
    assert(audio_callback_table_contains(0x1000u, nullptr) == 0);
    assert(audio_callback_table_contains(0x1000u, table16) == 1);
    assert(audio_callback_table_contains(0x3008u, table16) == 1);
    assert(audio_callback_table_contains(0x400cu, table16) == 1);
    assert(audio_callback_table_contains(0x5000u, table16) == 0);

    auto decoder = std::make_unique<AudioDecoder>();
    CallbackDiagEnv env{};
    AudioCallbackValidateHooks vhooks{table16, nullptr, &spy_callback_diag, &env};

    // Direct stereo_callback_address match.
    decoder->stereo_callback_address = 0x2008u;
    assert(audio_selected_callback_validate(decoder.get(), vhooks) == 0);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u]) == 1u);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u]) == 1u);
    assert(env.lines.empty());

    // Special address 0x5ae540 falls back to dword at +0x4ba4.
    write_u32_le_test(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u], 0u);
    write_u32_le_test(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u], 0u);
    write_u32_le_test(&decoder->unknown_4BA4[0], 0x400cu);
    decoder->stereo_callback_address = kAudioSpecialCallbackAddress;
    assert(audio_selected_callback_validate(decoder.get(), vhooks) == 0);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u]) == 1u);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u]) == 1u);

    // Invalid callback with unmuted flags logs line 0x149 and sets last_error = 0x25.
    decoder->stereo_callback_address = 0x9999u;
    decoder->format_state.flags = 0u;
    decoder->last_error = 0;
    assert(audio_selected_callback_validate(decoder.get(), vhooks) == -1);
    assert(decoder->last_error == kAudioInvalidCallbackStatus);
    assert(env.lines.size() == 1u && env.lines[0] == kAudioCallbackValidateDiagnosticLine);

    // Invalid callback with quiet flag (0x20) suppresses diagnostic.
    decoder->format_state.flags = 0x20u;
    decoder->last_error = 0;
    assert(audio_selected_callback_validate(decoder.get(), vhooks) == -1);
    assert(decoder->last_error == kAudioInvalidCallbackStatus);
    assert(env.lines.size() == 1u);

    // audio_decoder_init_callback_table (VA 0x58ea20): matching first entry.
    std::uint32_t table64[kAudioCallbackInitDwordCount]{};
    for (std::size_t i = 0u; i < kAudioCallbackInitDwordCount; ++i) {
        table64[i] = 0x700000u + static_cast<std::uint32_t>(i * 4u);
    }
    decoder->format_state.flags = 0u;
    decoder->format_state.format_id = 2;
    AudioDecoderCallbackInitHooks ihooks{};
    ihooks.source_table = table64;
    ihooks.report_diagnostic = &spy_init_diag;
    ihooks.user_data = &env;
    assert(audio_decoder_init_callback_table(decoder.get(), ihooks) == 1);
    for (std::size_t i = 0u; i < kAudioCallbackInitDwordCount; ++i) {
        assert(read_u32_le_test(&decoder->unknown_4BA4[i * 4u]) == table64[i]);
    }
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u]) == 1u);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u]) == 1u);
    assert(env.init_diag_calls == 1);

    // Differing reference_first triggers fallback overrides at +0x4ba8/+0x4c68/+0x4c28;
    // quiet flag suppresses diagnostic.
    ihooks.has_reference_first = true;
    ihooks.reference_first = 0xdead0000u;
    decoder->format_state.flags = 0x20u;
    assert(audio_decoder_init_callback_table(decoder.get(), ihooks) == 1);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4ba8u - 0x4ba4u]) ==
           kAudioSpecialCallbackAddress);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4c68u - 0x4ba4u]) ==
           kAudioFallbackCallback4c68);
    assert(read_u32_le_test(&decoder->unknown_4BA4[0x4c28u - 0x4ba4u]) ==
           kAudioFallbackCallback4c28);
    assert(env.init_diag_calls == 1);

    // format_id == 0 also suppresses diagnostic even when unmuted.
    decoder->format_state.flags = 0u;
    decoder->format_state.format_id = 0;
    assert(audio_decoder_init_callback_table(decoder.get(), ihooks) == 1);
    assert(env.init_diag_calls == 1);
}

void test_audio_synthesis_window_and_coefficient_rows() {
    auto decoder = std::make_unique<AudioDecoder>();

    // 1. audio_synthesis_window_initialize (VA 0x590c40).
    std::int32_t intwinbase[kAudioSynthesisWindowBaseCount]{};
    for (std::size_t i = 0u; i < kAudioSynthesisWindowBaseCount; ++i) {
        intwinbase[i] = static_cast<std::int32_t>(i + 1u);
    }

    float decwin[kAudioSynthesisWindowFloatCount]{};
    // Case A: +0x4d68 >= 0.0 -> uses +0x4d68 directly.
    write_f64_test(&decoder->unknown_4D50[0x4d68u - 0x4d50u], 2.0);
    write_f64_test(&decoder->unknown_6EB8[0], 100.0);
    AudioSynthesisWindowHooks swhooks{decwin, intwinbase, 0.5};
    audio_synthesis_window_initialize(decoder.get(), swhooks);
    // gain = 2.0 * 0.5 = 1.0.
    // step 0: dst_index=0, src=0 -> intwinbase[0]=1 -> decwin[0] = decwin[16] = 1.0f.
    assert(decwin[0] == 1.0f);
    // step 1: dst_index=32, src=1 -> intwinbase[1]=2 -> decwin[32] = decwin[48] = 2.0f.
    assert(decwin[32] == 2.0f);
    // step 64 (after sign flip at step 63): dst_index=2, src=64 -> intwinbase[64]=65 -> -65.0f.
    assert(decwin[2] == -65.0f);
    // step 256 (reverse start, 4 sign flips -> +1.0): dst_index=8, src=256 -> intwinbase[256]=257 -> +257.0f.
    assert(decwin[8] == 257.0f);
    // step 496 (k=15, j=16): dst_index = 15 + 16*32 = 527 < 528; src = 256 - (496 - 256) = 16 -> intwinbase[16]=17;
    // sign flips at 63,127,191,255,319,383,447 (7 flips -> negative) -> decwin[527] = decwin[543] = -17.0f.
    assert(decwin[527] == -17.0f);
    assert(decwin[543] == -17.0f);

    // Case B: +0x4d68 < 0.0 -> falls back to +0x6eb8 (4.0 * 0.5 = 2.0).
    write_f64_test(&decoder->unknown_4D50[0x4d68u - 0x4d50u], -1.0);
    write_f64_test(&decoder->unknown_6EB8[0], 4.0);
    audio_synthesis_window_initialize(decoder.get(), swhooks);
    assert(decwin[0] == 2.0f);
    assert(decwin[2] == -130.0f);

    // 2. audio_coefficient_row_generate (VA 0x5963d0) and audio_coefficient_rows_initialize (VA 0x596390).
    double row_scales[kAudioCoefficientRowCount]{};
    for (std::size_t r = 0u; r < kAudioCoefficientRowCount; ++r) {
        row_scales[r] = static_cast<double>(r + 1u);
    }

    float single_row[kAudioCoefficientRowStrideFloats]{};
    single_row[63] = 777.0f;
    AudioCoefficientRowHooks rhooks{2.0, 4.0, row_scales, nullptr, nullptr};
    float* end_ptr = audio_coefficient_row_generate(decoder.get(), single_row, 2, rhooks);
    assert(end_ptr == &single_row[63]);
    assert(single_row[63] == 777.0f); // generate itself does not touch slot 63
    // i=0: exp=3/4, scale=3.0 -> float(pow(2.0, 0.75) * 3.0)
    assert(single_row[0] == static_cast<float>(std::pow(2.0, 3.0 / 4.0) * 3.0));
    // i=3: exp=0/4, scale=3.0 -> 3.0f
    assert(single_row[3] == 3.0f);
    // i=62: exp=-59/4, scale=3.0
    assert(single_row[62] == static_cast<float>(std::pow(2.0, -59.0 / 4.0) * 3.0));

    // Sentinel bytes immediately before +0x3098 and after +0x4b97 must remain untouched.
    constexpr std::size_t kTableOff = 0x3098u - 0x2574u;
    std::memset(decoder->unknown_2574, 0xA5, sizeof(decoder->unknown_2574));
    AudioCoefficientRowsHooks rshooks{};
    rshooks.row_hooks = rhooks;
    audio_coefficient_rows_initialize(decoder.get(), rshooks);

    assert(decoder->unknown_2574[kTableOff - 1u] == 0xA5u);
    assert(decoder->unknown_2574[kTableOff + kAudioCoefficientRowCount * 0x100u] == 0xA5u);
    for (std::size_t r = 0u; r < kAudioCoefficientRowCount; ++r) {
        float row_vals[kAudioCoefficientRowStrideFloats]{};
        std::memcpy(row_vals, &decoder->unknown_2574[kTableOff + r * 0x100u], sizeof(row_vals));
        const double expected_scale = static_cast<double>(r + 1u);
        assert(row_vals[3] == static_cast<float>(expected_scale));
        assert(read_u32_le_test(&decoder->unknown_2574[kTableOff + r * 0x100u + 63u * 4u]) == 0u);
    }
}

struct RequestPrepareTestEnv {
    std::vector<std::string> events;
    std::vector<void*> deleted_arrays;
    std::string opened_path;
    std::uint32_t opened_mode = 0;
    DecodeRequestResource* resource_to_return = nullptr;
    bool resource_valid = true;
    std::uint32_t resource_bytes = 0;
    std::vector<std::uint8_t> payload;
    std::string heap_text;
    std::uint32_t reset_event_handle = 0;
    std::uint32_t set_event_handle = 0;
    std::uint32_t destroyed_flag = 0;
    std::vector<std::uint8_t> allocated;
};

void spy_req_reset_text(rr::recovered::InlineNarrowText* text, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("reset_text");
    text->buffer[0] = 0u;
    text->length = 0u;
}

void spy_req_delete_array(void* block, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("delete_array");
    env->deleted_arrays.push_back(block);
}

void spy_req_assign_text(rr::recovered::InlineNarrowText* dst,
                         const rr::recovered::InlineNarrowText* src,
                         std::uint32_t offset,
                         std::uint32_t count,
                         void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    assert(offset == 0u && count == 0xffffffffu);
    env->events.push_back("assign_text");
    *dst = *src;
}

const char* spy_req_resolve_cstr(const rr::recovered::InlineNarrowText*, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("resolve_cstr");
    return env->heap_text.c_str();
}

void spy_req_open(const char* path,
                  std::uint32_t mode,
                  DecodeRequestResource** out_res,
                  void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("open_resource");
    env->opened_path = path != nullptr ? path : "";
    env->opened_mode = mode;
    *out_res = env->resource_to_return;
}

bool spy_req_valid(DecodeRequestResource*, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("resource_valid");
    return env->resource_valid;
}

std::uint32_t spy_req_size(DecodeRequestResource*, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("resource_size");
    return env->resource_bytes;
}

void* spy_req_alloc(std::size_t bytes, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("alloc_array");
    env->allocated.assign(bytes, 0u);
    return env->allocated.data();
}

void spy_req_read(DecodeRequestResource*, void* dst, std::uint32_t bytes, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("resource_read");
    if (bytes > 0u && !env->payload.empty()) {
        std::memcpy(dst, env->payload.data(), bytes);
    }
}

void spy_req_destroy(DecodeRequestResource*, std::uint32_t flag, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("destroy_resource");
    env->destroyed_flag = flag;
}

std::int32_t spy_req_reset_event(std::uint32_t handle, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("reset_event");
    env->reset_event_handle = handle;
    return 1;
}

std::int32_t spy_req_set_event(std::uint32_t handle, void* ud) {
    auto* env = static_cast<RequestPrepareTestEnv*>(ud);
    env->events.push_back("set_event");
    env->set_event_handle = handle;
    return 1;
}

void test_decode_request_prepare() {
    // 1. Happy path with SSO string, old buffers freed, resource destroyed before events.
    {
        DecodeWorkerThread worker{};
        worker.request_event = 0x1111u;
        worker.idle_event = 0x2222u;
        worker.unknown_40 = 99u;
        worker.unknown_48 = 77u;
        worker.unknown_4c[0] = 0xAAu;
        worker.unknown_4c[1] = 0x55u;
        worker.unknown_4c[0x100] = 0xBBu;

        int dummy_a = 1;
        int dummy_b = 2;
        void* buf_3c = &dummy_a;
        void* buf_44 = &dummy_b;

        rr::recovered::InlineNarrowText path{};
        std::memcpy(path.buffer, "song.mp3", 9);
        path.length = 8u;
        path.capacity = 15u;

        DecodeRequestResource res{};
        res.ref_count = 1u;

        RequestPrepareTestEnv env{};
        env.resource_to_return = &res;
        env.resource_valid = true;
        env.resource_bytes = 4u;
        env.payload = {0x10u, 0x20u, 0x30u, 0x40u};

        DecodeRequestPrepareHooks hooks{};
        hooks.buffer_3c = &buf_3c;
        hooks.buffer_44 = &buf_44;
        hooks.reset_text = &spy_req_reset_text;
        hooks.delete_array = &spy_req_delete_array;
        hooks.assign_text = &spy_req_assign_text;
        hooks.resolve_text_cstr = &spy_req_resolve_cstr;
        hooks.open_resource = &spy_req_open;
        hooks.resource_is_valid = &spy_req_valid;
        hooks.resource_size = &spy_req_size;
        hooks.allocate_array = &spy_req_alloc;
        hooks.resource_read = &spy_req_read;
        hooks.destroy_resource = &spy_req_destroy;
        hooks.reset_event = &spy_req_reset_event;
        hooks.set_event = &spy_req_set_event;
        hooks.user_data = &env;

        assert(decode_request_prepare(&worker, &path, 0x42u, hooks));
        assert(worker.unknown_38 == 0x42u);
        assert(worker.unknown_3c == 0u && buf_3c == nullptr);
        assert(worker.unknown_40 == 0u);
        assert(worker.unknown_48 == 4u);
        assert(buf_44 == env.allocated.data());
        assert(env.allocated == env.payload);
        assert(worker.unknown_4c[0] == 0u);
        assert(worker.unknown_4c[1] == 0x55u);
        assert(worker.unknown_4c[0x100] == 0u);
        assert(env.deleted_arrays.size() == 2u && env.deleted_arrays[0] == &dummy_a &&
               env.deleted_arrays[1] == &dummy_b);
        assert(env.opened_path == "song.mp3" && env.opened_mode == 1u);
        assert(res.ref_count == 0u && env.destroyed_flag == 1u);
        assert(env.reset_event_handle == 0x2222u && env.set_event_handle == 0x1111u);
        const std::vector<std::string> expected_order = {
            "reset_text",       "delete_array",  "delete_array",
            "assign_text",      "open_resource", "resource_valid",
            "resource_size",    "alloc_array",   "resource_read",
            "destroy_resource", "reset_event",   "set_event",
        };
        assert(env.events == expected_order);
    }

    // 2. Self-alias skips assign_text; heap text (capacity >= 16) uses resolve_text_cstr;
    //    invalid resource releases without signaling events.
    {
        DecodeWorkerThread worker{};
        worker.text.capacity = 32u;
        DecodeRequestResource res{};
        res.ref_count = 2u;

        RequestPrepareTestEnv env{};
        env.resource_to_return = &res;
        env.resource_valid = false;
        env.heap_text = "music/long_track_name_exceeds_sso.ogg";

        DecodeRequestPrepareHooks hooks{};
        hooks.reset_text = &spy_req_reset_text;
        hooks.delete_array = &spy_req_delete_array;
        hooks.assign_text = &spy_req_assign_text;
        hooks.resolve_text_cstr = &spy_req_resolve_cstr;
        hooks.open_resource = &spy_req_open;
        hooks.resource_is_valid = &spy_req_valid;
        hooks.destroy_resource = &spy_req_destroy;
        hooks.reset_event = &spy_req_reset_event;
        hooks.set_event = &spy_req_set_event;
        hooks.user_data = &env;

        assert(!decode_request_prepare(&worker, &worker.text, 7u, hooks));
        assert(env.opened_path == env.heap_text);
        // ref_count decremented 2 -> 1 so destroy_resource is NOT called.
        assert(res.ref_count == 1u);
        assert(env.reset_event_handle == 0u && env.set_event_handle == 0u);
        const std::vector<std::string> expected_order = {
            "reset_text", "delete_array", "delete_array",
            "resolve_cstr", "open_resource", "resource_valid",
        };
        assert(env.events == expected_order);
    }

    // 3. Null resource returns false without calling resource_valid or destroy_resource.
    {
        DecodeWorkerThread worker{};
        RequestPrepareTestEnv env{};
        env.resource_to_return = nullptr;
        DecodeRequestPrepareHooks hooks{};
        hooks.delete_array = &spy_req_delete_array;
        hooks.open_resource = &spy_req_open;
        hooks.resource_is_valid = &spy_req_valid;
        hooks.destroy_resource = &spy_req_destroy;
        hooks.user_data = &env;
        assert(!decode_request_prepare(&worker, &worker.text, 0u, hooks));
        assert(env.events.size() == 3u && env.events[2] == "open_resource");
    }
}

struct Mp3TestEnv {
    std::vector<std::string> events;
    bool fail_create = false;
    std::int32_t fmt_err = 0;
    std::int32_t append_rc = 0;
    std::int32_t query_len = 5;
    std::size_t chunk_step = 0;
    std::vector<std::vector<float>> chunks;
    bool inject_interrupted = false;
    AudioId3v1Metadata* id3v1 = nullptr;
    AudioId3v2Metadata* id3v2 = nullptr;
    std::uint32_t observed_rate = 0;
    std::vector<std::size_t> alloc_sizes;
    int delete_array_calls = 0;
};

void spy_mp3_init1(void* ud) { static_cast<Mp3TestEnv*>(ud)->events.push_back("init1"); }
void spy_mp3_init2(void* ud) { static_cast<Mp3TestEnv*>(ud)->events.push_back("init2"); }
void spy_mp3_init3(void* ud) { static_cast<Mp3TestEnv*>(ud)->events.push_back("init3"); }

AudioDecoder* spy_mp3_create(std::uint32_t ready, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    assert(ready == 1u);
    env->events.push_back("create");
    if (env->fail_create) {
        return nullptr;
    }
    auto* d = static_cast<AudioDecoder*>(std::calloc(1u, sizeof(AudioDecoder)));
    d->last_error = kAudioNeedMoreStatus;
    return d;
}

std::int32_t spy_mp3_close_reset(AudioDecoder*, void* ud) {
    static_cast<Mp3TestEnv*>(ud)->events.push_back("close_reset");
    return 0;
}

void spy_mp3_init_feed(AudioDecoder* d, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    assert(d->backend_table_address == kAudioFeedBackendTableAddress);
    assert(d->stream_flags == 0u);
    env->events.push_back("init_feed");
}

int spy_mp3_reset_fmt(AudioDecoder*, void* ud) {
    static_cast<Mp3TestEnv*>(ud)->events.push_back("reset_fmt");
    return 0;
}

std::int32_t spy_mp3_cfg_fmt(AudioDecoder*, std::uint32_t rate, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    env->observed_rate = rate;
    env->events.push_back("cfg_fmt");
    return env->fmt_err;
}

std::int32_t spy_mp3_append(AudioDecoder*, const void*, std::int32_t, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    env->events.push_back("append");
    return env->append_rc;
}

std::int32_t spy_mp3_query_len(AudioDecoder*, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    env->events.push_back("query_len");
    return env->query_len;
}

std::int32_t spy_mp3_decode_chunk(AudioDecoder*,
                                  const void** out_chunk,
                                  std::uint32_t* out_bytes,
                                  void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    if (env->inject_interrupted) {
        env->inject_interrupted = false;
        *out_chunk = nullptr;
        *out_bytes = 0u;
        return kNameStateInterruptedStatus;
    }
    if (env->chunk_step < env->chunks.size()) {
        const auto& c = env->chunks[env->chunk_step++];
        *out_chunk = c.data();
        *out_bytes = static_cast<std::uint32_t>(c.size() * sizeof(float));
        return 0;
    }
    *out_chunk = nullptr;
    *out_bytes = 0u;
    return 0;
}

std::int32_t spy_mp3_get_id3(AudioDecoder*,
                             AudioId3v1Metadata** out_v1,
                             AudioId3v2Metadata** out_v2,
                             void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    *out_v1 = env->id3v1;
    *out_v2 = env->id3v2;
    env->events.push_back("get_id3");
    return 0;
}

void spy_mp3_destroy(AudioDecoder*, void* ud) {
    static_cast<Mp3TestEnv*>(ud)->events.push_back("destroy");
}

void spy_mp3_free_dec(void* p, void* ud) {
    static_cast<Mp3TestEnv*>(ud)->events.push_back("free_dec");
    std::free(p);
}

void* spy_mp3_alloc_arr(std::size_t bytes, void* ud) {
    auto* env = static_cast<Mp3TestEnv*>(ud);
    env->alloc_sizes.push_back(bytes);
    return std::malloc(bytes > 0u ? bytes : 4u);
}

void spy_mp3_del_arr(void* p, void* ud) {
    static_cast<Mp3TestEnv*>(ud)->delete_array_calls += 1;
    std::free(p);
}

void test_decode_mp3_buffer() {
    // 1. Happy path: runs one-time init, handles -11 interrupted, grows buffer (+cap/5),
    //    prefers ID3v2 over ID3v1, cleans up in original order.
    {
        std::uint32_t init_flag = 0u;
        Mp3TestEnv env{};
        env.query_len = 5; // initial cap 5 floats; growth -> 5 + 5/5 = 6 floats
        env.inject_interrupted = true;
        env.chunks = {
            {1.0f, 2.0f, 3.0f, 4.0f},
            {5.0f, 6.0f},
        };

        std::uint8_t v2_title_bytes[] = "Neon Riff";
        std::uint8_t v2_artist_bytes[] = "Foam Engine";
        AudioStorage v2_title{v2_title_bytes, 10u, 10u};
        AudioStorage v2_artist{v2_artist_bytes, 12u, 12u};
        AudioId3v2Metadata id3v2{3u, &v2_title, &v2_artist};
        AudioId3v1Metadata id3v1{};
        std::memcpy(id3v1.title, "FallbackTitle", 14);
        std::memcpy(id3v1.artist, "FallbackArtist", 15);
        env.id3v1 = &id3v1;
        env.id3v2 = &id3v2;

        Mp3DecodeHooks hooks{};
        hooks.initialized_flag = &init_flag;
        hooks.init_stage_1 = &spy_mp3_init1;
        hooks.init_stage_2 = &spy_mp3_init2;
        hooks.init_stage_3 = &spy_mp3_init3;
        hooks.create_decoder = &spy_mp3_create;
        hooks.close_reset = &spy_mp3_close_reset;
        hooks.init_feed_backend = &spy_mp3_init_feed;
        hooks.reset_format_state_fn = &spy_mp3_reset_fmt;
        hooks.configure_format = &spy_mp3_cfg_fmt;
        hooks.append_buffer = &spy_mp3_append;
        hooks.query_length = &spy_mp3_query_len;
        hooks.decode_chunk = &spy_mp3_decode_chunk;
        hooks.get_id3 = &spy_mp3_get_id3;
        hooks.destroy_decoder = &spy_mp3_destroy;
        hooks.free_decoder = &spy_mp3_free_dec;
        hooks.allocate_array = &spy_mp3_alloc_arr;
        hooks.delete_array = &spy_mp3_del_arr;
        hooks.user_data = &env;

        const std::uint8_t mp3_bytes[4] = {0xffu, 0xfbu, 0x90u, 0x00u};
        float* pcm = nullptr;
        std::uint32_t sample_count = 0u;
        char title[256]{};
        char artist[256]{};

        assert(decode_mp3_buffer(mp3_bytes, 4u, 44100u, &pcm, &sample_count, title, artist, hooks));
        assert(init_flag == 1u);
        assert(sample_count == 6u);
        assert(pcm != nullptr);
        for (std::uint32_t i = 0u; i < 6u; ++i) {
            assert(pcm[i] == static_cast<float>(i + 1u));
        }
        assert(std::strcmp(title, "Neon Riff") == 0);
        assert(std::strcmp(artist, "Foam Engine") == 0);
        // Initial allocation 5*4=20 bytes, growth 6*4=24 bytes, old buffer freed once.
        assert(env.alloc_sizes.size() == 2u && env.alloc_sizes[0] == 20u &&
               env.alloc_sizes[1] == 24u);
        assert(env.delete_array_calls == 1);
        std::free(pcm);

        const std::vector<std::string> expected_events = {
            "init1", "init2", "init3", "create", "close_reset", "init_feed",
            "reset_fmt", "cfg_fmt", "append", "query_len", "get_id3",
            "close_reset", "destroy", "free_dec",
        };
        assert(env.events == expected_events);

        // 2. Second call skips init1..3, query_length == 0 defaults to rate * 0x3c0,
        //    and falls back to ID3v1 when ID3v2 is absent.
        env.events.clear();
        env.alloc_sizes.clear();
        env.chunk_step = 0u;
        env.chunks = {{9.0f}};
        env.query_len = 0;
        env.id3v2 = nullptr;
        pcm = nullptr;
        sample_count = 0u;
        std::memset(title, 0, sizeof(title));
        std::memset(artist, 0, sizeof(artist));
        assert(decode_mp3_buffer(mp3_bytes, 0u, 100u, &pcm, &sample_count, title, artist, hooks));
        assert(sample_count == 1u && pcm[0] == 9.0f);
        assert(env.alloc_sizes.size() == 1u && env.alloc_sizes[0] == 100u * 0x3c0u * 4u);
        assert(std::strcmp(title, "FallbackTitle") == 0);
        assert(std::strcmp(artist, "FallbackArtist") == 0);
        assert(env.events[0] == "create"); // init1..3 skipped
        std::free(pcm);
    }

    // 3. Error paths: null decoder, format error, null input with nonzero size, negative length.
    {
        std::uint32_t init_flag = 1u;
        Mp3TestEnv env{};
        Mp3DecodeHooks hooks{};
        hooks.initialized_flag = &init_flag;
        hooks.create_decoder = &spy_mp3_create;
        hooks.close_reset = &spy_mp3_close_reset;
        hooks.init_feed_backend = &spy_mp3_init_feed;
        hooks.reset_format_state_fn = &spy_mp3_reset_fmt;
        hooks.configure_format = &spy_mp3_cfg_fmt;
        hooks.append_buffer = &spy_mp3_append;
        hooks.query_length = &spy_mp3_query_len;
        hooks.destroy_decoder = &spy_mp3_destroy;
        hooks.free_decoder = &spy_mp3_free_dec;
        hooks.user_data = &env;

        env.fail_create = true;
        assert(!decode_mp3_buffer(nullptr, 0u, 44100u, nullptr, nullptr, nullptr, nullptr, hooks));
        assert(env.events.size() == 2u && env.events[0] == "create" && env.events[1] == "reset_fmt");

        env.fail_create = false;
        env.fmt_err = 7;
        assert(!decode_mp3_buffer(nullptr, 0u, 44100u, nullptr, nullptr, nullptr, nullptr, hooks));

        env.fmt_err = 0;
        assert(!decode_mp3_buffer(nullptr, 16u, 44100u, nullptr, nullptr, nullptr, nullptr, hooks));

        env.query_len = -1;
        const std::uint8_t b = 0u;
        assert(!decode_mp3_buffer(&b, 1u, 44100u, nullptr, nullptr, nullptr, nullptr, hooks));
    }
}

struct OggTestEnv {
    std::int32_t open_rc = 0;
    std::int32_t seekable = 1;
    std::int32_t links = 3;
    std::int32_t current_link = 2;
    OggVorbisInfo infos[3]{};
    std::int64_t total_pcm = 10;
    double opened_ratio = 0.0;
    OggResamplerState* resampler = nullptr;
    std::size_t read_call = 0;
    std::vector<std::vector<float>> read_batches;
    std::vector<std::int32_t> read_max_requests;
    std::vector<std::int32_t> process_in_counts;
    std::vector<std::int32_t> process_last_flags;
    std::vector<void*> free_order;
    bool deleted_scratch = false;
    bool cleared_ov = false;
    OggVorbisCallbackTable observed_callbacks{};
};

std::int32_t spy_ogg_open(OggMemoryStream* stream,
                          OggVorbisFileState* vf,
                          const OggVorbisCallbackTable& callbacks,
                          void* ud) {
    auto* env = static_cast<OggTestEnv*>(ud);
    assert(stream->position == 0u);
    env->observed_callbacks = callbacks;
    if (env->open_rc < 0) {
        return env->open_rc;
    }
    vf->seekable = env->seekable;
    vf->links = env->links;
    vf->current_link = env->current_link;
    vf->vi = env->infos;
    return 0;
}

std::int64_t spy_ogg_pcm_total(OggVorbisFileState*, std::int32_t link, void* ud) {
    assert(link == -1);
    return static_cast<OggTestEnv*>(ud)->total_pcm;
}

OggResamplerState* spy_ogg_resampler_open(double ratio, void* ud) {
    auto* env = static_cast<OggTestEnv*>(ud);
    env->opened_ratio = ratio;
    return env->resampler;
}

std::int32_t spy_ogg_read(OggVorbisFileState*,
                          float* dst,
                          std::int32_t max_samples,
                          void* ud) {
    auto* env = static_cast<OggTestEnv*>(ud);
    env->read_max_requests.push_back(max_samples);
    if (env->read_call >= env->read_batches.size()) {
        return 0;
    }
    const auto& batch = env->read_batches[env->read_call++];
    std::memcpy(dst, batch.data(), batch.size() * sizeof(float));
    return static_cast<std::int32_t>(batch.size());
}

std::int32_t spy_ogg_process(OggResamplerState*,
                             double,
                             const float* in_buffer,
                             std::int32_t in_count,
                             std::int32_t last_flag,
                             std::int32_t* in_used,
                             float* out_buffer,
                             std::int32_t out_capacity,
                             void* ud) {
    auto* env = static_cast<OggTestEnv*>(ud);
    env->process_in_counts.push_back(in_count);
    env->process_last_flags.push_back(last_flag);
    if (last_flag == 0 && env->process_in_counts.size() == 1u) {
        // Consume 3 of 5 samples on the first batch, leaving 2 samples to ping-pong carry.
        *in_used = 3;
        const std::int32_t n = 3 <= out_capacity ? 3 : out_capacity;
        for (std::int32_t i = 0; i < n; ++i) {
            out_buffer[i] = in_buffer[i] * 10.0f;
        }
        return n;
    }
    *in_used = in_count;
    const std::int32_t n = in_count <= out_capacity ? in_count : out_capacity;
    for (std::int32_t i = 0; i < n; ++i) {
        out_buffer[i] = in_buffer[i] * 10.0f;
    }
    return n;
}

void spy_ogg_clear(OggVorbisFileState*, void* ud) {
    static_cast<OggTestEnv*>(ud)->cleared_ov = true;
}

void spy_ogg_del_arr(void* block, void* ud) {
    static_cast<OggTestEnv*>(ud)->deleted_scratch = true;
    std::free(block);
}

void spy_ogg_free(void* block, void* ud) {
    static_cast<OggTestEnv*>(ud)->free_order.push_back(block);
}

void test_decode_ogg_vorbis_buffer() {
    // 1. Open failure returns false without touching outputs or calling ov_clear.
    {
        OggTestEnv env{};
        env.open_rc = -132;
        OggDecodeHooks hooks{};
        hooks.open_callbacks = &spy_ogg_open;
        hooks.ov_clear = &spy_ogg_clear;
        hooks.user_data = &env;

        float* out = nullptr;
        std::uint32_t count = 77u;
        assert(!decode_ogg_vorbis_buffer(nullptr, 0u, 44100u, &out, &count, hooks));
        assert(out == nullptr && count == 77u && !env.cleared_ov);
        assert(env.observed_callbacks.read_address == kOggMemoryReadCallbackAddress);
        assert(env.observed_callbacks.seek_address == kOggMemorySeekCallbackAddress);
        assert(env.observed_callbacks.close_address == kOggMemoryCloseCallbackAddress);
        assert(env.observed_callbacks.tell_address == kOggMemoryTellCallbackAddress);
    }

    // 2. Happy path: multi-link vi selection, ping-pong residual carry-over,
    //    final last_flag=1 flush, exact 5-step resampler free order, and ov_clear.
    {
        OggTestEnv env{};
        env.infos[0].rate = 11025;
        env.infos[1].rate = 22050;
        env.infos[2].rate = 22050; // selected when seekable!=0 && links>=3 && current_link==2
        env.total_pcm = 8;         // 8 * (44100 / 22050) = 16 output capacity
        env.read_batches = {
            {1.0f, 2.0f, 3.0f, 4.0f, 5.0f}, // consumes 3, carries {4, 5}
            {6.0f, 7.0f},                   // appends after {4, 5} -> {4, 5, 6, 7}, consumes all 4
        };

        int tag00 = 0, tag04 = 0, tag2c = 0, tag40 = 0;
        OggResamplerState resampler{};
        resampler.field_00 = &tag00;
        resampler.field_04 = &tag04;
        resampler.field_2c = &tag2c;
        resampler.field_40 = &tag40;
        env.resampler = &resampler;

        OggDecodeHooks hooks{};
        hooks.open_callbacks = &spy_ogg_open;
        hooks.pcm_total = &spy_ogg_pcm_total;
        hooks.resampler_open = &spy_ogg_resampler_open;
        hooks.read_samples = &spy_ogg_read;
        hooks.resampler_process = &spy_ogg_process;
        hooks.ov_clear = &spy_ogg_clear;
        hooks.delete_array = &spy_ogg_del_arr;
        hooks.free_block = &spy_ogg_free;
        hooks.user_data = &env;

        const std::uint8_t ogg_bytes[4] = {'O', 'g', 'g', 'S'};
        float* out = nullptr;
        std::uint32_t count = 0u;
        assert(decode_ogg_vorbis_buffer(ogg_bytes, 4u, 44100u, &out, &count, hooks));
        assert(env.opened_ratio == 2.0);
        assert(count == 7u);
        assert(out != nullptr);
        for (std::uint32_t i = 0u; i < 7u; ++i) {
            assert(out[i] == static_cast<float>(i + 1u) * 10.0f);
        }
        std::free(out);

        // Read max sizes: first 0x8000, second 0x8000 - 2 (leftover=2), third 0x8000 (leftover=0).
        assert(env.read_max_requests.size() == 3u);
        assert(env.read_max_requests[0] == kOggReadChunkSamples);
        assert(env.read_max_requests[1] == kOggReadChunkSamples - 2);
        assert(env.read_max_requests[2] == kOggReadChunkSamples);

        // Process calls: (5, last=0), (4, last=0), (0, last=1).
        assert(env.process_in_counts == std::vector<std::int32_t>({5, 4, 0}));
        assert(env.process_last_flags == std::vector<std::int32_t>({0, 0, 1}));

        assert(env.deleted_scratch);
        assert(env.cleared_ov);
        // Exact 5-call free order at 0x4f8d65..0x4f8d8a: +0x2c, +0x40, +0x00, +0x04, resampler.
        const std::vector<void*> expected_frees = {
            &tag2c, &tag40, &tag00, &tag04, &resampler};
        assert(env.free_order == expected_frees);
    }
}

struct DispatchTestEnv {
    DecodeWorkerThread* worker = nullptr;
    void** buffer_3c = nullptr;
    void** buffer_44 = nullptr;
    std::string heap_path;

    struct Step {
        std::string path;
        bool use_heap = false;
        void* input_buf = nullptr;
        std::uint32_t input_size = 0u;
        void* initial_out_buf = nullptr;
        std::uint32_t initial_out_count = 0u;
        std::uint32_t target_rate = 44100u;
        bool stop = false;
    };
    std::vector<Step> steps;
    std::size_t step_index = 0u;

    std::vector<std::string> events;
    std::vector<std::pair<std::string, std::string>> stricmp_calls;
    std::vector<void*> deleted_blocks;

    bool flac_return = true;
    bool mp3_return = true;
    bool ogg_return = true;
    float* produced_samples = nullptr;
    std::uint32_t produced_count = 0u;
    std::string produced_title;
    std::string produced_artist;

    bool saw_flac_repeated_slots = false;
    bool saw_mp3_repeated_slots = false;
    std::uint32_t last_mp3_rate = 0u;
    std::uint32_t last_ogg_rate = 0u;
    const std::uint8_t* last_input_ptr = nullptr;
    std::uint32_t last_input_size = 0u;
};

void assign_dispatch_path(DecodeWorkerThread& worker,
                          const std::string& path,
                          bool use_heap,
                          std::string& heap_storage) {
    std::memset(worker.text.buffer, 0, sizeof(worker.text.buffer));
    worker.text.length = static_cast<std::uint32_t>(path.size());
    if (!use_heap && path.size() < sizeof(worker.text.buffer)) {
        if (!path.empty()) {
            std::memcpy(worker.text.buffer, path.data(), path.size());
        }
        worker.text.capacity = 15u;
    } else {
        heap_storage = path;
        worker.text.capacity = static_cast<std::uint32_t>(path.size() < 16u ? 31u : path.size());
    }
}

std::uint32_t spy_dispatch_wait(std::uint32_t handle,
                                std::uint32_t timeout_ms,
                                void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    assert(timeout_ms == kWaitInfiniteTimeout);
    env->events.push_back("wait:" + std::to_string(handle));
    if (env->step_index < env->steps.size()) {
        const auto& s = env->steps[env->step_index++];
        env->worker->stop = s.stop ? 1u : 0u;
        if (!s.stop) {
            assign_dispatch_path(*env->worker, s.path, s.use_heap, env->heap_path);
            env->worker->unknown_38 = s.target_rate;
            if (env->buffer_3c != nullptr) {
                *env->buffer_3c = s.initial_out_buf;
            }
            env->worker->unknown_3c = static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(s.initial_out_buf) & 0xffffffffu);
            env->worker->unknown_40 = s.initial_out_count;
            if (env->buffer_44 != nullptr) {
                *env->buffer_44 = s.input_buf;
            }
            env->worker->unknown_44 = static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(s.input_buf) & 0xffffffffu);
            env->worker->unknown_48 = s.input_size;
        }
    } else {
        env->worker->stop = 1u;
    }
    return 0u;
}

std::int32_t spy_dispatch_set_event(std::uint32_t handle, void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->events.push_back("set:" + std::to_string(handle));
    return 1;
}

const char* spy_dispatch_resolve_text(const rr::recovered::InlineNarrowText* /*text*/,
                                      void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    return env->heap_path.c_str();
}

int spy_dispatch_stricmp(const char* lhs, const char* rhs, void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->stricmp_calls.emplace_back(lhs != nullptr ? lhs : "", rhs != nullptr ? rhs : "");
    for (;;) {
        unsigned char ca = static_cast<unsigned char>(*lhs);
        unsigned char cb = static_cast<unsigned char>(*rhs);
        if (ca >= 'A' && ca <= 'Z') {
            ca = static_cast<unsigned char>(ca + ('a' - 'A'));
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = static_cast<unsigned char>(cb + ('a' - 'A'));
        }
        if (ca != cb) {
            return static_cast<int>(ca) - static_cast<int>(cb);
        }
        if (ca == 0u) {
            return 0;
        }
        ++lhs;
        ++rhs;
    }
}

bool spy_dispatch_flac(const std::uint8_t* input_data,
                       std::uint32_t input_size,
                       std::uint32_t* slot1_40,
                       float** out_samples,
                       std::uint32_t* out_sample_count,
                       char* out_title,
                       std::uint32_t* slot5_40,
                       char* out_artist,
                       std::uint32_t* slot7_40,
                       void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->events.push_back("decode_flac");
    env->last_input_ptr = input_data;
    env->last_input_size = input_size;
    env->saw_flac_repeated_slots =
        (slot1_40 == &env->worker->unknown_40) &&
        (out_sample_count == &env->worker->unknown_40) &&
        (slot5_40 == &env->worker->unknown_40) &&
        (slot7_40 == &env->worker->unknown_40) &&
        (out_title == reinterpret_cast<char*>(&env->worker->unknown_4c[0])) &&
        (out_artist == reinterpret_cast<char*>(&env->worker->unknown_4c[0x100u]));
    *out_samples = env->produced_samples;
    *out_sample_count = env->produced_count;
    if (!env->produced_title.empty()) {
        std::memcpy(out_title, env->produced_title.c_str(), env->produced_title.size() + 1u);
    }
    if (!env->produced_artist.empty()) {
        std::memcpy(out_artist, env->produced_artist.c_str(), env->produced_artist.size() + 1u);
    }
    return env->flac_return;
}

bool spy_dispatch_mp3(const std::uint8_t* input_data,
                      std::uint32_t input_size,
                      std::uint32_t target_sample_rate,
                      float** out_samples,
                      std::uint32_t* out_sample_count,
                      char* out_title,
                      std::uint32_t* slot5_40,
                      char* out_artist,
                      std::uint32_t* slot7_40,
                      void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->events.push_back("decode_mp3");
    env->last_input_ptr = input_data;
    env->last_input_size = input_size;
    env->last_mp3_rate = target_sample_rate;
    env->saw_mp3_repeated_slots =
        (out_sample_count == &env->worker->unknown_40) &&
        (slot5_40 == &env->worker->unknown_40) &&
        (slot7_40 == &env->worker->unknown_40) &&
        (out_title == reinterpret_cast<char*>(&env->worker->unknown_4c[0])) &&
        (out_artist == reinterpret_cast<char*>(&env->worker->unknown_4c[0x100u]));
    *out_samples = env->produced_samples;
    *out_sample_count = env->produced_count;
    return env->mp3_return;
}

bool spy_dispatch_ogg(const std::uint8_t* input_data,
                      std::uint32_t input_size,
                      std::uint32_t target_sample_rate,
                      float** out_samples,
                      std::uint32_t* out_sample_count,
                      void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->events.push_back("decode_ogg");
    env->last_input_ptr = input_data;
    env->last_input_size = input_size;
    env->last_ogg_rate = target_sample_rate;
    *out_samples = env->produced_samples;
    *out_sample_count = env->produced_count;
    return env->ogg_return;
}

void spy_dispatch_delete_array(void* block, void* user_data) {
    auto* env = static_cast<DispatchTestEnv*>(user_data);
    env->events.push_back("delete");
    env->deleted_blocks.push_back(block);
}

void test_decode_worker_dispatch() {
    assert(decode_worker_dispatch(nullptr) == 0u);

    // 1. Immediate stop on initial wait: returns 0 without signaling idle_event or touching buffers.
    {
        DecodeWorkerThread worker{};
        worker.request_event = 0x111u;
        worker.idle_event = 0x222u;
        worker.stop = 1u;
        void* buf3c = reinterpret_cast<void*>(0x1234u);
        void* buf44 = reinterpret_cast<void*>(0x5678u);
        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;
        env.steps.push_back({"", false, nullptr, 0u, nullptr, 0u, 0u, true});

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.wait_for_single_object = &spy_dispatch_wait;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.delete_array = &spy_dispatch_delete_array;
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.events == std::vector<std::string>({"wait:273"}));
        assert(env.deleted_blocks.empty());
        assert(buf3c == reinterpret_cast<void*>(0x1234u));
        assert(buf44 == reinterpret_cast<void*>(0x5678u));
    }

    // 2. .flac (heap path with multiple dots), success: deletes input, preserves output & tags.
    {
        DecodeWorkerThread worker{};
        worker.request_event = 10u;
        worker.idle_event = 20u;
        std::uint8_t in_bytes[16]{};
        float out_pcm[4]{1.0f, 2.0f, 3.0f, 4.0f};
        void* buf3c = nullptr;
        void* buf44 = nullptr;

        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;
        env.flac_return = true;
        env.produced_samples = out_pcm;
        env.produced_count = 4u;
        env.produced_title = "RiffTitle";
        env.produced_artist = "RiffArtist";
        env.steps.push_back({"music.v1/track.backup.FLAC", true, in_bytes, 16u, nullptr, 0u, 48000u, false});
        env.steps.push_back({"", false, nullptr, 0u, nullptr, 0u, 0u, true});

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.wait_for_single_object = &spy_dispatch_wait;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.resolve_text_cstr = &spy_dispatch_resolve_text;
        hooks.stricmp_fn = &spy_dispatch_stricmp;
        hooks.decode_flac = &spy_dispatch_flac;
        hooks.delete_array = &spy_dispatch_delete_array;
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.saw_flac_repeated_slots);
        assert(env.last_input_ptr == in_bytes);
        assert(env.last_input_size == 16u);
        // Short-circuited on the very first _stricmp against ".flac".
        assert(env.stricmp_calls.size() == 1u);
        assert(env.stricmp_calls[0].first == ".FLAC");
        assert(env.stricmp_calls[0].second == ".flac");
        // Deleted input only; preserved output buffer, sample count, and tags.
        assert(env.deleted_blocks == std::vector<void*>({in_bytes}));
        assert(buf44 == nullptr && worker.unknown_44 == 0u && worker.unknown_48 == 0u);
        assert(buf3c == out_pcm && worker.unknown_40 == 4u);
        assert(std::strcmp(reinterpret_cast<const char*>(&worker.unknown_4c[0]), "RiffTitle") == 0);
        assert(std::strcmp(reinterpret_cast<const char*>(&worker.unknown_4c[0x100u]), "RiffArtist") == 0);
        assert(env.events == std::vector<std::string>(
                                 {"wait:10", "decode_flac", "delete", "set:20", "wait:10"}));
    }

    // 3. .fla (second check) failure: deletes input AND deletes output, clears +0x3c/+0x40.
    {
        DecodeWorkerThread worker{};
        worker.request_event = 11u;
        worker.idle_event = 21u;
        std::uint8_t in_bytes[8]{};
        float partial_pcm[2]{};
        void* buf3c = nullptr;
        void* buf44 = nullptr;

        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;
        env.flac_return = false;
        env.produced_samples = partial_pcm;
        env.produced_count = 99u;
        env.steps.push_back({"song.Fla", false, in_bytes, 8u, nullptr, 0u, 44100u, false});
        env.steps.push_back({"", false, nullptr, 0u, nullptr, 0u, 0u, true});

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.wait_for_single_object = &spy_dispatch_wait;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.stricmp_fn = &spy_dispatch_stricmp;
        hooks.decode_flac = &spy_dispatch_flac;
        hooks.delete_array = &spy_dispatch_delete_array;
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.stricmp_calls.size() == 2u);
        assert(env.stricmp_calls[0].second == ".flac");
        assert(env.stricmp_calls[1].second == ".fla");
        assert(env.deleted_blocks == std::vector<void*>({in_bytes, partial_pcm}));
        assert(buf44 == nullptr && worker.unknown_44 == 0u && worker.unknown_48 == 0u);
        assert(buf3c == nullptr && worker.unknown_3c == 0u && worker.unknown_40 == 0u);
    }

    // 4. .mp3 (dot at index 0: ".MP3") and .ogg (exact check order + multi-iteration loop).
    {
        DecodeWorkerThread worker{};
        worker.request_event = 12u;
        worker.idle_event = 22u;
        std::uint8_t in_mp3[12]{};
        std::uint8_t in_ogg[20]{};
        float out_ogg[3]{};
        void* buf3c = nullptr;
        void* buf44 = nullptr;

        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;
        env.mp3_return = true;
        env.ogg_return = true;
        env.produced_samples = out_ogg;
        env.produced_count = 3u;
        env.steps.push_back({".MP3", false, in_mp3, 12u, nullptr, 0u, 44100u, false});
        env.steps.push_back({"track.OgG", false, in_ogg, 20u, nullptr, 0u, 22050u, false});
        env.steps.push_back({"", false, nullptr, 0u, nullptr, 0u, 0u, true});

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.wait_for_single_object = &spy_dispatch_wait;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.stricmp_fn = &spy_dispatch_stricmp;
        hooks.decode_mp3 = &spy_dispatch_mp3;
        hooks.decode_ogg = &spy_dispatch_ogg;
        hooks.delete_array = &spy_dispatch_delete_array;
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.saw_mp3_repeated_slots);
        assert(env.last_mp3_rate == 44100u);
        assert(env.last_ogg_rate == 22050u);
        // 3 checks for .MP3 (.flac, .fla, .mp3) + 4 checks for .OgG (.flac, .fla, .mp3, .ogg).
        assert(env.stricmp_calls.size() == 7u);
        assert(env.stricmp_calls[2].second == ".mp3");
        assert(env.stricmp_calls[6].second == ".ogg");
        assert(env.deleted_blocks == std::vector<void*>({in_mp3, in_ogg}));
        assert(buf3c == out_ogg && worker.unknown_40 == 3u);
    }

    // 5. Unrecognized extension (.m4a — no M4A branch), no dot, and empty path bypass cleanup.
    {
        DecodeWorkerThread worker{};
        worker.request_event = 13u;
        worker.idle_event = 23u;
        std::uint8_t sentinel_in[4]{};
        float sentinel_out[2]{};
        void* buf3c = nullptr;
        void* buf44 = nullptr;

        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;
        env.steps.push_back({"song.m4a", false, sentinel_in, 4u, sentinel_out, 77u, 44100u, false});
        env.steps.push_back({"nodotname", false, sentinel_in, 5u, sentinel_out, 88u, 44100u, false});
        env.steps.push_back({"", false, sentinel_in, 6u, sentinel_out, 99u, 44100u, false});
        env.steps.push_back({"", false, nullptr, 0u, nullptr, 0u, 0u, true});

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.wait_for_single_object = &spy_dispatch_wait;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.stricmp_fn = &spy_dispatch_stricmp;
        hooks.decode_flac = &spy_dispatch_flac;
        hooks.decode_mp3 = &spy_dispatch_mp3;
        hooks.decode_ogg = &spy_dispatch_ogg;
        hooks.delete_array = &spy_dispatch_delete_array;
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.deleted_blocks.empty());
        // Only .m4a ran the 4 _stricmp probes; nodotname and empty skipped _stricmp.
        assert(env.stricmp_calls.size() == 4u);
        assert(env.stricmp_calls[0].first == ".m4a");
        assert(buf44 == sentinel_in && worker.unknown_48 == 6u);
        assert(buf3c == sentinel_out && worker.unknown_40 == 99u);
    }

    // 6. Default fallback into decode_ogg_vorbis_buffer with null wait_for_single_object (single cycle).
    {
        DecodeWorkerThread worker{};
        worker.request_event = 14u;
        worker.idle_event = 24u;
        worker.stop = 0u;
        std::string unused_heap;
        assign_dispatch_path(worker, "fail.ogg", false, unused_heap);
        std::uint8_t in_bytes[4]{};
        float stale_out[2]{};
        void* buf3c = stale_out;
        void* buf44 = in_bytes;
        worker.unknown_3c = 0xdeadbeefu;
        worker.unknown_40 = 123u;
        worker.unknown_44 = 0xcafebabeu;
        worker.unknown_48 = 4u;

        DispatchTestEnv env{};
        env.worker = &worker;
        env.buffer_3c = &buf3c;
        env.buffer_44 = &buf44;

        DecodeWorkerDispatchHooks hooks{};
        hooks.buffer_3c = &buf3c;
        hooks.buffer_44 = &buf44;
        hooks.set_event = &spy_dispatch_set_event;
        hooks.delete_array = &spy_dispatch_delete_array;
        // ogg_hooks.open_callbacks == nullptr -> decode_ogg_vorbis_buffer returns false.
        hooks.user_data = &env;

        assert(decode_worker_dispatch(&worker, hooks) == 0u);
        assert(env.deleted_blocks == std::vector<void*>({in_bytes, stale_out}));
        assert(buf44 == nullptr && worker.unknown_44 == 0u && worker.unknown_48 == 0u);
        assert(buf3c == nullptr && worker.unknown_3c == 0u && worker.unknown_40 == 0u);
        assert(env.events == std::vector<std::string>({"delete", "delete", "set:24"}));
    }
}

void test_page_header_stream_id_le32() {
    assert(page_header_stream_id_le32(nullptr) == 0u);
    {
        OggPageHeaderView empty{};
        assert(page_header_stream_id_le32(&empty) == 0u);
    }

    auto check_case = [](std::uint32_t value, unsigned alignment, unsigned salt) {
        std::uint8_t data[80]{};
        std::uint8_t before[80]{};
        for (unsigned i = 0u; i < 80u; ++i) {
            data[i] = static_cast<std::uint8_t>(i * 37u + salt);
        }
        std::uint8_t* const header = data + alignment;
        for (unsigned i = 0u; i < 4u; ++i) {
            header[14u + i] = static_cast<std::uint8_t>(value >> (8u * i));
        }
        std::memcpy(before, data, sizeof(data));

        struct Fixture {
            OggPageHeaderView view{};
            std::uint32_t untouched[7]{};
        } fixture{};
        fixture.view.header = header;
        for (unsigned i = 0u; i < 7u; ++i) {
            fixture.untouched[i] = 0x12345678u + i + salt;
        }

        const std::uint32_t actual = page_header_stream_id_le32(&fixture.view);
        assert(actual == value);
        assert(fixture.view.header == header);
        for (unsigned i = 0u; i < 7u; ++i) {
            assert(fixture.untouched[i] == 0x12345678u + i + salt);
        }
        assert(std::memcmp(data, before, sizeof(data)) == 0);
    };

    const std::uint32_t edges[] = {
        0u,
        1u,
        0xffffffffu,
        0x80000000u,
        0x7fffffffu,
        0x12345678u,
        0x80ff01feu,
        0xff000000u,
        0x000000ffu,
    };
    for (unsigned a = 0u; a < 8u; ++a) {
        for (unsigned i = 0u; i < sizeof(edges) / sizeof(edges[0]); ++i) {
            check_case(edges[i], a, i);
        }
        for (unsigned pos = 0u; pos < 4u; ++pos) {
            const std::uint32_t shift = pos * 8u;
            for (unsigned b = 0u; b < 256u; ++b) {
                check_case(static_cast<std::uint32_t>(b) << shift, a, b);
                check_case((0xffffffffu & ~(0xffu << shift)) |
                               (static_cast<std::uint32_t>(b) << shift),
                           a,
                           b);
            }
        }
    }

    std::uint32_t state = 0x87654321u;
    for (unsigned i = 0u; i < 4096u; ++i) {
        state = state * 1664525u + 1013904223u;
        check_case(state, i % 8u, i);
    }
}

void test_flac_channel_zero() {
    auto float_bits = [](float f) {
        std::uint32_t bits = 0u;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    };

    // Scale constant at VA 0xa06428 is exact binary32 0x38000000 (1.0f / 32768.0f).
    assert(float_bits(kFlacPcmScale) == 0x38000000u);

    // Zero or single trailing byte produces 0 samples without dereferencing input/output.
    assert(flac_channel_zero(nullptr, 0u, nullptr) == 0u);
    assert(flac_channel_zero(nullptr, 1u, nullptr) == 0u);

    // Exhaustive check of all 65,536 signed 16-bit sample values with channel-1 canaries.
    std::vector<std::int16_t> interleaved(65536u * 2u);
    for (std::uint32_t i = 0u; i < 65536u; ++i) {
        interleaved[i * 2u] = static_cast<std::int16_t>(static_cast<std::int32_t>(i) - 32768);
        interleaved[i * 2u + 1u] = static_cast<std::int16_t>(0x5555 ^ static_cast<std::int16_t>(i));
    }
    std::vector<float> out(65536u + 2u, -999.0f);
    const std::uint32_t produced_all = flac_channel_zero(
        interleaved.data(), static_cast<std::uint32_t>(interleaved.size() * 2u), out.data() + 1u);
    assert(produced_all == 65536u);
    assert(out[0] == -999.0f && out[65537u] == -999.0f);
    assert(float_bits(out[1u]) == 0xbf800000u);           // -32768 -> -1.0f
    assert(float_bits(out[1u + 32768u]) == 0x00000000u);  // 0 -> +0.0f
    for (std::uint32_t i = 0u; i < 65536u; ++i) {
        const auto s = static_cast<std::int16_t>(static_cast<std::int32_t>(i) - 32768);
        const float expected = static_cast<float>(s) * kFlacPcmScale;
        assert(float_bits(out[1u + i]) == float_bits(expected));
    }

    // All byte lengths 0..4096 (including odd byte lengths and odd word counts).
    std::int16_t scratch[2048]{};
    for (std::size_t i = 0u; i < 2048u; ++i) {
        scratch[i] = static_cast<std::int16_t>((static_cast<std::int32_t>(i) * 131 - 16384));
    }
    std::vector<float> block_out(1028u);
    for (std::uint32_t bytes = 0u; bytes <= 4096u; ++bytes) {
        std::fill(block_out.begin(), block_out.end(), 123.5f);
        const std::uint32_t produced = flac_channel_zero(scratch, bytes, block_out.data() + 2u);
        const std::uint32_t words = bytes >> 1u;
        const std::uint32_t expected_count = (words == 0u) ? 0u : (1u + ((words - 1u) >> 1u));
        assert(produced == expected_count);
        assert(block_out[0] == 123.5f && block_out[1] == 123.5f);
        assert(block_out[2u + produced] == 123.5f && block_out[3u + produced] == 123.5f);
        for (std::uint32_t k = 0u; k < produced; ++k) {
            const float expected = static_cast<float>(scratch[k * 2u]) * kFlacPcmScale;
            assert(float_bits(block_out[2u + k]) == float_bits(expected));
        }
    }
}

} // namespace

int main() {
    test_worker_thread_deleting_destructor();
    test_construct_decode_worker();
    test_cleanup_decode_worker();
    test_decoder_lifecycle_and_methods();
    test_update_name_state();
    test_audio_unavailable_callback();
    test_audio_memory_seek_and_read();
    test_audio_backend_reset();
    test_audio_stream_commit_and_query_position();
    test_audio_stream_read_exact_and_shift_byte();
    test_audio_stream_append_buffer();
    test_metadata_state_init_and_clear_decoder_metadata();
    test_audio_stereo_callback_bridge();
    test_audio_resample_output_count();
    test_audio_buffer_adjust_and_advance_position();
    test_audio_buffer_read_range_and_exact_callback();
    test_audio_input_read_dispatch();
    test_audio_input_read_loop();
    test_audio_bitstream_read16();
    test_audio_frame_header_plausible();
    test_audio_frame_headers_compatible();
    test_audio_frame_reuse_buffered();
    test_audio_unity_arrays_initialize();
    test_audio_index_compact_even();
    test_audio_resample_phase_at_count();
    test_buffer_pack_high_three_bytes();
    test_audio_flag_selected_product();
    test_audio_decoder_reset_buffers_state_and_close();
    test_audio_buffer_cache_dispose_rebalance_and_reset();
    test_audio_buffered_backend_initialize_and_callback_select();
    test_audio_storage_resize();
    test_audio_record32_lifecycle();
    test_audio_record36_lifecycle();
    test_audio_decoder_reset_stream();
    test_audio_buffer_append_and_commit_consumed();
    test_audio_sample_rate_index_and_configuration_select();
    test_audio_callback_table_validate_and_init();
    test_audio_synthesis_window_and_coefficient_rows();
    test_decode_request_prepare();
    test_decode_mp3_buffer();
    test_decode_ogg_vorbis_buffer();
    test_decode_worker_dispatch();
    test_page_header_stream_id_le32();
    test_flac_channel_zero();
    std::printf("PASS: test-decode-worker\n");
    return 0;
}
