#include "vfs.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace rr::recovered::vfs;

struct EventLog {
    struct Entry {
        std::string kind;
        std::uintptr_t arg1 = 0;
        std::uintptr_t arg2 = 0;
    };
    std::vector<Entry> events;
    VfsRecord* mutate_record = nullptr;
    VfsRecordStorage* mutate_storage = nullptr;
    bool set_inflate_init_on_buffer_free = false;
    bool mutate_stream_on_window_free = false;
    ZFreeFn alt_zfree = nullptr;
    void* alt_opaque = nullptr;
    InflateState* alt_state = nullptr;
};

void recording_zfree(void* opaque, void* address) {
    auto* log = static_cast<EventLog*>(opaque);
    log->events.push_back({"zfree", reinterpret_cast<std::uintptr_t>(opaque),
                          reinterpret_cast<std::uintptr_t>(address)});
    if (log->mutate_stream_on_window_free && log->mutate_storage != nullptr) {
        log->mutate_stream_on_window_free = false;
        log->mutate_storage->stream.zfree = log->alt_zfree;
        log->mutate_storage->stream.opaque = log->alt_opaque;
        log->mutate_storage->stream.state = log->alt_state;
    }
}

void alt_recording_zfree(void* opaque, void* address) {
    auto* log = static_cast<EventLog*>(opaque);
    log->events.push_back({"alt_zfree", reinterpret_cast<std::uintptr_t>(opaque),
                          reinterpret_cast<std::uintptr_t>(address)});
}

std::int32_t recording_close(std::uint32_t handle, void* user_data) {
    auto* log = static_cast<EventLog*>(user_data);
    log->events.push_back({"close", handle, 0});
    return 1;
}

void recording_free(void* block, void* user_data) {
    auto* log = static_cast<EventLog*>(user_data);
    log->events.push_back({"free", reinterpret_cast<std::uintptr_t>(block), 0});
    if (log->set_inflate_init_on_buffer_free && log->mutate_storage != nullptr &&
        block == log->mutate_storage->buffer) {
        assert(log->mutate_storage->buffer != nullptr);
        log->mutate_storage->inflate_initialized = 1u;
    }
}

void test_inflate_end_errors_and_reload() {
    assert(inflate_end(nullptr) == kZStreamError);

    ZStream stream{};
    assert(inflate_end(&stream) == kZStreamError);

    InflateState state{};
    stream.state = &state;
    assert(inflate_end(&stream) == kZStreamError);

    EventLog log{};
    EventLog alt_log{};
    InflateState alt_state{};
    int dummy_window = 7;
    state.window = &dummy_window;
    stream.zfree = &recording_zfree;
    stream.opaque = &log;

    log.mutate_stream_on_window_free = true;
    log.mutate_storage = nullptr;

    VfsRecordStorage storage{};
    storage.stream = stream;
    log.mutate_storage = &storage;
    log.alt_zfree = &alt_recording_zfree;
    log.alt_opaque = &alt_log;
    log.alt_state = &alt_state;

    assert(inflate_end(&storage.stream) == kZStreamOk);
    assert(storage.stream.state == nullptr);
    assert(log.events.size() == 1);
    assert(log.events[0].kind == "zfree");
    assert(log.events[0].arg2 == reinterpret_cast<std::uintptr_t>(&dummy_window));
    assert(alt_log.events.size() == 1);
    assert(alt_log.events[0].kind == "alt_zfree");
    assert(alt_log.events[0].arg2 == reinterpret_cast<std::uintptr_t>(&alt_state));
}

