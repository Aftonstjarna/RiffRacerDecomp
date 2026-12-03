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

struct DirRecordEnv {
    int override_calls = 0;
    WideStringStorage* last_dst = nullptr;
    WideStringStorage* last_src = nullptr;
};

WideStringStorage* recording_wide_move(WideStringStorage* dst,
                                         WideStringStorage* src,
                                         void* user_data) {
    auto* env = static_cast<DirRecordEnv*>(user_data);
    ++env->override_calls;
    env->last_dst = dst;
    env->last_src = src;
    return wide_move_construct(dst, src);
}

void test_directory_record_construct() {
    // 1. Null guards.
    VfsDirectoryRecord rec{};
    std::uint32_t idx = 0xffffffffu;
    WideStringStorage src{};
    assert(construct_directory_record(nullptr, &idx, &src) == nullptr);
    assert(construct_directory_record(&rec, nullptr, &src) == nullptr);
    assert(construct_directory_record(&rec, &idx, nullptr) == nullptr);

    // 2. Inline UTF-16 move (length = 4, capacity = 7).
    src = WideStringStorage{};
    src.length = 4u;
    src.capacity = 7u;
    src.storage.inline_chars[0] = u's';
    src.storage.inline_chars[1] = u'o';
    src.storage.inline_chars[2] = u'n';
    src.storage.inline_chars[3] = u'g';
    src.storage.inline_chars[4] = u'\0';

    assert(construct_directory_record(&rec, &idx, &src) == &rec);
    assert(rec.index == 0xffffffffu);
    assert(rec.path.length == 4u);
    assert(rec.path.capacity == 7u);
    assert(rec.path.storage.inline_chars[0] == u's');
    assert(rec.path.storage.inline_chars[3] == u'g');
    assert(rec.path.storage.inline_chars[4] == u'\0');
    assert(src.length == 0u);
    assert(src.capacity == 7u);
    assert(src.storage.inline_chars[0] == u'\0');

    // 3. Heap transfer (capacity >= 8) transfers pointer and clears source pointer.
    char16_t heap_buf[16] = u"tracks/a.flac";
    src = WideStringStorage{};
    src.capacity = 15u;
    src.length = 13u;
    src.storage.heap_ptr = heap_buf;
    idx = 7u;
    assert(construct_directory_record(&rec, &idx, &src) == &rec);
    assert(rec.index == 7u);
    assert(rec.path.capacity == 15u);
    assert(rec.path.length == 13u);
    assert(rec.path.storage.heap_ptr == heap_buf);
    assert(src.capacity == 7u);
    assert(src.length == 0u);
    assert(src.storage.inline_chars[0] == u'\0');

    // 4. Unsigned length+1 wrapping to 0 skips inline copy without crash.
    src = WideStringStorage{};
    src.capacity = 7u;
    src.length = 0xffffffffu;
    src.storage.inline_chars[0] = u'x';
    idx = 9u;
    assert(construct_directory_record(&rec, &idx, &src) == &rec);
    assert(rec.index == 9u);
    assert(rec.path.length == 0xffffffffu);
    assert(rec.path.storage.inline_chars[0] == u'\0');

    // 5. Hook override path.
    DirRecordEnv env{};
    DirectoryRecordHooks hooks{&recording_wide_move, &env};
    src = WideStringStorage{};
    src.length = 2u;
    src.capacity = 7u;
    src.storage.inline_chars[0] = u'o';
    src.storage.inline_chars[1] = u'k';
    src.storage.inline_chars[2] = u'\0';
    idx = 12u;
    assert(construct_directory_record(&rec, &idx, &src, hooks) == &rec);
    assert(env.override_calls == 1);
    assert(env.last_dst == &rec.path);
    assert(env.last_src == &src);
    assert(rec.index == 12u);
    assert(rec.path.length == 2u);
    assert(rec.path.storage.inline_chars[1] == u'k');
}

struct SaveDisposeEnv {
    struct DeleteEvent {
        void* block = nullptr;
        std::uint32_t primary_vtable = 0;
        std::uint32_t secondary_vtable = 0;
    };
    SaveDevice* device = nullptr;
    std::vector<DeleteEvent> deletes;
    int override_calls = 0;
};

void recording_save_delete(void* block, void* user_data) {
    auto* env = static_cast<SaveDisposeEnv*>(user_data);
    env->deletes.push_back({block, env->device->primary_vtable, env->device->secondary_vtable});
}

void recording_save_destruct_override(SaveDevice* device, void* user_data) {
    auto* env = static_cast<SaveDisposeEnv*>(user_data);
    ++env->override_calls;
    device->primary_vtable = kElSaveDeviceVtable;
}

