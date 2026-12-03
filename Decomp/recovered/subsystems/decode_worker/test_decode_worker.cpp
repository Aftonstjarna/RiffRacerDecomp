#include "decode_worker.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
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
    std::printf("PASS: test-decode-worker\n");
    return 0;
}