void test_release_storage_null_and_flag_reload() {
    EventLog log{};
    VfsHooks hooks{&recording_close, &recording_free, nullptr, &log};
    assert(release_storage(nullptr, hooks) == kVfsNullError);

    VfsRecord rec{};
    assert(release_storage(&rec, hooks) == kVfsNullError);

    int buf_tag = 1;
    InflateState state{};
    VfsRecordStorage storage{};
    storage.buffer = &buf_tag;
    storage.inflate_initialized = 0;
    storage.stream.state = &state;
    storage.stream.zfree = &recording_zfree;
    storage.stream.opaque = &log;
    rec.storage = &storage;

    log.set_inflate_init_on_buffer_free = true;
    log.mutate_storage = &storage;

    assert(release_storage(&rec, hooks) == kVfsOk);
    assert(rec.storage == nullptr);
    assert(storage.buffer == nullptr);
    assert(storage.inflate_initialized == 0u);
    assert(storage.stream.state == nullptr);

    assert(log.events.size() == 3);
    assert(log.events[0].kind == "free" &&
           log.events[0].arg1 == reinterpret_cast<std::uintptr_t>(&buf_tag));
    assert(log.events[1].kind == "zfree" &&
           log.events[1].arg2 == reinterpret_cast<std::uintptr_t>(&state));
    assert(log.events[2].kind == "free" &&
           log.events[2].arg1 == reinterpret_cast<std::uintptr_t>(&storage));
}

void test_dispose_record_end_to_end() {
    EventLog log{};
    VfsHooks hooks{&recording_close, &recording_free, nullptr, &log};
    assert(dispose_record(nullptr, hooks) == kVfsNullError);

    int buf_compressed = 11;
    int buf_window = 22;
    int buf_6c = 33;
    int buf_70 = 44;

    InflateState state{};
    state.window = &buf_window;

    VfsRecordStorage storage{};
    storage.buffer = &buf_compressed;
    storage.inflate_initialized = 1u;
    storage.stream.state = &state;
    storage.stream.zfree = &recording_zfree;
    storage.stream.opaque = &log;

    VfsRecordInner inner{};
    inner.file_handle = 0x101u;
    inner.secondary_handle = 0x202u;
    inner.buffer_6c = &buf_6c;
    inner.buffer_70 = &buf_70;

    VfsRecord rec{};
    rec.inner = &inner;
    rec.storage = &storage;

    assert(dispose_record(&rec, hooks) == kVfsOk);
    assert(rec.storage == nullptr);
    assert(log.events.size() == 10);

    // 1..4: release_storage(buffer, window, state, storage)
    assert(log.events[0].kind == "free" &&
           log.events[0].arg1 == reinterpret_cast<std::uintptr_t>(&buf_compressed));
    assert(log.events[1].kind == "zfree" &&
           log.events[1].arg2 == reinterpret_cast<std::uintptr_t>(&buf_window));
    assert(log.events[2].kind == "zfree" &&
           log.events[2].arg2 == reinterpret_cast<std::uintptr_t>(&state));
    assert(log.events[3].kind == "free" &&
           log.events[3].arg1 == reinterpret_cast<std::uintptr_t>(&storage));
    // 5..6: CloseHandle(secondary), CloseHandle(file)
    assert(log.events[4].kind == "close" && log.events[4].arg1 == 0x202u);
    assert(log.events[5].kind == "close" && log.events[5].arg1 == 0x101u);
    // 7..10: free(buffer_6c), free(buffer_70), free(inner), free(record)
    assert(log.events[6].kind == "free" &&
           log.events[6].arg1 == reinterpret_cast<std::uintptr_t>(&buf_6c));
    assert(log.events[7].kind == "free" &&
           log.events[7].arg1 == reinterpret_cast<std::uintptr_t>(&buf_70));
    assert(log.events[8].kind == "free" &&
           log.events[8].arg1 == reinterpret_cast<std::uintptr_t>(&inner));
    assert(log.events[9].kind == "free" &&
           log.events[9].arg1 == reinterpret_cast<std::uintptr_t>(&rec));

    // Also verify without optional storage.
    log.events.clear();
    assert(dispose_record(&rec, hooks) == kVfsOk);
    assert(log.events.size() == 6);
    assert(log.events[0].kind == "close" && log.events[0].arg1 == 0x202u);
    assert(log.events[1].kind == "close" && log.events[1].arg1 == 0x101u);
    assert(log.events[5].kind == "free" &&
           log.events[5].arg1 == reinterpret_cast<std::uintptr_t>(&rec));
}

} // namespace

int main() {
    test_inflate_end_errors_and_reload();
    test_release_storage_null_and_flag_reload();
    test_dispose_record_end_to_end();
    std::printf("PASS: test-vfs\n");
    return 0;
}