void test_save_device_dispose() {
    SaveDisposeEnv env{};
    SaveDeviceDisposeHooks hooks{&recording_save_delete, nullptr, &env};

    assert(save_device_dispose(nullptr, 1u, hooks) == nullptr);

    // 1. Both heap strings freed in order (second then first), flags=2 (bit 0 clear) skips self-delete.
    char16_t buf_first[16] = u"first_long_name";
    char16_t buf_second[16] = u"second_long_dir";
    SaveDevice device{};
    env.device = &device;
    device.primary_vtable = 0x11111111u;
    device.secondary_vtable = 0x22222222u;
    device.enabled = 1u;
    device.first.capacity = 16u;
    device.first.length = 15u;
    device.first.storage.heap_ptr = buf_first;
    device.second.capacity = 8u;
    device.second.length = 15u;
    device.second.storage.heap_ptr = buf_second;

    assert(save_device_dispose(&device, 2u, hooks) == &device);
    assert(device.primary_vtable == kElSaveDeviceVtable);
    assert(device.secondary_vtable == kWsSaveDeviceSecondaryVtable);
    assert(device.first.capacity == 7u && device.first.length == 0u &&
           device.first.storage.inline_chars[0] == u'\0');
    assert(device.second.capacity == 7u && device.second.length == 0u &&
           device.second.storage.inline_chars[0] == u'\0');
    assert(env.deletes.size() == 2);
    assert(env.deletes[0].block == buf_second);
    assert(env.deletes[0].primary_vtable == kWsSaveDevicePrimaryVtable);
    assert(env.deletes[0].secondary_vtable == kWsSaveDeviceSecondaryVtable);
    assert(env.deletes[1].block == buf_first);
    assert(env.deletes[1].primary_vtable == kWsSaveDevicePrimaryVtable);

    // 2. Inline strings (capacity < 8) skip string deletes, flags=3 (bit 0 set) deletes device last.
    env.deletes.clear();
    device.first.capacity = 7u;
    device.first.length = 3u;
    device.first.storage.inline_chars[0] = u'a';
    device.second.capacity = 0u;
    device.second.length = 2u;
    device.second.storage.inline_chars[0] = u'b';

    assert(save_device_dispose(&device, 3u, hooks) == &device);
    assert(env.deletes.size() == 1);
    assert(env.deletes[0].block == &device);
    assert(env.deletes[0].primary_vtable == kElSaveDeviceVtable);
    assert(device.first.capacity == 7u && device.first.length == 0u &&
           device.first.storage.inline_chars[0] == u'\0');
    assert(device.second.capacity == 7u && device.second.length == 0u &&
           device.second.storage.inline_chars[0] == u'\0');

    // 3. Destructor override hook.
    env.deletes.clear();
    SaveDeviceDisposeHooks override_hooks{&recording_save_delete, &recording_save_destruct_override, &env};
    device.primary_vtable = 0x33333333u;
    assert(save_device_dispose(&device, 1u, override_hooks) == &device);
    assert(env.override_calls == 1);
    assert(env.deletes.size() == 1);
    assert(env.deletes[0].block == &device);
    assert(env.deletes[0].primary_vtable == kElSaveDeviceVtable);
}

struct SaveIoEnv {
    std::vector<std::string> calls;
    SaveDevice* device = nullptr;
    void* stream_after_seek = nullptr;
    void* stream_after_read = nullptr;
    std::int32_t seek_result = 0;
    std::uint32_t read_result = 0;
    std::int32_t error_result = 0;
    std::uint32_t write_result = 0;
    std::int32_t seen_offset = -1;
    std::int32_t seen_origin = -1;
    void* seen_seek_stream = nullptr;
    void* seen_read_stream = nullptr;
    void* seen_error_stream = nullptr;
    void* seen_write_stream = nullptr;
};

std::int32_t hook_save_seek(void* stream, std::int32_t offset, std::int32_t origin, void* user_data) {
    auto* env = static_cast<SaveIoEnv*>(user_data);
    env->calls.push_back("seek");
    env->seen_seek_stream = stream;
    env->seen_offset = offset;
    env->seen_origin = origin;
    if (env->stream_after_seek != nullptr && env->device != nullptr) {
        env->device->stream = env->stream_after_seek;
    }
    return env->seek_result;
}

std::uint32_t hook_save_read(void* buffer,
                             std::uint32_t element_size,
                             std::uint32_t element_count,
                             void* stream,
                             void* user_data) {
    auto* env = static_cast<SaveIoEnv*>(user_data);
    env->calls.push_back("read");
    env->seen_read_stream = stream;
    assert(element_size == 1u);
    auto* out = static_cast<std::uint8_t*>(buffer);
    for (std::uint32_t i = 0; i < env->read_result && i < element_count; ++i) {
        out[i] = static_cast<std::uint8_t>(0x40u + i);
    }
    if (env->stream_after_read != nullptr && env->device != nullptr) {
        env->device->stream = env->stream_after_read;
    }
    return env->read_result;
}

