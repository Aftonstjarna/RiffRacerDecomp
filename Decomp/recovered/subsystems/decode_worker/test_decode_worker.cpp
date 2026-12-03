#include "decode_worker.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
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

} // namespace

int main() {
    test_worker_thread_deleting_destructor();
    test_decoder_lifecycle_and_methods();
    std::printf("PASS: test-decode-worker\n");
    return 0;
}