std::int32_t hook_save_error(void* stream, void* user_data) {
    auto* env = static_cast<SaveIoEnv*>(user_data);
    env->calls.push_back("error");
    env->seen_error_stream = stream;
    return env->error_result;
}

std::uint32_t hook_save_write(const void*,
                              std::uint32_t element_size,
                              std::uint32_t element_count,
                              void* stream,
                              void* user_data) {
    auto* env = static_cast<SaveIoEnv*>(user_data);
    env->calls.push_back("write");
    env->seen_write_stream = stream;
    assert(element_size == 1u);
    (void)element_count;
    return env->write_result;
}

void test_save_device_read_and_write() {
    SaveIoEnv env{};
    SaveDeviceIoHooks hooks{
        &hook_save_seek, &hook_save_read, &hook_save_error, &hook_save_write, &env};

    std::uint8_t buf[8]{};
    std::uint32_t bytes_read = 0xdeadbeefu;

    // 1. Null device / null stream zero *bytes_read and return false.
    assert(!save_device_read(nullptr, 0, buf, 8u, &bytes_read, hooks));
    assert(bytes_read == 0u);
    assert(!save_device_write(nullptr, 0, buf, 8u, hooks));

    SaveDevice device{};
    env.device = &device;
    bytes_read = 99u;
    assert(!save_device_read(&device, 16, buf, 8u, &bytes_read, hooks));
    assert(bytes_read == 0u);
    assert(!save_device_write(&device, 16, buf, 8u, hooks));
    assert(env.calls.empty());

    int stream_a = 1;
    int stream_b = 2;
    int stream_c = 3;

    // 2. Seek failure zeroes *bytes_read and aborts read/write.
    device.stream = &stream_a;
    env.seek_result = -1;
    bytes_read = 77u;
    assert(!save_device_read(&device, 32, buf, 8u, &bytes_read, hooks));
    assert(bytes_read == 0u);
    assert(env.calls == (std::vector<std::string>{"seek"}));
    assert(env.seen_offset == 32 && env.seen_origin == 0);

    env.calls.clear();
    assert(!save_device_write(&device, 64, buf, 8u, hooks));
    assert(env.calls == (std::vector<std::string>{"seek"}));
    assert(env.seen_offset == 64 && env.seen_origin == 0);

    // 3. Short EOF read with ferror == 0 returns true and reloads stream across callbacks.
    env = SaveIoEnv{};
    env.device = &device;
    device.stream = &stream_a;
    env.stream_after_seek = &stream_b;
    env.stream_after_read = &stream_c;
    env.read_result = 3u;
    env.error_result = 0;
    assert(save_device_read(&device, 12, buf, 8u, &bytes_read, hooks));
    assert(bytes_read == 3u);
    assert(buf[0] == 0x40u && buf[2] == 0x42u);
    assert(env.calls == (std::vector<std::string>{"seek", "read", "error"}));
    assert(env.seen_seek_stream == &stream_a);
    assert(env.seen_read_stream == &stream_b);
    assert(env.seen_error_stream == &stream_c);

    // 4. Read with ferror != 0 returns false while still reporting bytes_read.
    env = SaveIoEnv{};
    env.device = &device;
    device.stream = &stream_a;
    env.read_result = 8u;
    env.error_result = 1;
    assert(!save_device_read(&device, 0, buf, 8u, &bytes_read, hooks));
    assert(bytes_read == 8u);

    // 5. Write returns true only when fwrite matches byte_count, reloading stream after seek.
    env = SaveIoEnv{};
    env.device = &device;
    device.stream = &stream_a;
    env.stream_after_seek = &stream_b;
    env.write_result = 8u;
    assert(save_device_write(&device, 4, buf, 8u, hooks));
    assert(env.calls == (std::vector<std::string>{"seek", "write"}));
    assert(env.seen_seek_stream == &stream_a);
    assert(env.seen_write_stream == &stream_b);

    env.calls.clear();
    env.write_result = 7u;
    assert(!save_device_write(&device, 4, buf, 8u, hooks));
    assert(env.calls == (std::vector<std::string>{"seek", "write"}));

    env.calls.clear();
    env.write_result = 0u;
    assert(save_device_write(&device, 0, buf, 0u, hooks));
}

} // namespace

int main() {
    test_inflate_end_errors_and_reload();
    test_release_storage_null_and_flag_reload();
    test_dispose_record_end_to_end();
    test_directory_record_construct();
    test_save_device_dispose();
    test_save_device_read_and_write();
    std::printf("PASS: test-vfs\n");
    return 0;
}
