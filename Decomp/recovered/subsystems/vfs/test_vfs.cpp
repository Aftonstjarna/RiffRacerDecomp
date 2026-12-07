#include "vfs.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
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

struct SaveConstructEnv {
    std::vector<SaveDevice*> published;
};

void record_publish_save_device(SaveDevice* device, void* user_data) {
    auto* env = static_cast<SaveConstructEnv*>(user_data);
    env->published.push_back(device);
}

void test_save_device_construct() {
    assert(save_device_construct(nullptr) == nullptr);

    SaveDevice* active = nullptr;
    SaveConstructEnv env{};
    SaveDeviceConstructHooks hooks{&active, &record_publish_save_device, &env};

    const std::uint8_t patterns[] = {0x00u, 0xaau, 0xffu};
    SaveDevice prev{};
    for (std::uint8_t fill : patterns) {
        SaveDevice device{};
        auto* raw = reinterpret_cast<std::uint8_t*>(&device);
        for (std::size_t i = 0u; i < sizeof(device); ++i) {
            raw[i] = fill;
        }
        SaveDevice original_snapshot{};
        std::memcpy(reinterpret_cast<std::uint8_t*>(&original_snapshot), raw, sizeof(device));

        assert(save_device_construct(&device, hooks) == &device);
        assert(device.enabled == 1u);
        assert(device.primary_vtable == kWsSaveDevicePrimaryVtable);
        assert(device.secondary_vtable == kWsSaveDeviceSecondaryVtable);
        assert(device.mode == 0u);
        assert(device.stream == nullptr);
        assert(device.first.capacity == 7u && device.first.length == 0u &&
               device.first.storage.inline_chars[0] == u'\0');
        assert(device.second.capacity == 7u && device.second.length == 0u &&
               device.second.storage.inline_chars[0] == u'\0');
        // Untouched padding and inline tail chars remain preserved.
        assert(std::memcmp(device.reserved_05, original_snapshot.reserved_05,
                           sizeof(device.reserved_05)) == 0);
        assert(std::memcmp(&device.first.storage.inline_chars[1],
                           &original_snapshot.first.storage.inline_chars[1],
                           7u * sizeof(char16_t)) == 0);
        assert(std::memcmp(&device.second.storage.inline_chars[1],
                           &original_snapshot.second.storage.inline_chars[1],
                           7u * sizeof(char16_t)) == 0);
        assert(active == &device);

        // Overwrite active with a second device construction.
        assert(save_device_construct(&prev, hooks) == &prev);
        assert(active == &prev);
    }
    assert(env.published.size() == 6u);
}

struct SaveCloseEnv {
    SaveDevice* device = nullptr;
    void* expected_stream = nullptr;
    int calls = 0;
    std::int32_t close_return = 0;
    bool mutate = false;
    bool order_ok = true;
};

std::int32_t hook_save_close(void* stream, void* user_data) {
    auto* env = static_cast<SaveCloseEnv*>(user_data);
    ++env->calls;
    if (stream != env->expected_stream || env->device->mode != 0u ||
        env->device->stream != env->expected_stream) {
        env->order_ok = false;
    }
    if (env->mutate) {
        env->device->mode = 0x12345678u;
        env->device->stream = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x87654320u));
    }
    return env->close_return;
}

void test_save_device_close() {
    SaveCloseEnv env{};
    SaveDeviceCloseHooks hooks{&hook_save_close, &env};

    assert(!save_device_close(nullptr, hooks));

    // Null stream leaves mode and other fields untouched without calling close.
    SaveDevice device{};
    device.mode = 0xdeadbeefu;
    device.stream = nullptr;
    assert(save_device_close(&device, hooks));
    assert(device.mode == 0xdeadbeefu);
    assert(device.stream == nullptr);
    assert(env.calls == 0);

    // Non-null stream clears mode before close, ignores any return code, and clears stream after.
    int dummy_stream = 42;
    const std::int32_t close_returns[] = {
        0, -1, 1, std::numeric_limits<std::int32_t>::max(),
        std::numeric_limits<std::int32_t>::min()};
    for (std::int32_t ret : close_returns) {
        for (int mutate = 0; mutate < 2; ++mutate) {
            env = SaveCloseEnv{};
            env.device = &device;
            env.expected_stream = &dummy_stream;
            env.close_return = ret;
            env.mutate = (mutate != 0);

            device.mode = 3u;
            device.stream = &dummy_stream;
            assert(save_device_close(&device, hooks));
            assert(env.calls == 1);
            assert(env.order_ok);
            assert(device.stream == nullptr);
            assert(device.mode == (env.mutate ? 0x12345678u : 0u));

            // Repeated close is a no-op.
            assert(save_device_close(&device, hooks));
            assert(env.calls == 1);
        }
    }
}

struct SaveSizeEnv {
    SaveDevice* device = nullptr;
    SaveDeviceSizeHooks* hooks_ptr = nullptr;
    std::vector<std::string> calls;
    std::vector<void*> seen_streams;
    std::int32_t initial_pos = 0;
    std::int32_t end_pos = 0;
    std::int32_t seek_end_result = 0;
    std::int32_t seek_restore_result = 0;
    std::int32_t last_restore_offset = -1;
    int tells = 0;
    int seeks = 0;
    bool mutate_stream = false;
    void* alt_streams[4]{};
    bool swap_hooks_on_first_tell = false;
    SaveTellFn alt_tell = nullptr;
    SaveSeekFn alt_seek = nullptr;
    bool alt_seek_called = false;
};

std::int32_t hook_size_tell(void* stream, void* user_data) {
    auto* env = static_cast<SaveSizeEnv*>(user_data);
    const std::size_t idx = env->calls.size();
    env->calls.push_back("tell");
    env->seen_streams.push_back(stream);
    const std::int32_t result = (env->tells++ == 0) ? env->initial_pos : env->end_pos;
    if (env->mutate_stream && idx < 3u) {
        env->device->stream = env->alt_streams[idx + 1u];
    }
    if (env->swap_hooks_on_first_tell && env->tells == 1 && env->hooks_ptr != nullptr) {
        env->hooks_ptr->tell = env->alt_tell;
        env->hooks_ptr->seek = env->alt_seek;
    }
    return result;
}

std::int32_t hook_size_alt_tell(void*, void*) {
    assert(false && "ftell should have been cached once");
    return -1;
}

std::int32_t hook_size_seek(void* stream,
                            std::int32_t offset,
                            std::int32_t origin,
                            void* user_data) {
    auto* env = static_cast<SaveSizeEnv*>(user_data);
    const std::size_t idx = env->calls.size();
    env->calls.push_back("seek");
    env->seen_streams.push_back(stream);
    const bool is_restore = (env->seeks++ != 0);
    if (!is_restore) {
        assert(offset == 0 && origin == 2);
    } else {
        assert(origin == 0);
        env->last_restore_offset = offset;
    }
    if (env->mutate_stream && idx < 3u) {
        env->device->stream = env->alt_streams[idx + 1u];
    }
    return is_restore ? env->seek_restore_result : env->seek_end_result;
}

std::int32_t hook_size_alt_seek(void* stream,
                                std::int32_t offset,
                                std::int32_t origin,
                                void* user_data) {
    auto* env = static_cast<SaveSizeEnv*>(user_data);
    env->alt_seek_called = true;
    return hook_size_seek(stream, offset, origin, user_data);
}

void test_save_device_size() {
    SaveSizeEnv env{};
    SaveDeviceSizeHooks hooks{&hook_size_seek, &hook_size_tell, &env};

    assert(save_device_size(nullptr, hooks) == 0);

    SaveDevice device{};
    device.mode = 5u;
    assert(save_device_size(&device, hooks) == 0);
    assert(env.calls.empty());

    int s0 = 1, s1 = 2, s2 = 3, s3 = 4;
    const std::int32_t positions[] = {
        0, 1, -1, 4096, std::numeric_limits<std::int32_t>::max(),
        std::numeric_limits<std::int32_t>::min()};
    for (std::int32_t pos : positions) {
        for (std::int32_t end : positions) {
            env = SaveSizeEnv{};
            env.device = &device;
            env.initial_pos = pos;
            env.end_pos = end;
            device.stream = &s0;
            const SaveDevice before = device;
            assert(save_device_size(&device, hooks) == end);
            assert(env.calls == (std::vector<std::string>{"tell", "seek", "tell", "seek"}));
            assert(env.last_restore_offset == pos);
            assert(std::memcmp(&device, &before, sizeof(device)) == 0);
        }
    }

    // Seek-to-end failure short-circuits after 2 calls.
    env = SaveSizeEnv{};
    env.device = &device;
    env.end_pos = 1234;
    env.seek_end_result = -1;
    device.stream = &s0;
    assert(save_device_size(&device, hooks) == 0);
    assert(env.calls == (std::vector<std::string>{"tell", "seek"}));

    // Seek-restore failure returns 0 after 4 calls.
    env = SaveSizeEnv{};
    env.device = &device;
    env.initial_pos = 77;
    env.end_pos = 1234;
    env.seek_restore_result = -1;
    device.stream = &s0;
    assert(save_device_size(&device, hooks) == 0);
    assert(env.calls == (std::vector<std::string>{"tell", "seek", "tell", "seek"}));

    // Stream reload and cached tell vs reloaded seek.
    env = SaveSizeEnv{};
    env.device = &device;
    env.hooks_ptr = &hooks;
    env.initial_pos = 16;
    env.end_pos = 2048;
    env.mutate_stream = true;
    env.alt_streams[0] = &s0;
    env.alt_streams[1] = &s1;
    env.alt_streams[2] = &s2;
    env.alt_streams[3] = &s3;
    env.swap_hooks_on_first_tell = true;
    env.alt_tell = &hook_size_alt_tell;
    env.alt_seek = &hook_size_alt_seek;
    device.stream = &s0;
    assert(save_device_size(&device, hooks) == 2048);
    assert(env.alt_seek_called);
    assert(env.seen_streams == (std::vector<void*>{&s0, &s1, &s2, &s3}));
}

void test_archive_component_lookup() {
    ArchiveEntry root{};
    root.first_child = kArchiveInvalidEntryIndex;
    ArchiveIndex empty_index{};
    assert(archive_component_lookup(nullptr, "a", &root) == nullptr);
    assert(archive_component_lookup(&empty_index, nullptr, &root) == nullptr);
    assert(archive_component_lookup(&empty_index, "a", nullptr) == nullptr);
    assert(archive_component_lookup(&empty_index, "a", &root) == nullptr);

    // Exercise all 4 18-bit name offset banks: 0x00000, 0x10000, 0x20000, 0x30000.
    std::vector<char> names(0x30020u, '\0');
    std::memcpy(&names[0x00005u], "alpha", 6u);
    std::memcpy(&names[0x10002u], "beta", 5u);
    std::memcpy(&names[0x20008u], "gamma", 6u);
    std::memcpy(&names[0x30001u], "Alpha", 6u);
    std::memcpy(&names[0x00020u], "", 1u);
    std::memcpy(&names[0x00030u], "dup", 4u);

    ArchiveEntry entries[6]{};
    entries[0] = {5u, 1u, kArchiveInvalidEntryIndex, 0x0001u};   // bank 0: "alpha"
    entries[1] = {2u, 2u, kArchiveInvalidEntryIndex, 0x4002u};   // bank 1: "beta"
    entries[2] = {8u, 3u, kArchiveInvalidEntryIndex, 0x8003u};   // bank 2: "gamma"
    entries[3] = {1u, 4u, kArchiveInvalidEntryIndex, 0xc004u};   // bank 3: "Alpha"
    entries[4] = {0x20u, 5u, kArchiveInvalidEntryIndex, 0x0005u}; // ""
    entries[5] = {0x30u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 0x0006u}; // "dup"

    ArchiveIndex index{};
    index.entries = entries;
    index.names = names.data();
    root.first_child = 0u;

    assert(archive_component_lookup(&index, "alpha", &root) == &entries[0]);
    assert(archive_component_lookup(&index, "beta", &root) == &entries[1]);
    assert(archive_component_lookup(&index, "gamma", &root) == &entries[2]);
    assert(archive_component_lookup(&index, "Alpha", &root) == &entries[3]);
    assert(archive_component_lookup(&index, "", &root) == &entries[4]);
    assert(archive_component_lookup(&index, "dup", &root) == &entries[5]);
    assert(archive_component_lookup(&index, "alp", &root) == nullptr);
    assert(archive_component_lookup(&index, "alphas", &root) == nullptr);
    assert(archive_component_lookup(&index, "BETA", &root) == nullptr);
    assert(archive_component_lookup(&index, "missing", &root) == nullptr);
}

struct IndexHookEnv {
    int calls = 0;
};

ArchiveEntry* hook_component_lookup(const ArchiveIndex* index,
                                    const char* component,
                                    const ArchiveEntry* parent,
                                    void* user_data) {
    auto* env = static_cast<IndexHookEnv*>(user_data);
    ++env->calls;
    return archive_component_lookup(index, component, parent);
}

void test_archive_index_lookup() {
    assert(archive_index_lookup(nullptr, "dir") == nullptr);

    std::vector<char> names(0x30020u, '\0');
    const char text[] = "dir\0file\0\0leaf\0dup\0";
    std::memcpy(&names[0], text, sizeof(text));
    std::memcpy(&names[0x30000u], "dir", 4u);
    std::memcpy(&names[0x20004u], "file", 5u);

    ArchiveEntry entries[7]{};
    // Root children: dir(0)->empty(2)->dup(5). dir children: file(1)->empty(4). empty(2) child: leaf(3).
    entries[0] = {0u, 2u, 1u, 0xc001u};
    entries[1] = {4u, 4u, kArchiveInvalidEntryIndex, 0x8002u};
    entries[2] = {9u, 5u, 3u, 0x0003u};
    entries[3] = {10u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 0x0004u};
    entries[4] = {9u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 0x0005u};
    entries[5] = {15u, 6u, kArchiveInvalidEntryIndex, 0x0006u};
    entries[6] = {15u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 0x0007u};

    std::uint8_t records[kArchiveRecordStride * 8u]{};
    ArchiveIndex index{};
    index.entries = entries;
    index.records = records;
    index.names = names.data();
    index.root.first_child = 0u;

    assert(archive_index_lookup(&index, nullptr) == nullptr);
    assert(archive_index_lookup(&index, "dir") == records + 28u);
    assert(archive_index_lookup(&index, "dir\\file") == records + 56u);
    assert(archive_index_lookup(&index, "") == records + 84u);
    assert(archive_index_lookup(&index, "\\leaf") == records + 112u);
    assert(archive_index_lookup(&index, "dir\\") == records + 140u);
    assert(archive_index_lookup(&index, "dup") == records + 168u);
    assert(archive_index_lookup(&index, "missing") == nullptr);
    assert(archive_index_lookup(&index, "dir\\missing") == nullptr);
    assert(archive_index_lookup(&index, "Dir") == nullptr);
    assert(archive_index_lookup(&index, "dir/file") == nullptr);
    assert(archive_index_lookup(&index, "dir\\\\file") == nullptr);
    assert(archive_index_lookup(&index, "\\") == nullptr);

    std::string overlong(512u, 'a');
    assert(archive_index_lookup(&index, overlong.c_str()) == nullptr);

    IndexHookEnv hook_env{};
    ArchiveIndexHooks hooks{&hook_component_lookup, &hook_env};
    assert(archive_index_lookup(&index, "dir\\file", hooks) == records + 56u);
    assert(hook_env.calls == 2);

    index.root.first_child = kArchiveInvalidEntryIndex;
    assert(archive_index_lookup(&index, "") == nullptr);
    assert(archive_index_lookup(&index, "dir") == nullptr);
}

struct MountShrinkEnv {
    MountedArchives* archives = nullptr;
    MountRecord* shrunk_end = nullptr;
    int calls = 0;
};

void* hook_mount_index_lookup(const ArchiveIndex* index, const char* path, void* user_data) {
    auto* env = static_cast<MountShrinkEnv*>(user_data);
    ++env->calls;
    if (env->shrunk_end != nullptr) {
        env->archives->end = env->shrunk_end;
    }
    return archive_index_lookup(index, path);
}

void test_mounted_archive_search() {
    std::uint32_t mount_idx = 0xdeadbeefu;
    assert(mounted_archive_search(nullptr, "first", &mount_idx) == nullptr);
    assert(mount_idx == 0u);

    ArchiveEntry nodes0[1] = {{0u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 1u}};
    ArchiveEntry nodes1[3] = {
        {0u, 2u, 1u, 0u},
        {7u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 2u},
        {12u, kArchiveInvalidEntryIndex, kArchiveInvalidEntryIndex, 0u},
    };
    std::uint8_t results0[84]{};
    std::uint8_t results1[84]{};
    const char names0[] = "first\0";
    const char names1[] = "folder\0file\0first\0";

    ArchiveIndex idx0{};
    idx0.entries = nodes0;
    idx0.records = results0;
    idx0.names = names0;
    idx0.root.first_child = 0u;

    ArchiveIndex idx1{};
    idx1.entries = nodes1;
    idx1.records = results1;
    idx1.names = names1;
    idx1.root.first_child = 0u;

    MountRecord mounts[2]{};
    mounts[0].index = &idx0;
    mounts[1].index = &idx1;

    MountedArchives manager{};
    manager.begin = mounts;
    manager.end = mounts; // empty range

    mount_idx = 99u;
    assert(mounted_archive_search(&manager, "first", &mount_idx) == nullptr);
    assert(mount_idx == 0u);

    manager.end = mounts + 2;
    assert(mounted_archive_search(&manager, "first", &mount_idx) == results0 + 28u);
    assert(mount_idx == 0u);

    assert(mounted_archive_search(&manager, "folder\\file", &mount_idx) == results1 + 56u);
    assert(mount_idx == 1u);

    assert(mounted_archive_search(&manager, "folder", &mount_idx) == results1);
    assert(mount_idx == 1u);

    mount_idx = 55u;
    assert(mounted_archive_search(&manager, "missing", &mount_idx) == nullptr);
    assert(mount_idx == 0u);

    // Recalculates range length after each failed lookup.
    MountShrinkEnv shrink_env{&manager, mounts + 1, 0};
    MountedArchiveSearchHooks shrink_hooks{&hook_mount_index_lookup, nullptr, &shrink_env};
    assert(mounted_archive_search(&manager, "folder\\file", &mount_idx, shrink_hooks) == nullptr);
    assert(shrink_env.calls == 1);
    assert(mount_idx == 0u);
}

struct ScriptedByteReader {
    std::vector<std::uint8_t> bytes;
    std::vector<std::int32_t> returns;
    std::size_t cursor = 0u;
    int bad_count = 0;
};

std::int32_t hook_scripted_read_bytes(ArchiveReader*,
                                      std::uint8_t* destination,
                                      std::int32_t count,
                                      void* user_data) {
    auto* env = static_cast<ScriptedByteReader*>(user_data);
    if (count != 1 || env->cursor >= env->bytes.size()) {
        ++env->bad_count;
        return -1;
    }
    const std::size_t idx = env->cursor++;
    *destination = env->bytes[idx];
    return env->returns[idx];
}

void test_archive_read_le16_and_le32() {
    ArchiveReaderHooks empty_hooks{};
    ArchiveReader reader{};
    std::uint32_t out = 0x12345678u;

    assert(archive_read_le16(nullptr, &out, empty_hooks) == kVfsNullError);
    assert(out == 0u);
    out = 0x12345678u;
    assert(archive_read_le32(nullptr, &out, empty_hooks) == kVfsNullError);
    assert(out == 0u);

    out = 0x12345678u;
    assert(archive_read_le16(&reader, &out, empty_hooks) == kVfsOk);
    assert(out == 0u);
    out = 0x12345678u;
    assert(archive_read_le32(&reader, &out, empty_hooks) == kVfsOk);
    assert(out == 0u);

    const std::int32_t codes[] = {-1, 0, 1, 2};
    // All 16 return combinations for archive_read_le16.
    for (int c0 = 0; c0 < 4; ++c0) {
        for (int c1 = 0; c1 < 4; ++c1) {
            ScriptedByteReader script{{0xab, 0xcd}, {codes[c0], codes[c1]}, 0u, 0};
            ArchiveReaderHooks hooks{&hook_scripted_read_bytes, &script};
            out = 0xffffffffu;
            assert(archive_read_le16(&reader, &out, hooks) == kVfsOk);
            assert(script.cursor == 2u && script.bad_count == 0);
            const std::uint32_t expected =
                (codes[c0] == 1 ? 0xabu : 0u) + ((codes[c1] == 1 ? 0xcdu : 0u) << 8u);
            assert(out == expected);
        }
    }

    // All 256 return combinations for archive_read_le32.
    for (int c0 = 0; c0 < 4; ++c0) {
        for (int c1 = 0; c1 < 4; ++c1) {
            for (int c2 = 0; c2 < 4; ++c2) {
                for (int c3 = 0; c3 < 4; ++c3) {
                    ScriptedByteReader script{
                        {0x12, 0x34, 0x56, 0x78},
                        {codes[c0], codes[c1], codes[c2], codes[c3]},
                        0u,
                        0};
                    ArchiveReaderHooks hooks{&hook_scripted_read_bytes, &script};
                    out = 0xffffffffu;
                    assert(archive_read_le32(&reader, &out, hooks) == kVfsOk);
                    assert(script.cursor == 4u && script.bad_count == 0);
                    const std::uint32_t expected =
                        (codes[c0] == 1 ? 0x12u : 0u) +
                        ((codes[c1] == 1 ? 0x34u : 0u) << 8u) +
                        ((codes[c2] == 1 ? 0x56u : 0u) << 16u) +
                        ((codes[c3] == 1 ? 0x78u : 0u) << 24u);
                    assert(out == expected);
                }
            }
        }
    }
}

void put_le16(std::uint8_t* dst, std::uint32_t v) {
    dst[0] = static_cast<std::uint8_t>(v & 0xffu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
}

void put_le32(std::uint8_t* dst, std::uint32_t v) {
    dst[0] = static_cast<std::uint8_t>(v & 0xffu);
    dst[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
    dst[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
    dst[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
}

struct MemoryArchiveEnv {
    std::vector<std::uint8_t> image;
    std::uint64_t base_offset = 0u;
    int read_calls = 0;
};

std::int32_t hook_memory_archive_read(ArchiveReader* reader,
                                      std::uint8_t* destination,
                                      std::int32_t count,
                                      void* user_data) {
    auto* env = static_cast<MemoryArchiveEnv*>(user_data);
    ++env->read_calls;
    if (count != 1 || reader == nullptr || reader->state == nullptr) {
        return -1;
    }
    const std::uint64_t pos =
        (static_cast<std::uint64_t>(reader->state->position_high) << 32u) |
        static_cast<std::uint64_t>(reader->state->position_low);
    if (pos < env->base_offset) {
        return -1;
    }
    const std::uint64_t idx = pos - env->base_offset;
    if (idx >= env->image.size()) {
        return 0;
    }
    *destination = env->image[static_cast<std::size_t>(idx)];
    const std::uint64_t next = pos + 1u;
    reader->state->position_low = static_cast<std::uint32_t>(next);
    reader->state->position_high = static_cast<std::uint32_t>(next >> 32u);
    return 1;
}

void test_archive_central_record_read() {
    ArchiveReaderHooks empty_hooks{};
    ArchiveCentralRecord rec{};
    std::uint32_t lho = 0u;
    assert(archive_central_record_read(nullptr, &rec, &lho, empty_hooks) == kVfsNullError);

    ArchiveReader null_state_reader{};
    assert(archive_central_record_read(&null_state_reader, &rec, &lho, empty_hooks) ==
           kVfsNullError);

    // Build a 46-byte central directory record with 64-bit carry in base+record.
    std::vector<std::uint8_t> header(46u, 0u);
    put_le32(&header[0], kZipCentralHeaderSignature);
    put_le16(&header[8], 0x0802u);       // flags
    put_le16(&header[10], 8u);           // method
    put_le32(&header[16], 0x11223344u);  // CRC (ignored by central_record_read)
    put_le32(&header[20], 0x12345678u);  // compressed_size
    put_le32(&header[24], 0x9abcdef0u);  // uncompressed_size
    put_le16(&header[28], 65535u);       // name_length
    put_le16(&header[30], 65535u);       // extra_length
    put_le16(&header[32], 65535u);       // comment_length
    put_le32(&header[42], 0x0badf00du);  // local_header_offset

    ArchiveState state{};
    ArchiveReader reader{};
    reader.state = &state;
    reader.base_low = 0xfffffff0u;
    reader.base_high = 9u;
    reader.record_low = 0x20u;
    reader.record_high = 3u;

    ScriptedByteReader script{header, std::vector<std::int32_t>(46u, 1), 0u, 0};
    ArchiveReaderHooks hooks{&hook_scripted_read_bytes, &script};

    assert(archive_central_record_read(&reader, &rec, &lho, hooks) == kVfsOk);
    assert(script.cursor == 46u);
    assert(state.position_low == 0x10u && state.position_high == 13u);
    assert(rec.flags == 0x0802u);
    assert(rec.method == 8u);
    assert(rec.compressed_size == 0x12345678u);
    assert(rec.uncompressed_size == 0x9abcdef0u);
    assert(rec.variable_length_sum == 65535u * 3u);
    assert(lho == 0x0badf00du);

    // Null output pointers are tolerated independently.
    script.cursor = 0u;
    assert(archive_central_record_read(&reader, nullptr, nullptr, hooks) == kVfsOk);
    assert(script.cursor == 46u);

    // Bad signature consumes all 46 bytes, returns -103, and leaves outputs untouched.
    std::vector<std::uint8_t> bad_header = header;
    put_le32(&bad_header[0], 0x04034b50u);
    ScriptedByteReader bad_script{bad_header, std::vector<std::int32_t>(46u, 1), 0u, 0};
    ArchiveReaderHooks bad_hooks{&hook_scripted_read_bytes, &bad_script};
    rec = ArchiveCentralRecord{1u, 2u, 3u, 4u, 5u};
    lho = 0x77777777u;
    assert(archive_central_record_read(&reader, &rec, &lho, bad_hooks) == kVfsBadSignatureError);
    assert(bad_script.cursor == 46u);
    assert(rec.flags == 1u && rec.variable_length_sum == 5u && lho == 0x77777777u);

    // Per-byte read failure: bytes 0..3 fail signature, bytes 4..45 zero-substitute and succeed.
    for (std::size_t fail_idx = 0u; fail_idx < 46u; ++fail_idx) {
        std::vector<std::int32_t> returns(46u, 1);
        returns[fail_idx] = -1;
        ScriptedByteReader fail_script{header, returns, 0u, 0};
        ArchiveReaderHooks fail_hooks{&hook_scripted_read_bytes, &fail_script};
        rec = ArchiveCentralRecord{};
        lho = 0u;
        const std::int32_t status =
            archive_central_record_read(&reader, &rec, &lho, fail_hooks);
        assert(fail_script.cursor == 46u);
        assert(status == (fail_idx < 4u ? kVfsBadSignatureError : kVfsOk));
    }
}

void write_central_entry(std::uint8_t* dst,
                         std::uint32_t crc,
                         std::uint16_t name_len,
                         std::uint16_t extra_len,
                         std::uint16_t comment_len,
                         bool valid_sig) {
    put_le32(dst, valid_sig ? kZipCentralHeaderSignature : 0x04034b50u);
    put_le32(dst + 16u, crc);
    put_le16(dst + 28u, name_len);
    put_le16(dst + 30u, extra_len);
    put_le16(dst + 32u, comment_len);
}

struct VerifyOverrideEnv {
    ArchiveMember* member = nullptr;
    int central_calls = 0;
    int le32_calls = 0;
    bool return_eof_on_second = false;
    bool clear_reader_on_le32 = false;
};

std::int32_t hook_verify_central_override(ArchiveReader*,
                                          ArchiveCentralRecord* record,
                                          std::uint32_t*,
                                          void* user_data) {
    auto* env = static_cast<VerifyOverrideEnv*>(user_data);
    ++env->central_calls;
    if (env->return_eof_on_second && env->central_calls == 2) {
        return kVfsEndOfList;
    }
    record->variable_length_sum = 0u;
    return kVfsOk;
}

std::int32_t hook_verify_le32_override(ArchiveReader*, std::uint32_t* result, void* user_data) {
    auto* env = static_cast<VerifyOverrideEnv*>(user_data);
    ++env->le32_calls;
    *result = 0x11111111u;
    if (env->clear_reader_on_le32) {
        env->member->reader = nullptr;
    }
    return kVfsOk;
}

void test_archive_member_verify() {
    ArchiveMemberVerifyHooks empty_hooks{};
    assert(!archive_member_verify(nullptr, empty_hooks));

    ArchiveMember member{};
    assert(!archive_member_verify(&member, empty_hooks));

    // Build 3 central records at offsets 8, 60 (8+46+6), 109 (60+46+3).
    MemoryArchiveEnv mem{};
    mem.image.assign(200u, 0u);
    mem.base_offset = (2ull << 32u) | 0xfffffff0ull;
    write_central_entry(&mem.image[8], 0xfffffff0u, 3u, 2u, 1u, true);
    write_central_entry(&mem.image[60], 0x00000022u, 0u, 1u, 2u, true);
    write_central_entry(&mem.image[109], 0x00000081u, 0u, 0u, 0u, true);

    ArchiveState state{};
    ArchiveReader reader{};
    reader.state = &state;
    reader.entry_count = 3u;
    reader.base_low = 0xfffffff0u;
    reader.base_high = 2u;
    reader.central_offset = 8u;
    member.reader = &reader;
    // Sum mod 2^32: 0xfffffff0 + 0x22 + 0x81 = 0x00000093.
    member.expected_sum = 0x00000093u;

    ArchiveMemberVerifyHooks hooks{};
    hooks.reader = ArchiveReaderHooks{&hook_memory_archive_read, &mem};

    assert(archive_member_verify(&member, hooks));
    assert(reader.current_index == 2u);
    assert(reader.current_valid == 1u);

    member.expected_sum = 0x00000092u;
    assert(!archive_member_verify(&member, hooks));

    // Invalid signature in second record fails even if sum matches prefix.
    write_central_entry(&mem.image[60], 0x00000022u, 0u, 1u, 2u, false);
    member.expected_sum = 0xfffffff0u;
    assert(!archive_member_verify(&member, hooks));
    assert(reader.current_index == 1u && reader.current_valid == 0u);

    // Override hooks: -100 end-of-list with entry_count == 0 succeeds when sum matches.
    VerifyOverrideEnv ov_env{};
    ov_env.member = &member;
    ov_env.return_eof_on_second = true;
    reader.entry_count = 0u;
    member.expected_sum = 0x11111111u;
    ArchiveMemberVerifyHooks ov_hooks{};
    ov_hooks.read_central_record_override = &hook_verify_central_override;
    ov_hooks.read_le32_override = &hook_verify_le32_override;
    ov_hooks.user_data = &ov_env;
    assert(archive_member_verify(&member, ov_hooks));
    assert(ov_env.central_calls == 2 && ov_env.le32_calls == 1);

    // Callback clearing member->reader mid-iteration returns false safely.
    ov_env = VerifyOverrideEnv{};
    ov_env.member = &member;
    ov_env.clear_reader_on_le32 = true;
    assert(!archive_member_verify(&member, ov_hooks));
}

void test_archive_member_copy_range_48a350() {
    // 1. Empty range (including unreadable bounds and null dst) returns dst untouched.
    const auto* bad_ptr = reinterpret_cast<const WordPair8*>(static_cast<std::uintptr_t>(0x1000u));
    assert(archive_member_copy_range_48a350(bad_ptr, bad_ptr, nullptr) == nullptr);

    std::uint8_t src[128]{};
    std::uint8_t dst[128]{};
    for (std::size_t i = 0u; i < sizeof(src); ++i) {
        src[i] = static_cast<std::uint8_t>(i * 29u + 3u);
    }

    // 2. Disjoint copies at aligned and unaligned byte offsets, preserving guards.
    for (std::size_t count = 1u; count <= 8u; ++count) {
        std::memset(dst, 0xa5, sizeof(dst));
        const std::size_t bytes = count * 8u;
        WordPair8* ret = archive_member_copy_range_48a350(
            reinterpret_cast<const WordPair8*>(src + 3u),
            reinterpret_cast<const WordPair8*>(src + 3u + bytes),
            reinterpret_cast<WordPair8*>(dst + 19u));
        assert(ret == reinterpret_cast<WordPair8*>(dst + 19u + bytes));
        assert(std::memcmp(dst + 19u, src + 3u, bytes) == 0);
        for (std::size_t g = 0u; g < 19u; ++g) {
            assert(dst[g] == 0xa5u);
        }
        assert(dst[19u + bytes] == 0xa5u);
    }

    // 3. Partial overlap (destination == source + 4) observes 32-bit word copy order.
    std::uint8_t overlap[32]{};
    put_le32(&overlap[0], 0x11223344u);
    put_le32(&overlap[4], 0x55667788u);
    put_le32(&overlap[8], 0x99aabbcdu);
    put_le32(&overlap[12], 0xdeadbeefu);
    WordPair8* ov_ret = archive_member_copy_range_48a350(
        reinterpret_cast<const WordPair8*>(overlap),
        reinterpret_cast<const WordPair8*>(overlap + 8u),
        reinterpret_cast<WordPair8*>(overlap + 4u));
    assert(ov_ret == reinterpret_cast<WordPair8*>(overlap + 12u));
    // Word 0 copied to +4, overwriting +4 before word 1 is loaded, so +4 and +8 both equal word 0.
    std::uint32_t w0 = 0u, w1 = 0u, w2 = 0u, w3 = 0u;
    std::memcpy(&w0, &overlap[0], 4u);
    std::memcpy(&w1, &overlap[4], 4u);
    std::memcpy(&w2, &overlap[8], 4u);
    std::memcpy(&w3, &overlap[12], 4u);
    assert(w0 == 0x11223344u);
    assert(w1 == 0x11223344u);
    assert(w2 == 0x11223344u);
    assert(w3 == 0xdeadbeefu);

    // 4. Null destination skips write on first element and advances by 8 bytes.
    assert(archive_member_copy_range_48a350(bad_ptr,
                                            reinterpret_cast<const WordPair8*>(
                                                reinterpret_cast<std::uintptr_t>(bad_ptr) + 8u),
                                            nullptr) ==
           reinterpret_cast<WordPair8*>(static_cast<std::uintptr_t>(8u)));
}

WideStringStorage make_inline_wide(const char16_t* text) {
    WideStringStorage s{};
    std::uint32_t len = 0u;
    while (text[len] != u'\0' && len < 7u) {
        s.storage.inline_chars[len] = text[len];
        ++len;
    }
    s.storage.inline_chars[len] = u'\0';
    s.length = len;
    s.capacity = 7u;
    return s;
}

WideStringStorage make_heap_wide(char16_t* buf, std::uint32_t len, std::uint32_t cap) {
    WideStringStorage s{};
    s.storage.heap_ptr = buf;
    s.length = len;
    s.capacity = cap;
    return s;
}

std::u16string read_wide(const WideStringStorage& s) {
    const char16_t* ptr = (s.capacity >= 8u) ? s.storage.heap_ptr : s.storage.inline_chars;
    return std::u16string(ptr, ptr + s.length);
}

void test_normalize_narrow_path_slashes() {
    // 1. Null guard.
    normalize_narrow_path_slashes(nullptr);

    // 2. Inline narrow string: converts '\\' to '/' up to length (including past embedded NUL),
    // leaving tail bytes untouched.
    rr::recovered::InlineNarrowText inline_path{};
    const char raw_inline[16] = {'a', '\\', 'b', '\0', '\\', 'c', '\\', 'd', '\\', 'x', 0, 0, 0, 0, 0, 0};
    std::memcpy(inline_path.buffer, raw_inline, sizeof(raw_inline));
    inline_path.length = 7u;
    inline_path.capacity = 15u;
    normalize_narrow_path_slashes(&inline_path);
    assert(inline_path.buffer[0] == 'a');
    assert(inline_path.buffer[1] == '/');
    assert(inline_path.buffer[2] == 'b');
    assert(inline_path.buffer[3] == '\0');
    assert(inline_path.buffer[4] == '/');
    assert(inline_path.buffer[5] == 'c');
    assert(inline_path.buffer[6] == '/');
    assert(inline_path.buffer[7] == 'd');
    assert(inline_path.buffer[8] == '\\'); // beyond length: untouched
    assert(inline_path.length == 7u && inline_path.capacity == 15u);

    // 3. Heap narrow string (capacity >= 16).
    char heap_buf[32] = "tracks\\rock\\solo\\main.dat\\tail";
    char* heap_ptr = heap_buf;
    rr::recovered::InlineNarrowText heap_path{};
    std::memcpy(heap_path.buffer, &heap_ptr, sizeof(heap_ptr));
    heap_path.length = 25u;
    heap_path.capacity = 31u;
    normalize_narrow_path_slashes(&heap_path);
    assert(std::memcmp(heap_buf, "tracks/rock/solo/main.dat\\tail", 30u) == 0);
    assert(heap_path.length == 25u && heap_path.capacity == 31u);

    // 4. Zero-length heap string with null pointer does not dereference.
    rr::recovered::InlineNarrowText empty_heap{};
    char* null_ptr = nullptr;
    std::memcpy(empty_heap.buffer, &null_ptr, sizeof(null_ptr));
    empty_heap.length = 0u;
    empty_heap.capacity = 16u;
    normalize_narrow_path_slashes(&empty_heap);
}

void test_select_directory_record_growth_capacity() {
    // 1. 32-bit header arithmetic (source-1627).
    rr::recovered::VectorHeader32 h{};
    assert(select_directory_record_growth_capacity(h, 1u) == 1u);

    h.begin = 0x1000u;
    h.capacity_end = 0x1000u + 4u * 28u;
    assert(select_directory_record_growth_capacity(h, 5u) == 6u);  // 4 + 2 = 6
    assert(select_directory_record_growth_capacity(h, 10u) == 10u); // requested > 6

    // Odd capacity truncates half down: 5 + 2 = 7.
    h.capacity_end = 0x1000u + 5u * 28u;
    assert(select_directory_record_growth_capacity(h, 6u) == 7u);

    // Wrapped negative 32-bit byte difference: signed_diff = -28 => capacity = -1 (0xffffffffu),
    // half = 0x7fffffffu, overflow guard fires => candidate = 0 => returns requested.
    h.begin = 0x2000u;
    h.capacity_end = 0x2000u - 28u;
    assert(select_directory_record_growth_capacity(h, 3u) == 3u);

    // Max positive signed 32-bit diff: 0x7fffffff / 28 = 76695844 (0x04924924).
    // 0x04924924 + 0x02492492 = 0x06db6db6 <= 0x09249249 -> no overflow.
    h.begin = 0u;
    h.capacity_end = 0x7fffffffu;
    assert(select_directory_record_growth_capacity(h, 1u) == 0x06db6db6u);

    // 2. Portable VfsDirectoryRecordVector overload.
    VfsDirectoryRecord storage[6]{};
    VfsDirectoryRecordVector vec{};
    assert(select_directory_record_growth_capacity(vec, 1u) == 1u);
    vec.begin = storage;
    vec.end = storage + 4;
    vec.capacity_end = storage + 4;
    assert(select_directory_record_growth_capacity(vec, 5u) == 6u);
    assert(select_directory_record_growth_capacity(vec, 9u) == 9u);
}

struct WideSwapEnv {
    int inline_swap_calls = 0;
    bool saw_equal_ptrs = false;
};

void recording_swap_inline_u16(std::uint16_t* first,
                               std::uint16_t* second,
                               void* user_data) {
    auto* env = static_cast<WideSwapEnv*>(user_data);
    ++env->inline_swap_calls;
    env->saw_equal_ptrs = (first == second);
    swap_16_bytes_u16(first, second);
}

void test_swap_16_bytes_u16_and_wide_string_buffers() {
    // 1. Equal pointer early return (does not dereference).
    auto* bogus = reinterpret_cast<std::uint16_t*>(static_cast<std::uintptr_t>(0x1000u));
    swap_16_bytes_u16(bogus, bogus);

    // 2. Disjoint 16-byte word swap.
    std::uint16_t a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    std::uint16_t b[8] = {101, 102, 103, 104, 105, 106, 107, 108};
    swap_16_bytes_u16(a, b);
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(a[i] == static_cast<std::uint16_t>(101u + i));
        assert(b[i] == static_cast<std::uint16_t>(1u + i));
    }

    // 3. Partially overlapping ascending word swap (second == first + 1).
    std::uint16_t ov[9] = {10, 20, 30, 40, 50, 60, 70, 80, 90};
    swap_16_bytes_u16(ov, ov + 1);
    const std::uint16_t expected_ov[9] = {20, 30, 40, 50, 60, 70, 80, 90, 10};
    assert(std::memcmp(ov, expected_ov, sizeof(ov)) == 0);

    // 4. swap_wide_string_buffers null guards and all 4 inline/heap modes.
    WideStringStorage s1 = make_inline_wide(u"abc");
    swap_wide_string_buffers(nullptr, &s1);
    swap_wide_string_buffers(&s1, nullptr);

    // 4a. heap / heap: swaps pointers only; leaves length and capacity unchanged.
    char16_t hbuf1[16] = u"heap_string_one";
    char16_t hbuf2[16] = u"heap_string_two";
    WideStringStorage hw1 = make_heap_wide(hbuf1, 15u, 16u);
    WideStringStorage hw2 = make_heap_wide(hbuf2, 14u, 20u);
    swap_wide_string_buffers(&hw1, &hw2);
    assert(hw1.storage.heap_ptr == hbuf2);
    assert(hw2.storage.heap_ptr == hbuf1);
    assert(hw1.length == 15u && hw1.capacity == 16u);
    assert(hw2.length == 14u && hw2.capacity == 20u);

    // 4b. heap / inline.
    WideStringStorage left_h = make_heap_wide(hbuf1, 15u, 16u);
    WideStringStorage right_i = make_inline_wide(u"dir1");
    swap_wide_string_buffers(&left_h, &right_i);
    assert(right_i.storage.heap_ptr == hbuf1);
    assert(std::memcmp(left_h.storage.inline_chars, u"dir1", 5u * sizeof(char16_t)) == 0);
    assert(left_h.capacity == 16u && right_i.capacity == 7u); // metadata untouched

    // 4c. inline / heap.
    WideStringStorage left_i = make_inline_wide(u"short");
    WideStringStorage right_h = make_heap_wide(hbuf2, 15u, 16u);
    swap_wide_string_buffers(&left_i, &right_h);
    assert(left_i.storage.heap_ptr == hbuf2);
    assert(std::memcmp(right_h.storage.inline_chars, u"short", 6u * sizeof(char16_t)) == 0);

    // 4d. inline / inline with hook + self-swap.
    WideSwapEnv env{};
    WideStringSwapHooks hooks{&recording_swap_inline_u16, &env};
    WideStringStorage in1 = make_inline_wide(u"left");
    WideStringStorage in2 = make_inline_wide(u"right");
    swap_wide_string_buffers(&in1, &in2, hooks);
    assert(env.inline_swap_calls == 1 && !env.saw_equal_ptrs);
    assert(std::memcmp(in1.storage.inline_chars, u"right", 6u * sizeof(char16_t)) == 0);
    assert(std::memcmp(in2.storage.inline_chars, u"left", 5u * sizeof(char16_t)) == 0);

    swap_wide_string_buffers(&in1, &in1, hooks);
    assert(env.inline_swap_calls == 2 && env.saw_equal_ptrs);
}

struct DirVecEnv {
    std::vector<void*> freed_strings;
    std::vector<void*> allocated_blocks;
    std::vector<void*> freed_blocks;
    int bad_alloc_calls = 0;
    int length_error_calls = 0;
    std::string last_length_message;
    bool fail_next_alloc = false;
    int swap_calls = 0;
    int move_override_calls = 0;
    int destroy_override_calls = 0;
    int growth_override_calls = 0;
    int reallocate_override_calls = 0;
    int ensure_spare_override_calls = 0;
    int rotate_override_calls = 0;
    bool zero_end_on_ensure_spare = false;
};

void record_free_string(void* block, void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    env->freed_strings.push_back(block);
}

void* record_alloc_block(std::size_t bytes, void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    if (env->fail_next_alloc) {
        env->fail_next_alloc = false;
        return nullptr;
    }
    void* ptr = ::operator new(bytes, std::nothrow);
    env->allocated_blocks.push_back(ptr);
    return ptr;
}

void record_free_block(void* block, void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    env->freed_blocks.push_back(block);
    ::operator delete(block);
}

void record_bad_alloc(void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    ++env->bad_alloc_calls;
}

void record_length_error(const char* message, void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    ++env->length_error_calls;
    env->last_length_message = message != nullptr ? message : "";
}

void record_swap_wide_buffers(WideStringStorage* left,
                              WideStringStorage* right,
                              void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    ++env->swap_calls;
    swap_wide_string_buffers(left, right);
}

bool zero_end_ensure_spare(VfsDirectoryRecordVector& vec,
                           const void*,
                           void* user_data) {
    auto* env = static_cast<DirVecEnv*>(user_data);
    ++env->ensure_spare_override_calls;
    if (env->zero_end_on_ensure_spare) {
        vec.end = nullptr;
    }
    return true;
}

void test_destroy_and_move_directory_records() {
    // 1. destroy_directory_records releases only heap paths (>= 8) and preserves index.
    DirVecEnv env{};
    DirectoryRecordDestroyHooks dhooks{&record_free_string, &env};
    destroy_directory_records(nullptr, nullptr, dhooks);

    char16_t heap_a[16] = u"music/alpha.mp3";
    char16_t heap_b[16] = u"music/gamma.mp3";
    VfsDirectoryRecord recs[3]{};
    recs[0].index = 10u;
    recs[0].path = make_heap_wide(heap_a, 15u, 15u);
    recs[1].index = 20u;
    recs[1].path = make_inline_wide(u"beta");
    recs[2].index = 30u;
    recs[2].path = make_heap_wide(heap_b, 15u, 8u);

    destroy_directory_records(recs, recs + 3, dhooks);
    assert(env.freed_strings.size() == 2u);
    assert(env.freed_strings[0] == heap_a);
    assert(env.freed_strings[1] == heap_b);
    for (int i = 0; i < 3; ++i) {
        assert(recs[i].index == static_cast<std::uint32_t>((i + 1) * 10));
        assert(recs[i].path.capacity == 7u);
        assert(recs[i].path.length == 0u);
        assert(recs[i].path.storage.inline_chars[0] == u'\0');
    }

    // 2. move_directory_records: empty, normal inline+heap, and null destination advance.
    VfsDirectoryRecord src[2]{};
    VfsDirectoryRecord dst[2]{};
    src[0].index = 101u;
    src[0].path = make_inline_wide(u"inline");
    src[1].index = 202u;
    src[1].path = make_heap_wide(heap_a, 15u, 16u);

    assert(move_directory_records(src, src, dst) == dst);
    VfsDirectoryRecord* out = move_directory_records(src, src + 2, dst);
    assert(out == dst + 2);
    assert(dst[0].index == 101u && read_wide(dst[0].path) == u"inline");
    assert(dst[1].index == 202u && dst[1].path.storage.heap_ptr == heap_a &&
           dst[1].path.capacity == 16u && dst[1].path.length == 15u);
    assert(src[0].path.length == 0u && src[0].path.capacity == 7u);
    assert(src[1].path.length == 0u && src[1].path.capacity == 7u &&
           src[1].path.storage.inline_chars[0] == u'\0');

    // Null destination skips writing element 0 and advances by 1 record stride.
    VfsDirectoryRecord single{};
    single.index = 9u;
    single.path = make_inline_wide(u"stay");
    assert(move_directory_records(&single, &single + 1, nullptr) ==
           reinterpret_cast<VfsDirectoryRecord*>(sizeof(VfsDirectoryRecord)));
    assert(read_wide(single.path) == u"stay");
}

void test_rotate_directory_records() {
    char16_t h0[16] = u"heap_zero_path!";
    char16_t h2[16] = u"heap_two_paths!";
    char16_t h4[16] = u"heap_four_path!";

    // 1. Single-cycle rotation (count = 5, shift = 2, gcd = 1).
    VfsDirectoryRecord r5[5]{};
    r5[0] = {0u, make_heap_wide(h0, 15u, 16u)};
    r5[1] = {1u, make_inline_wide(u"one")};
    r5[2] = {2u, make_heap_wide(h2, 15u, 16u)};
    r5[3] = {3u, make_inline_wide(u"three")};
    r5[4] = {4u, make_heap_wide(h4, 15u, 16u)};

    DirVecEnv env{};
    DirectoryRecordRotateHooks rhooks{&record_swap_wide_buffers, {}, &env};
    rotate_directory_records(r5, r5 + 2, r5 + 5, rhooks);
    assert(env.swap_calls == 4);
    const std::uint32_t expected5[5] = {2u, 3u, 4u, 0u, 1u};
    const char16_t* expected5_text[5] = {
        u"heap_two_paths!", u"three", u"heap_four_path!", u"heap_zero_path!", u"one"};
    for (int i = 0; i < 5; ++i) {
        assert(r5[i].index == expected5[i]);
        assert(read_wide(r5[i].path) == expected5_text[i]);
    }
    assert(r5[0].path.storage.heap_ptr == h2);
    assert(r5[2].path.storage.heap_ptr == h4);
    assert(r5[3].path.storage.heap_ptr == h0);

    // 2. Multi-cycle rotation (count = 6, shift = 4, gcd = 2).
    VfsDirectoryRecord r6[6]{};
    r6[0] = {10u, make_inline_wide(u"a")};
    r6[1] = {11u, make_heap_wide(h0, 15u, 16u)};
    r6[2] = {12u, make_inline_wide(u"c")};
    r6[3] = {13u, make_heap_wide(h2, 15u, 16u)};
    r6[4] = {14u, make_inline_wide(u"e")};
    r6[5] = {15u, make_heap_wide(h4, 15u, 16u)};

    rotate_directory_records(r6, r6 + 4, r6 + 6);
    const std::uint32_t expected6[6] = {14u, 15u, 10u, 11u, 12u, 13u};
    for (int i = 0; i < 6; ++i) {
        assert(r6[i].index == expected6[i]);
    }
    assert(read_wide(r6[0].path) == u"e");
    assert(r6[1].path.storage.heap_ptr == h4);
    assert(read_wide(r6[2].path) == u"a");
    assert(r6[3].path.storage.heap_ptr == h0);
    assert(read_wide(r6[4].path) == u"c");
    assert(r6[5].path.storage.heap_ptr == h2);

    // 3. No-op rotations (first == middle or middle == last).
    rotate_directory_records(r6, r6, r6 + 6);
    rotate_directory_records(r6, r6 + 6, r6 + 6);
    assert(r6[0].index == 14u && r6[5].index == 13u);
}

void test_directory_record_vector_lifecycle() {
    DirVecEnv env{};
    DirectoryRecordVectorHooks hooks{};
    hooks.allocate = &record_alloc_block;
    hooks.deallocate = &record_free_block;
    hooks.on_bad_alloc = &record_bad_alloc;
    hooks.on_length_error = &record_length_error;
    hooks.element_destroy_hooks = {&record_free_string, &env};
    hooks.user_data = &env;

    VfsDirectoryRecordVector vec{};

    // 1. Reallocate overflow and allocator failure invoke on_bad_alloc.
    assert(!reallocate_directory_record_vector(vec, kDirectoryRecordMaxCapacity + 1u, hooks));
    assert(env.bad_alloc_calls == 1);
    env.fail_next_alloc = true;
    assert(!reallocate_directory_record_vector(vec, 2u, hooks));
    assert(env.bad_alloc_calls == 2);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

    // 2. Append from empty -> grows 0 -> 1 -> 2 -> 3 -> 4, mixing inline and heap paths.
    char16_t heap0[16] = u"songs/track0.og";
    char16_t heap2[16] = u"songs/track2.og";
    VfsDirectoryRecord e0{0u, make_heap_wide(heap0, 15u, 16u)};
    VfsDirectoryRecord e1{1u, make_inline_wide(u"short1")};
    VfsDirectoryRecord e2{2u, make_heap_wide(heap2, 15u, 16u)};

    assert(append_directory_record(vec, e0, hooks));
    assert(vec.end - vec.begin == 1 && vec.capacity_end - vec.begin == 1);
    assert(e0.path.capacity == 7u && e0.path.length == 0u); // consumed

    assert(append_directory_record(vec, e1, hooks));
    assert(vec.end - vec.begin == 2 && vec.capacity_end - vec.begin == 2);

    assert(append_directory_record(vec, e2, hooks));
    assert(vec.end - vec.begin == 3 && vec.capacity_end - vec.begin == 3);

    // 3. Self-aliased append across reallocation (vec is full at 3/3 -> grows to 4).
    assert(append_directory_record(vec, vec.begin[1], hooks));
    assert(vec.end - vec.begin == 4 && vec.capacity_end - vec.begin == 4);
    assert(vec.begin[0].index == 0u && vec.begin[0].path.storage.heap_ptr == heap0);
    assert(vec.begin[1].index == 1u && vec.begin[1].path.length == 0u); // moved out into slot 3
    assert(vec.begin[2].index == 2u && vec.begin[2].path.storage.heap_ptr == heap2);
    assert(vec.begin[3].index == 1u && read_wide(vec.begin[3].path) == u"short1");

    // 4. ensure_directory_record_vector_spare is a no-op when spare >= 1.
    const std::size_t allocs_before = env.allocated_blocks.size();
    assert(reallocate_directory_record_vector(vec, 6u, hooks));
    assert(env.allocated_blocks.size() == allocs_before + 1u);
    assert(ensure_directory_record_vector_spare(vec, nullptr, hooks));
    assert(env.allocated_blocks.size() == allocs_before + 1u);

    // 5. insert_directory_record at beginning, middle, and end (triggering growth on 7th element).
    char16_t heap_ins[16] = u"inserted_at_beg";
    VfsDirectoryRecord ins_beg{99u, make_heap_wide(heap_ins, 15u, 16u)};
    VfsDirectoryRecord* inserted = nullptr;
    assert(insert_directory_record(vec, &inserted, vec.begin, ins_beg, hooks) == &inserted);
    assert(inserted == vec.begin);
    assert(vec.end - vec.begin == 5);
    assert(vec.begin[0].index == 99u && vec.begin[0].path.storage.heap_ptr == heap_ins);
    assert(vec.begin[1].index == 0u && vec.begin[1].path.storage.heap_ptr == heap0);
    assert(vec.begin[4].index == 1u && read_wide(vec.begin[4].path) == u"short1");

    VfsDirectoryRecord ins_mid{55u, make_inline_wide(u"mid")};
    assert(insert_directory_record(vec, &inserted, vec.begin + 2, ins_mid, hooks) == &inserted);
    assert(inserted == vec.begin + 2);
    assert(vec.end - vec.begin == 6 && vec.capacity_end - vec.begin == 6);
    assert(vec.begin[2].index == 55u && read_wide(vec.begin[2].path) == u"mid");

    // 7th element triggers growth (6 -> 9) and inserts at end (no rotation needed).
    VfsDirectoryRecord ins_end{77u, make_inline_wide(u"tail")};
    assert(insert_directory_record(vec, &inserted, vec.end, ins_end, hooks) == &inserted);
    assert(inserted == vec.begin + 6);
    assert(vec.end - vec.begin == 7 && vec.capacity_end - vec.begin == 9);
    assert(vec.begin[6].index == 77u && read_wide(vec.begin[6].path) == u"tail");

    // Verify full final ordering: [99, 0, 55, 1(empty), 2, 1("short1"), 77("tail")].
    const std::uint32_t expected_idx[7] = {99u, 0u, 55u, 1u, 2u, 1u, 77u};
    for (int i = 0; i < 7; ++i) {
        assert(vec.begin[i].index == expected_idx[i]);
    }

    // 6. Clean up heap storage via destroy_directory_records + zero-capacity reallocate.
    destroy_directory_records(vec.begin, vec.end, hooks.element_destroy_hooks);
    assert(env.freed_strings.size() == 3u);
    assert(env.freed_strings[0] == heap_ins);
    assert(env.freed_strings[1] == heap0);
    assert(env.freed_strings[2] == heap2);
    vec.end = vec.begin;
    assert(reallocate_directory_record_vector(vec, 0u, hooks));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    assert(env.allocated_blocks.size() == env.freed_blocks.size());

    // 7. Zero-end append behavior (when ensure_spare leaves end == nullptr, skips copy and advances).
    DirVecEnv zenv{};
    zenv.zero_end_on_ensure_spare = true;
    DirectoryRecordVectorHooks zhooks{};
    zhooks.ensure_spare_override = &zero_end_ensure_spare;
    zhooks.user_data = &zenv;
    VfsDirectoryRecordVector zvec{};
    VfsDirectoryRecord zitem{42u, make_inline_wide(u"keep")};
    assert(append_directory_record(zvec, zitem, zhooks));
    assert(zenv.ensure_spare_override_calls == 1);
    assert(zvec.end == reinterpret_cast<VfsDirectoryRecord*>(sizeof(VfsDirectoryRecord)));
    assert(read_wide(zitem.path) == u"keep");

    // 8. Default allocator/deallocator path (no hooks) works cleanly end-to-end.
    VfsDirectoryRecordVector default_vec{};
    VfsDirectoryRecord d0{1u, make_inline_wide(u"alpha")};
    VfsDirectoryRecord d1{2u, make_inline_wide(u"beta")};
    assert(append_directory_record(default_vec, d0));
    VfsDirectoryRecord* dpos = nullptr;
    assert(insert_directory_record(default_vec, &dpos, default_vec.begin, d1) == &dpos);
    assert(dpos == default_vec.begin);
    assert(default_vec.begin[0].index == 2u && read_wide(default_vec.begin[0].path) == u"beta");
    assert(default_vec.begin[1].index == 1u && read_wide(default_vec.begin[1].path) == u"alpha");
    default_vec.end = default_vec.begin;
    assert(reallocate_directory_record_vector(default_vec, 0u));
    assert(default_vec.begin == nullptr);
}

struct ArchiveMemberAllocEnv {
    std::vector<void*> allocations;
    std::vector<void*> frees;
    bool fail_next_alloc = false;
    int bad_alloc_calls = 0;
};

void* archive_member_alloc(std::size_t bytes, void* user_data) {
    auto* const env = static_cast<ArchiveMemberAllocEnv*>(user_data);
    if (env->fail_next_alloc) {
        env->fail_next_alloc = false;
        return nullptr;
    }
    void* const ptr = ::operator new(bytes);
    env->allocations.push_back(ptr);
    return ptr;
}

void archive_member_free(void* ptr, void* user_data) {
    auto* const env = static_cast<ArchiveMemberAllocEnv*>(user_data);
    env->frees.push_back(ptr);
    ::operator delete(ptr);
}

void archive_member_bad_alloc(void* user_data) {
    ++static_cast<ArchiveMemberAllocEnv*>(user_data)->bad_alloc_calls;
}

void test_reallocate_archive_member_vector() {
    ArchiveMemberAllocEnv env{};
    ArchiveMemberCloneHooks hooks{};
    hooks.allocate = &archive_member_alloc;
    hooks.deallocate = &archive_member_free;
    hooks.on_bad_alloc = &archive_member_bad_alloc;
    hooks.user_data = &env;

    ArchiveMemberVector vec{};

    // Over-capacity (> 0x1fffffff) triggers bad_alloc and leaves vector unchanged.
    assert(!reallocate_archive_member_vector(vec, kArchiveMemberMaxCapacity + 1u, hooks));
    assert(env.bad_alloc_calls == 1);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

    // Failed allocation triggers bad_alloc.
    env.fail_next_alloc = true;
    assert(!reallocate_archive_member_vector(vec, 4u, hooks));
    assert(env.bad_alloc_calls == 2);
    assert(vec.begin == nullptr);

    // Allocate initial capacity 2, populate elements, then grow to 5.
    assert(reallocate_archive_member_vector(vec, 2u, hooks));
    assert(vec.begin != nullptr && vec.end == vec.begin && vec.capacity_end == vec.begin + 2);
    vec.begin[0] = WordPair8{0x11112222u, 0x33334444u};
    vec.begin[1] = WordPair8{0x55556666u, 0x77778888u};
    vec.end = vec.begin + 2;

    WordPair8* const old_begin = vec.begin;
    assert(reallocate_archive_member_vector(vec, 5u, hooks));
    assert(vec.begin != old_begin);
    assert(vec.end == vec.begin + 2);
    assert(vec.capacity_end == vec.begin + 5);
    assert(vec.begin[0].low == 0x11112222u && vec.begin[0].high == 0x33334444u);
    assert(vec.begin[1].low == 0x55556666u && vec.begin[1].high == 0x77778888u);
    assert(env.frees.size() == 1u && env.frees[0] == old_begin);

    // Zero-capacity reallocation frees old storage and nulls pointers.
    vec.end = vec.begin;
    assert(reallocate_archive_member_vector(vec, 0u, hooks));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    assert(env.allocations.size() == env.frees.size());

    // Default allocator path.
    ArchiveMemberVector def_vec{};
    assert(reallocate_archive_member_vector(def_vec, 3u));
    def_vec.begin[0] = WordPair8{7u, 9u};
    def_vec.end = def_vec.begin + 1;
    assert(reallocate_archive_member_vector(def_vec, 6u));
    assert(def_vec.end - def_vec.begin == 1);
    assert(def_vec.begin[0].low == 7u && def_vec.begin[0].high == 9u);
    def_vec.end = def_vec.begin;
    assert(reallocate_archive_member_vector(def_vec, 0u));
    assert(def_vec.begin == nullptr);
}

struct AsyncArchiveEnv {
    std::vector<std::uint8_t> backing;
    std::uint32_t last_error_to_return = 0u;
    std::uint32_t recorded_error = 0u;
    int record_error_calls = 0;
    int wait_calls = 0;
    int read_calls = 0;
    int overlapped_calls = 0;
    std::vector<std::uint32_t> read_handles;
    std::vector<std::uint64_t> read_offsets;
    std::vector<std::uint32_t> read_counts;
    std::uint32_t pending_bytes_to_report = 0u;
    bool next_overlapped_fails = false;
    bool direct_read_returns_pending = true;
    bool direct_read_hard_fails = false;
    bool prefetch_read_hard_fails = false;
    std::uint32_t last_direct_transferred = 0u;
};

std::uint32_t mock_archive_wait(std::uint32_t event_handle,
                                std::uint32_t timeout_ms,
                                void* user_data) {
    auto* const env = static_cast<AsyncArchiveEnv*>(user_data);
    assert(event_handle == 0x55aa1234u);
    assert(timeout_ms == kArchiveWaitInfinite);
    ++env->wait_calls;
    return 0u;
}

std::int32_t mock_archive_read_file(std::uint32_t file_handle,
                                    void* buffer,
                                    std::uint32_t byte_count,
                                    std::uint32_t* bytes_read,
                                    ArchiveOverlapped* overlapped,
                                    void* user_data) {
    auto* const env = static_cast<AsyncArchiveEnv*>(user_data);
    assert(bytes_read == nullptr);
    assert(overlapped != nullptr);
    ++env->read_calls;
    const std::uint64_t off = (static_cast<std::uint64_t>(overlapped->offset_high) << 32u) |
                              static_cast<std::uint64_t>(overlapped->offset_low);
    env->read_handles.push_back(file_handle);
    env->read_offsets.push_back(off);
    env->read_counts.push_back(byte_count);

    const bool is_prefetch = (file_handle == 0x2002u);
    if (is_prefetch && env->prefetch_read_hard_fails) {
        return 0;
    }
    if (!is_prefetch && env->direct_read_hard_fails) {
        return 0;
    }

    std::uint32_t copied = 0u;
    if (off < env->backing.size() && buffer != nullptr) {
        const std::uint64_t avail = env->backing.size() - off;
        copied = static_cast<std::uint32_t>(avail < byte_count ? avail : byte_count);
        std::memcpy(buffer, env->backing.data() + off, copied);
    }
    if (is_prefetch) {
        env->pending_bytes_to_report = copied;
        return 0; // returns ERROR_IO_PENDING via get_last_error
    }
    env->last_direct_transferred = copied;
    return env->direct_read_returns_pending ? 0 : 1;
}

std::int32_t mock_archive_get_overlapped(std::uint32_t file_handle,
                                         ArchiveOverlapped* overlapped,
                                         std::uint32_t* bytes_transferred,
                                         std::int32_t wait,
                                         void* user_data) {
    auto* const env = static_cast<AsyncArchiveEnv*>(user_data);
    assert(overlapped != nullptr);
    assert(bytes_transferred != nullptr);
    assert(wait == 0);
    ++env->overlapped_calls;
    if (env->next_overlapped_fails) {
        env->next_overlapped_fails = false;
        return 0;
    }
    *bytes_transferred = (file_handle == 0x2002u) ? env->pending_bytes_to_report
                                                  : env->last_direct_transferred;
    return 1;
}

std::uint32_t mock_archive_get_last_error(void* user_data) {
    return static_cast<AsyncArchiveEnv*>(user_data)->last_error_to_return;
}

void mock_archive_record_last_error(std::uint32_t error_code, void* user_data) {
    auto* const env = static_cast<AsyncArchiveEnv*>(user_data);
    env->recorded_error = error_code;
    ++env->record_error_calls;
}

void test_archive_buffer_refill() {
    AsyncArchiveEnv env{};
    env.backing.resize(32u);
    for (std::size_t i = 0; i < env.backing.size(); ++i) {
        env.backing[i] = static_cast<std::uint8_t>(0x40u + i);
    }
    env.last_error_to_return = kArchiveErrorIoPending;

    std::uint8_t prefetch_buf[64]{};
    std::uint8_t dest[64]{};
    ArchiveState state{};
    state.file_handle = 0x1001u;
    state.prefetch_file_handle = 0x2002u;
    state.overlapped.event_handle = 0x55aa1234u;
    state.file_size_low = 32u;
    state.file_size_high = 0u;
    state.prefetch_buffer = prefetch_buf;
    state.buffer_capacity = 8;

    ArchiveReader reader{};
    reader.state = &state;

    std::uint32_t last_error_slot = 0u;
    ArchiveBufferRefillHooks hooks{};
    hooks.wait_for_single_object = &mock_archive_wait;
    hooks.get_overlapped_result = &mock_archive_get_overlapped;
    hooks.read_file = &mock_archive_read_file;
    hooks.get_last_error = &mock_archive_get_last_error;
    hooks.last_error_slot = &last_error_slot;
    hooks.record_last_error = &mock_archive_record_last_error;
    hooks.user_data = &env;

    // 1. Direct read at offset 0 (8 bytes), issues async prefetch for offset 8 (8 bytes).
    const std::int32_t n1 = archive_buffer_refill(&reader, dest, 8, 0u, 0u, hooks);
    assert(n1 == 8);
    for (int i = 0; i < 8; ++i) {
        assert(dest[i] == static_cast<std::uint8_t>(0x40 + i));
    }
    assert(state.prefetch_pending == 1u);
    assert(state.prefetch_offset_low == 8u && state.prefetch_offset_high == 0u);
    assert(state.prefetch_size == 8u);
    assert(env.read_calls == 2);
    assert(env.read_handles[0] == 0x1001u && env.read_handles[1] == 0x2002u);

    // 2. Exact prefetch hit at offset 8 (6 bytes <= 8 prefetched): no direct read!
    std::memset(dest, 0, sizeof(dest));
    const int reads_before_hit = env.read_calls;
    const std::int32_t n2 = archive_buffer_refill(&reader, dest, 6, 8u, 0u, hooks);
    assert(n2 == 6);
    for (int i = 0; i < 6; ++i) {
        assert(dest[i] == static_cast<std::uint8_t>(0x48 + i));
    }
    // Only one ReadFile call (the next prefetch at offset 14).
    assert(env.read_calls == reads_before_hit + 1);
    assert(env.read_handles.back() == 0x2002u);
    assert(state.prefetch_pending == 1u && state.prefetch_offset_low == 14u);

    // 3. Partial prefetch hit at offset 14 (request 18 bytes > 8 prefetched) hits EOF (14+18=32).
    std::memset(dest, 0, sizeof(dest));
    const std::int32_t n3 = archive_buffer_refill(&reader, dest, 18, 14u, 0u, hooks);
    assert(n3 == 18);
    for (int i = 0; i < 18; ++i) {
        assert(dest[i] == static_cast<std::uint8_t>(0x40 + 14 + i));
    }
    // At EOF (next_offset == file_size), no new prefetch is issued.
    assert(state.prefetch_pending == 0u);

    // 4. Prefetch size cap at 0x20000 (128 KiB) and 64-bit offset carry.
    state.buffer_capacity = 0x40000;
    state.file_size_low = 0x1000u;
    state.file_size_high = 2u;
    env.direct_read_returns_pending = false;
    const std::int32_t n4 = archive_buffer_refill(&reader, dest, 32, 0xfffffff0u, 1u, hooks);
    assert(n4 == 0); // past backing vector, returns 0 transferred
    assert(state.prefetch_pending == 1u);
    assert(state.prefetch_offset_low == 0x10u);
    assert(state.prefetch_offset_high == 2u);
    assert(state.prefetch_size == static_cast<std::uint32_t>(kArchivePrefetchMaxBytes));
    assert(state.overlapped.offset_low == 0x10u && state.overlapped.offset_high == 2u);

    // 5. Error paths: pending overlapped failure, direct ReadFile hard error, prefetch hard error.
    env.next_overlapped_fails = true;
    env.last_error_to_return = 0x26u; // ERROR_HANDLE_EOF
    assert(archive_buffer_refill(&reader, dest, 4, 0u, 0u, hooks) == -1);
    assert(last_error_slot == 0x26u && env.recorded_error == 0x26u);
    assert(state.prefetch_pending == 0u);

    env.direct_read_hard_fails = true;
    env.last_error_to_return = 0x17u; // ERROR_CRC
    assert(archive_buffer_refill(&reader, dest, 4, 0u, 0u, hooks) == -1);
    assert(last_error_slot == 0x17u && env.recorded_error == 0x17u);
    env.direct_read_hard_fails = false;

    env.prefetch_read_hard_fails = true;
    env.last_error_to_return = 0x1du; // ERROR_WRITE_FAULT
    assert(archive_buffer_refill(&reader, dest, 4, 0u, 0u, hooks) == -1);
    assert(last_error_slot == 0x1du && env.recorded_error == 0x1du);
}

struct MockRefillEnv {
    std::vector<std::uint8_t> data;
    std::vector<std::uint64_t> requested_offsets;
    std::vector<std::int32_t> requested_counts;
    bool fail_next = false;
};

std::int32_t mock_buffered_refill(ArchiveReader* reader,
                                  std::uint8_t* destination,
                                  std::int32_t byte_count,
                                  std::uint32_t offset_low,
                                  std::uint32_t offset_high,
                                  void* user_data) {
    (void)reader;
    auto* const env = static_cast<MockRefillEnv*>(user_data);
    const std::uint64_t off = (static_cast<std::uint64_t>(offset_high) << 32u) |
                              static_cast<std::uint64_t>(offset_low);
    env->requested_offsets.push_back(off);
    env->requested_counts.push_back(byte_count);
    if (env->fail_next) {
        env->fail_next = false;
        return -1;
    }
    const std::uint64_t avail = off < env->data.size() ? env->data.size() - off : 0u;
    const std::int32_t copied =
        static_cast<std::int32_t>(avail < static_cast<std::uint64_t>(byte_count) ? avail
                                                                                  : byte_count);
    if (copied > 0) {
        std::memcpy(destination, env->data.data() + off, static_cast<std::size_t>(copied));
    }
    return copied;
}

void test_archive_buffered_read() {
    MockRefillEnv env{};
    env.data.resize(20u);
    for (std::size_t i = 0; i < env.data.size(); ++i) {
        env.data[i] = static_cast<std::uint8_t>(0xa0u + i);
    }

    std::uint8_t win_buf[8]{};
    ArchiveState state{};
    state.window_buffer = win_buf;
    state.buffer_capacity = 8;
    state.file_size_low = 20u;
    state.file_size_high = 0u;
    state.position_low = 0u;
    state.position_high = 0u;
    // Set overly wide window to test capping (win_end - win_start > buffer_capacity).
    state.window_start_low = 0u;
    state.window_end_low = 100u;
    for (int i = 0; i < 8; ++i) {
        win_buf[i] = env.data[static_cast<std::size_t>(i)];
    }

    ArchiveReader reader{};
    reader.state = &state;

    ArchiveBufferedReadHooks hooks{};
    hooks.refill_override = &mock_buffered_refill;
    hooks.user_data = &env;

    // 1. Read 5 bytes from active window (also clamps window_end to 8).
    std::uint8_t out[20]{};
    const std::int32_t r1 = archive_buffered_read(&reader, out, 5, hooks);
    assert(r1 == 5);
    assert(state.window_end_low == 8u);
    assert(state.position_low == 5u);
    assert(env.requested_offsets.empty());
    for (int i = 0; i < 5; ++i) {
        assert(out[i] == static_cast<std::uint8_t>(0xa0 + i));
    }

    // 2. Read 7 bytes spanning window end (3 from window + refill aligned to pending prefetch at 6).
    state.prefetch_pending = 1u;
    state.prefetch_offset_low = 6u;
    state.prefetch_offset_high = 0u;
    state.prefetch_size = 8u;
    const std::int32_t r2 = archive_buffered_read(&reader, out, 7, hooks);
    assert(r2 == 4); // final iteration copied 4 bytes (bytes 8..11) after 3 from old window
    assert(state.position_low == 12u);
    assert(state.last_read_pos_low == 8u);
    assert(env.requested_offsets.size() == 1u && env.requested_offsets[0] == 6u);
    assert(env.requested_counts[0] == 8);
    for (int i = 0; i < 7; ++i) {
        assert(out[i] == static_cast<std::uint8_t>(0xa0 + 5 + i));
    }

    // 3. Read remaining 8 bytes across EOF boundary (12..13 in window, then tail refill 14..19 = 6 bytes).
    state.prefetch_pending = 0u;
    const std::int32_t r3 = archive_buffered_read(&reader, out, 8, hooks);
    assert(r3 == 6);
    assert(state.position_low == 20u);
    assert(env.requested_offsets.size() == 2u && env.requested_offsets[1] == 14u);
    assert(env.requested_counts[1] == 6);
    for (int i = 0; i < 8; ++i) {
        assert(out[i] == static_cast<std::uint8_t>(0xa0 + 12 + i));
    }

    // 4. Refill error returns -1 after recording window_start.
    state.position_low = 0u;
    env.fail_next = true;
    assert(archive_buffered_read(&reader, out, 4, hooks) == -1);
    assert(state.window_start_low == 0u);

    // 5. End-to-end integration using real archive_buffer_refill (no refill_override).
    AsyncArchiveEnv async_env{};
    async_env.backing = env.data;
    async_env.last_error_to_return = kArchiveErrorIoPending;
    std::uint8_t pbuf[8]{};
    ArchiveState live_state{};
    live_state.file_handle = 0x1001u;
    live_state.prefetch_file_handle = 0x2002u;
    live_state.overlapped.event_handle = 0x55aa1234u;
    live_state.file_size_low = 20u;
    live_state.window_buffer = win_buf;
    live_state.prefetch_buffer = pbuf;
    live_state.buffer_capacity = 8;
    ArchiveReader live_reader{};
    live_reader.state = &live_state;
    ArchiveBufferedReadHooks live_hooks{};
    live_hooks.refill_hooks.wait_for_single_object = &mock_archive_wait;
    live_hooks.refill_hooks.get_overlapped_result = &mock_archive_get_overlapped;
    live_hooks.refill_hooks.read_file = &mock_archive_read_file;
    live_hooks.refill_hooks.get_last_error = &mock_archive_get_last_error;
    live_hooks.refill_hooks.user_data = &async_env;

    std::memset(out, 0, sizeof(out));
    const std::int32_t live_ret = archive_buffered_read(&live_reader, out, 16, live_hooks);
    assert(live_ret == 8);
    assert(live_state.position_low == 16u);
    for (int i = 0; i < 16; ++i) {
        assert(out[i] == static_cast<std::uint8_t>(0xa0 + i));
    }
}

struct SaveFileMockEnv {
    std::vector<std::u16string> opened_paths;
    std::vector<std::u16string> opened_modes;
    std::vector<std::u16string> attr_queries;
    std::vector<std::u16string> created_dirs;
    std::vector<std::u16string> deleted_paths;
    std::vector<std::uint32_t> write_chunks;
    std::vector<void*> allocs;
    std::vector<void*> frees;
    void* open_result = nullptr;
    std::int32_t close_result = 0;
    int close_calls = 0;
    std::uint32_t attr_result = 0x20u;
    std::u16string missing_dir_prefix;
    std::int32_t create_dir_result = 1;
    std::int32_t delete_result = 1;
    std::uint32_t short_write_after_calls = 0xffffffffu;
    bool all_written_zero = true;
};

void* mock_save_alloc(std::size_t bytes, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    void* const p = ::operator new(bytes);
    env->allocs.push_back(p);
    return p;
}

void mock_save_free(void* ptr, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    env->frees.push_back(ptr);
    ::operator delete(ptr);
}

void* mock_save_wfopen(const char16_t* path, const char16_t* mode, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    env->opened_paths.emplace_back(path);
    env->opened_modes.emplace_back(mode);
    return env->open_result;
}

std::int32_t mock_save_fclose(void* stream, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    assert(stream == env->open_result);
    ++env->close_calls;
    return env->close_result;
}

std::uint32_t mock_save_fwrite(const void* buffer,
                               std::uint32_t elem_size,
                               std::uint32_t elem_count,
                               void* stream,
                               void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    assert(elem_size == 1u);
    assert(stream == env->open_result);
    const auto* const bytes = static_cast<const std::uint8_t*>(buffer);
    for (std::uint32_t i = 0u; i < elem_count; ++i) {
        if (bytes[i] != 0u) {
            env->all_written_zero = false;
        }
    }
    env->write_chunks.push_back(elem_count);
    if (env->write_chunks.size() > env->short_write_after_calls) {
        return elem_count > 0u ? (elem_count - 1u) : 0u;
    }
    return elem_count;
}

std::uint32_t mock_save_get_attrs(const char16_t* path, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    const std::u16string p(path);
    env->attr_queries.push_back(p);
    if (!env->missing_dir_prefix.empty() && p == env->missing_dir_prefix) {
        return kSaveDeviceInvalidFileAttributes;
    }
    return env->attr_result;
}

std::int32_t mock_save_create_dir(const char16_t* path,
                                  void* security_attributes,
                                  void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    assert(security_attributes == nullptr);
    env->created_dirs.emplace_back(path);
    return env->create_dir_result;
}

std::int32_t mock_save_delete_file(const char16_t* path, void* user_data) {
    auto* const env = static_cast<SaveFileMockEnv*>(user_data);
    env->deleted_paths.emplace_back(path);
    return env->delete_result;
}

void test_save_device_exists_delete_open_create() {
    SaveFileMockEnv env{};
    SaveDeviceFileHooks hooks{};
    hooks.wfopen = &mock_save_wfopen;
    hooks.fclose = &mock_save_fclose;
    hooks.fwrite = &mock_save_fwrite;
    hooks.get_file_attributes = &mock_save_get_attrs;
    hooks.create_directory = &mock_save_create_dir;
    hooks.delete_file = &mock_save_delete_file;
    hooks.allocate_storage = &mock_save_alloc;
    hooks.delete_storage = &mock_save_free;
    hooks.user_data = &env;

    int dummy_file = 0;
    int existing_file = 1;
    SaveDevice device{};
    save_device_construct(&device);
    char16_t base_path_buf[] = u"C:\\Saves\\";
    device.first = make_heap_wide(base_path_buf, 9u, 15u);

    // 1. save_device_exists: opens with "rb", closes on hit (even when fclose fails), CP-1252 0x80 -> U+20AC.
    env.open_result = &dummy_file;
    env.close_result = -1;
    const char cp1252_name[] = {'s', 'a', 'v', 'e', '_', static_cast<char>(0x80), '.', 'd', 'a', 't', '\0'};
    assert(save_device_exists(&device, cp1252_name, hooks));
    assert(env.opened_paths.size() == 1u);
    assert(env.opened_paths[0] == std::u16string(u"C:\\Saves\\save_") + char16_t(0x20acu) + u".dat");
    assert(env.opened_modes[0] == u"rb");
    assert(env.close_calls == 1);

    env.open_result = nullptr;
    assert(!save_device_exists(&device, "missing.dat", hooks));
    assert(env.close_calls == 1);

    // 2. save_device_delete: joins path and converts Win32 BOOL.
    env.delete_result = 1;
    assert(save_device_delete(&device, "graphics.cfg", hooks));
    assert(env.deleted_paths.size() == 1u && env.deleted_paths[0] == u"C:\\Saves\\graphics.cfg");
    env.delete_result = 0;
    assert(!save_device_delete(&device, "graphics.cfg", hooks));

    // 3. save_device_open: invalid mode returns false immediately without touching device or hooks.
    device.stream = &existing_file;
    device.mode = 99u;
    const std::size_t attrs_before = env.attr_queries.size();
    assert(!save_device_open(&device, "slot0.sav", 0u, hooks));
    assert(!save_device_open(&device, "slot0.sav", 4u, hooks));
    assert(env.attr_queries.size() == attrs_before);
    assert(device.stream == &existing_file && device.mode == 99u);

    // Missing attributes returns false without touching device->stream or calling wfopen.
    env.attr_result = kSaveDeviceInvalidFileAttributes;
    assert(!save_device_open(&device, "slot0.sav", kSaveDeviceModeRead, hooks));
    assert(device.stream == &existing_file && device.mode == 99u);

    // Attributes present, wfopen fails -> overwrites device->stream with nullptr, keeps device->mode.
    env.attr_result = 0x20u;
    env.open_result = nullptr;
    assert(!save_device_open(&device, "slot0.sav", kSaveDeviceModeRead, hooks));
    assert(device.stream == nullptr && device.mode == 99u);
    assert(env.opened_modes.back() == u"rb");

    // Modes 2 and 3 use "r+b", store handle & mode without closing prior handle.
    device.stream = &existing_file;
    env.open_result = &dummy_file;
    assert(save_device_open(&device, "slot0.sav", kSaveDeviceModeUpdate, hooks));
    assert(device.stream == &dummy_file && device.mode == kSaveDeviceModeUpdate);
    assert(env.opened_modes.back() == u"r+b");
    assert(save_device_open(&device, "slot0.sav", kSaveDeviceModeReadWrite, hooks));
    assert(device.mode == kSaveDeviceModeReadWrite);
    assert(env.opened_modes.back() == u"r+b");

    // 4. save_device_create: scans index >= 2 for '\\' and '/', creates missing dir, writes 8209 zero bytes.
    env.attr_queries.clear();
    env.created_dirs.clear();
    env.write_chunks.clear();
    env.missing_dir_prefix = u"C:\\Saves\\sub/";
    env.create_dir_result = 1;
    env.open_result = &dummy_file;
    env.close_result = -1; // original still returns true on fclose error
    assert(save_device_create(&device, "sub/new.sav", 8209u, hooks));
    assert(env.attr_queries.size() == 3u);
    assert(env.attr_queries[0] == u"C:\\");
    assert(env.attr_queries[1] == u"C:\\Saves\\");
    assert(env.attr_queries[2] == u"C:\\Saves\\sub/");
    assert(env.created_dirs.size() == 1u && env.created_dirs[0] == u"C:\\Saves\\sub/");
    assert(env.opened_modes.back() == u"wb");
    assert(env.write_chunks.size() == 3u);
    assert(env.write_chunks[0] == 4096u && env.write_chunks[1] == 4096u && env.write_chunks[2] == 17u);
    assert(env.all_written_zero);

    // Zero-length create still opens & closes with 0 fwrite calls.
    env.write_chunks.clear();
    env.missing_dir_prefix.clear();
    const int closes_before_zero = env.close_calls;
    assert(save_device_create(&device, "empty.sav", 0u, hooks));
    assert(env.write_chunks.empty());
    assert(env.close_calls == closes_before_zero + 1);

    // CreateDirectoryW failure aborts before wfopen.
    env.missing_dir_prefix = u"C:\\Saves\\bad\\";
    env.create_dir_result = 0;
    const std::size_t opens_before_dir_fail = env.opened_paths.size();
    assert(!save_device_create(&device, "bad\\file.sav", 16u, hooks));
    assert(env.opened_paths.size() == opens_before_dir_fail);

    // Short fwrite closes file and returns false.
    env.missing_dir_prefix.clear();
    env.write_chunks.clear();
    env.short_write_after_calls = 1u;
    const int closes_before_short = env.close_calls;
    assert(!save_device_create(&device, "short.sav", 5000u, hooks));
    assert(env.write_chunks.size() == 2u);
    assert(env.close_calls == closes_before_short + 1);

    // Every temporary heap allocation was freed.
    assert(env.allocs.size() == env.frees.size());
}

struct SavePathMockEnv {
    std::u16string appdata_path = u"C:\\Users\\Test\\AppData\\Roaming";
    std::u16string runtime_app_name = u"RiffRacer";
    std::int32_t folder_hr = 0;
    int folder_calls = 0;
    int runtime_name_calls = 0;
    int refresh_override_calls = 0;
    std::vector<void*> allocs;
    std::vector<void*> frees;
};

void* mock_path_alloc(std::size_t bytes, void* user_data) {
    auto* const env = static_cast<SavePathMockEnv*>(user_data);
    void* const p = ::operator new(bytes);
    env->allocs.push_back(p);
    return p;
}

void mock_path_free(void* ptr, void* user_data) {
    auto* const env = static_cast<SavePathMockEnv*>(user_data);
    env->frees.push_back(ptr);
    ::operator delete(ptr);
}

std::int32_t mock_get_folder_path(void* hwnd,
                                  std::int32_t csidl,
                                  void* token,
                                  std::uint32_t flags,
                                  char16_t* buffer,
                                  void* user_data) {
    auto* const env = static_cast<SavePathMockEnv*>(user_data);
    assert(hwnd == nullptr && csidl == kSaveDeviceAppDataCsidl && token == nullptr && flags == 0u);
    ++env->folder_calls;
    if (env->folder_hr >= 0) {
        std::memcpy(buffer,
                    env->appdata_path.data(),
                    (env->appdata_path.size() + 1u) * sizeof(char16_t));
    }
    return env->folder_hr;
}

const char16_t* mock_get_runtime_app_name(void* user_data) {
    auto* const env = static_cast<SavePathMockEnv*>(user_data);
    ++env->runtime_name_calls;
    return env->runtime_app_name.c_str();
}

void mock_refresh_override(SaveDevice* device, void* user_data) {
    (void)device;
    ++static_cast<SavePathMockEnv*>(user_data)->refresh_override_calls;
}

void test_save_device_refresh_and_set_name() {
    SavePathMockEnv env{};
    SaveDevicePathHooks hooks{};
    hooks.get_folder_path = &mock_get_folder_path;
    hooks.get_runtime_app_name = &mock_get_runtime_app_name;
    hooks.allocate_storage = &mock_path_alloc;
    hooks.delete_storage = &mock_path_free;
    hooks.user_data = &env;

    SaveDevice device{};
    save_device_construct(&device);

    // 1. Negative HRESULT leaves device->first untouched.
    device.first = make_inline_wide(u"keep");
    env.folder_hr = -1;
    save_device_refresh(&device, hooks);
    assert(read_wide(device.first) == u"keep");
    assert(env.runtime_name_calls == 0);

    // 2. Success with empty device->second uses "Octane\\<runtime_app_name>\\".
    env.folder_hr = 0;
    save_device_refresh(&device, hooks);
    assert(read_wide(device.first) ==
           u"C:\\Users\\Test\\AppData\\Roaming\\Octane\\RiffRacer\\");
    assert(env.runtime_name_calls == 1);

    // 3. save_device_set_name assigns device->second and refreshes path without runtime app name.
    save_device_set_name(&device, "CustomProfileDir", hooks);
    assert(read_wide(device.second) == u"CustomProfileDir");
    assert(read_wide(device.first) ==
           u"C:\\Users\\Test\\AppData\\Roaming\\CustomProfileDir\\");
    assert(env.runtime_name_calls == 1);

    // 4. Replacing heap-backed device->second frees previous heap buffer and supports refresh_override.
    const std::size_t frees_before_replace = env.frees.size();
    hooks.refresh_override = &mock_refresh_override;
    save_device_set_name(&device, "short", hooks);
    assert(env.frees.size() == frees_before_replace + 1u);
    assert(read_wide(device.second) == u"short");
    assert(env.refresh_override_calls == 1);

    // Clean up heap strings on device via save_device_destruct.
    SaveDeviceDisposeHooks dispose_hooks{};
    dispose_hooks.delete_storage = &mock_path_free;
    dispose_hooks.user_data = &env;
    save_device_destruct(&device, dispose_hooks);
    assert(env.allocs.size() == env.frees.size());
}

struct TrackedAllocEnv {
    std::vector<void*> allocs;
    std::vector<void*> frees;
    std::vector<void*> array_frees;
};

void* tracked_alloc(std::size_t bytes, void* user_data) {
    auto* env = static_cast<TrackedAllocEnv*>(user_data);
    void* p = ::operator new(bytes, std::nothrow);
    if (p != nullptr) {
        env->allocs.push_back(p);
    }
    return p;
}

void tracked_free(void* block, void* user_data) {
    auto* env = static_cast<TrackedAllocEnv*>(user_data);
    if (block != nullptr) {
        env->frees.push_back(block);
        ::operator delete(block);
    }
}

void tracked_array_free(void* block, void* user_data) {
    auto* env = static_cast<TrackedAllocEnv*>(user_data);
    if (block != nullptr) {
        env->array_frees.push_back(block);
    }
}

void free_wide_tracked(WideStringStorage& s, TrackedAllocEnv& env) {
    if (s.capacity >= 8u && s.storage.heap_ptr != nullptr) {
        tracked_free(s.storage.heap_ptr, &env);
    }
    s.capacity = 7u;
    s.length = 0u;
    s.storage.inline_chars[0] = u'\0';
}

struct PathComposeHookEnv {
    int prepend_calls = 0;
    int move_calls = 0;
    WideStringStorage* last_prepend_suffix = nullptr;
    const WideStringStorage* last_prepend_prefix = nullptr;
    WideStringStorage* last_move_dst = nullptr;
    WideStringStorage* last_move_src = nullptr;
};

WideStringStorage* hook_path_compose_prepend(WideStringStorage* suffix,
                                             const WideStringStorage* prefix,
                                             void* user_data) {
    auto* env = static_cast<PathComposeHookEnv*>(user_data);
    ++env->prepend_calls;
    env->last_prepend_suffix = suffix;
    env->last_prepend_prefix = prefix;
    return suffix;
}

WideStringStorage* hook_path_compose_move(WideStringStorage* dst,
                                          WideStringStorage* src,
                                          void* user_data) {
    auto* env = static_cast<PathComposeHookEnv*>(user_data);
    ++env->move_calls;
    env->last_move_dst = dst;
    env->last_move_src = src;
    return wide_move_construct(dst, src);
}

void test_path_compose() {
    // 1. Null result returns nullptr safely.
    WideStringStorage prefix = make_inline_wide(u"a\\");
    WideStringStorage suffix = make_inline_wide(u"b.s");
    assert(path_compose(nullptr, &prefix, &suffix) == nullptr);

    // 2. Inline prefix + inline suffix staying inline.
    TrackedAllocEnv mem{};
    PathComposeHooks hooks{};
    hooks.allocate_storage = &tracked_alloc;
    hooks.delete_storage = &tracked_free;
    hooks.user_data = &mem;

    WideStringStorage out{};
    WideStringStorage* ret = path_compose(&out, &prefix, &suffix, hooks);
    assert(ret == &out);
    assert(read_wide(out) == u"a\\b.s");
    assert(out.capacity == 7u);
    assert(suffix.length == 0u && suffix.capacity == 7u);
    assert(mem.allocs.empty());

    // 3. Growth into heap buffer transferred to result; suffix reset to inline.
    char16_t long_prefix_buf[16] = u"C:\\Saves\\";
    WideStringStorage long_prefix = make_heap_wide(long_prefix_buf, 9u, 15u);
    WideStringStorage file_suffix = make_inline_wide(u"slot1");
    WideStringStorage heap_out{};
    assert(path_compose(&heap_out, &long_prefix, &file_suffix, hooks) == &heap_out);
    assert(read_wide(heap_out) == u"C:\\Saves\\slot1");
    assert(heap_out.capacity >= 14u);
    assert(file_suffix.capacity == 7u && file_suffix.length == 0u);
    free_wide_tracked(heap_out, mem);
    assert(mem.allocs.size() == mem.frees.size());

    // 4. Self-aliased inline prepend (prefix == suffix).
    WideStringStorage self_inline = make_inline_wide(u"ab");
    WideStringStorage self_out{};
    assert(path_compose(&self_out, &self_inline, &self_inline, hooks) == &self_out);
    assert(read_wide(self_out) == u"abab");
    assert(self_out.capacity == 7u);

    // 5. Override hooks receive exact pointers and return result.
    PathComposeHookEnv hook_env{};
    PathComposeHooks ov_hooks{};
    ov_hooks.wide_prepend_override = &hook_path_compose_prepend;
    ov_hooks.wide_move_override = &hook_path_compose_move;
    ov_hooks.user_data = &hook_env;
    WideStringStorage ov_suffix = make_inline_wide(u"xy");
    WideStringStorage ov_out{};
    assert(path_compose(&ov_out, &prefix, &ov_suffix, ov_hooks) == &ov_out);
    assert(hook_env.prepend_calls == 1 && hook_env.move_calls == 1);
    assert(hook_env.last_prepend_prefix == &prefix && hook_env.last_prepend_suffix == &ov_suffix);
    assert(hook_env.last_move_dst == &ov_out && hook_env.last_move_src == &ov_suffix);
    assert(read_wide(ov_out) == u"xy");
}

struct WideAppendMoveHookEnv {
    int append_calls = 0;
    int move_calls = 0;
    std::uint32_t last_len = 0;
};

WideStringStorage* hook_append_override(WideStringStorage* target,
                                        const char16_t*,
                                        std::uint32_t count,
                                        void* user_data) {
    auto* env = static_cast<WideAppendMoveHookEnv*>(user_data);
    ++env->append_calls;
    env->last_len = count;
    return target;
}

WideStringStorage* hook_append_move_override(WideStringStorage* dst,
                                             WideStringStorage* src,
                                             void* user_data) {
    auto* env = static_cast<WideAppendMoveHookEnv*>(user_data);
    ++env->move_calls;
    return wide_move_construct(dst, src);
}

void test_append_terminated_wide_and_move() {
    assert(append_terminated_wide_and_move(nullptr, nullptr, u"abc") == nullptr);

    TrackedAllocEnv mem{};
    WideAppendMoveHooks hooks{};
    hooks.allocate_storage = &tracked_alloc;
    hooks.delete_storage = &tracked_free;
    hooks.user_data = &mem;

    // 1. Empty suffix leaves prefix intact and moves into result.
    WideStringStorage p1 = make_inline_wide(u"abc");
    WideStringStorage r1{};
    assert(append_terminated_wide_and_move(&r1, &p1, u"", hooks) == &r1);
    assert(read_wide(r1) == u"abc");
    assert(p1.length == 0u && p1.capacity == 7u);

    // 2. Inline + short suffix staying inline.
    WideStringStorage p2 = make_inline_wide(u"foo");
    WideStringStorage r2{};
    assert(append_terminated_wide_and_move(&r2, &p2, u"bar", hooks) == &r2);
    assert(read_wide(r2) == u"foobar");
    assert(r2.capacity == 7u);

    // 3. Growth into heap matching vfs_secondary_loader corrupt-pack message.
    WideStringStorage p3 = make_inline_wide(u"'vfs1");
    WideStringStorage r3{};
    assert(append_terminated_wide_and_move(&r3, &p3, u".dat' is corrupt!", hooks) == &r3);
    assert(read_wide(r3) == u"'vfs1.dat' is corrupt!");
    assert(r3.capacity >= 22u);
    assert(p3.capacity == 7u && p3.length == 0u);
    free_wide_tracked(r3, mem);
    assert(mem.allocs.size() == mem.frees.size());

    // 4. Hook overrides observe exact scanned UTF-16 length (including empty and non-empty).
    WideAppendMoveHookEnv env{};
    WideAppendMoveHooks ov{};
    ov.wide_append_override = &hook_append_override;
    ov.wide_move_override = &hook_append_move_override;
    ov.user_data = &env;
    WideStringStorage p4 = make_inline_wide(u"z");
    WideStringStorage r4{};
    assert(append_terminated_wide_and_move(&r4, &p4, u"' is corrupt!", ov) == &r4);
    assert(env.append_calls == 1 && env.move_calls == 1 && env.last_len == 13u);

    WideStringStorage p5 = make_inline_wide(u"w");
    WideStringStorage r5{};
    assert(append_terminated_wide_and_move(&r5, &p5, nullptr, ov) == &r5);
    assert(env.append_calls == 2 && env.move_calls == 2 && env.last_len == 0u);
}

struct DirPathHookEnv {
    int reserve_calls = 0;
    std::uint32_t last_reserve_target = 0;
    bool last_reserve_trim = false;
    int append_str_calls = 0;
    std::uint32_t last_str_offset = 0;
    std::uint32_t last_str_count = 0;
    int append_ptr_calls = 0;
    std::uint32_t last_ptr_len = 0;
};

bool hook_dir_path_reserve(WideStringStorage* text,
                           std::uint32_t target,
                           bool trim,
                           void* user_data) {
    auto* env = static_cast<DirPathHookEnv*>(user_data);
    ++env->reserve_calls;
    env->last_reserve_target = target;
    env->last_reserve_trim = trim;
    text->storage.inline_chars[0] = u'X'; // verify caller NUL-terminates on true
    return true;
}

WideStringStorage* hook_dir_path_append_str(WideStringStorage* target,
                                            const WideStringStorage*,
                                            std::uint32_t offset,
                                            std::uint32_t count,
                                            void* user_data) {
    auto* env = static_cast<DirPathHookEnv*>(user_data);
    ++env->append_str_calls;
    env->last_str_offset = offset;
    env->last_str_count = count;
    return target;
}

WideStringStorage* hook_dir_path_append_ptr(WideStringStorage* target,
                                            const char16_t*,
                                            std::uint32_t count,
                                            void* user_data) {
    auto* env = static_cast<DirPathHookEnv*>(user_data);
    ++env->append_ptr_calls;
    env->last_ptr_len = count;
    return target;
}

void test_vfs_directory_path_construct() {
    assert(vfs_directory_path_construct(nullptr, nullptr, u".dat") == nullptr);

    TrackedAllocEnv mem{};
    VfsDirectoryPathHooks hooks{};
    hooks.allocate_storage = &tracked_alloc;
    hooks.delete_storage = &tracked_free;
    hooks.user_data = &mem;

    // 1. Short result stays inline (no heap allocation).
    WideStringStorage short_prefix = make_inline_wide(u"d\\");
    WideStringStorage out_inline{};
    assert(vfs_directory_path_construct(&out_inline, &short_prefix, u"vfs", hooks) == &out_inline);
    assert(read_wide(out_inline) == u"d\\vfs");
    assert(out_inline.capacity == 7u);
    assert(mem.allocs.empty());

    // 2. Long result pre-reserves once and concatenates prefix + suffix.
    char16_t base_buf[24] = u"C:\\RiffRacer\\";
    WideStringStorage long_prefix = make_heap_wide(base_buf, 13u, 15u);
    WideStringStorage out_heap{};
    assert(vfs_directory_path_construct(&out_heap, &long_prefix, u"vfs1a", hooks) == &out_heap);
    assert(read_wide(out_heap) == u"C:\\RiffRacer\\vfs1a");
    assert(mem.allocs.size() == 1u);
    free_wide_tracked(out_heap, mem);
    assert(mem.allocs.size() == mem.frees.size());

    // 3. Explicit hooks observe exact reserve(total, true) and append arguments.
    DirPathHookEnv env{};
    VfsDirectoryPathHooks ov{};
    ov.wide_reserve_override = &hook_dir_path_reserve;
    ov.wide_append_string_override = &hook_dir_path_append_str;
    ov.wide_append_pointer_override = &hook_dir_path_append_ptr;
    ov.user_data = &env;
    WideStringStorage out_ov{};
    assert(vfs_directory_path_construct(&out_ov, &long_prefix, u".dat", ov) == &out_ov);
    assert(env.reserve_calls == 1 && env.last_reserve_target == 17u && env.last_reserve_trim);
    assert(out_ov.storage.inline_chars[0] == u'\0');
    assert(env.append_str_calls == 1 && env.last_str_offset == 0u &&
           env.last_str_count == 0xffffffffu);
    assert(env.append_ptr_calls == 1 && env.last_ptr_len == 4u);
}

struct MockFindEntry {
    std::uint32_t attrs;
    std::u16string name;
};

struct MockFindEnv {
    TrackedAllocEnv mem{};
    std::vector<MockFindEntry> entries;
    std::size_t cursor = 0;
    std::u16string last_pattern;
    bool return_invalid = false;
    int close_calls = 0;
};

void copy_u16_to_find_data(const MockFindEntry& entry, VfsFindData* out) {
    out->file_attributes = entry.attrs;
    std::memset(out->file_name, 0, sizeof(out->file_name));
    const std::size_t n = entry.name.size() < 259u ? entry.name.size() : 259u;
    for (std::size_t i = 0u; i < n; ++i) {
        out->file_name[i] = entry.name[i];
    }
    out->file_name[n] = u'\0';
}

std::uint32_t mock_find_first(const char16_t* pattern, VfsFindData* find_data, void* user_data) {
    auto* env = static_cast<MockFindEnv*>(user_data);
    env->last_pattern = pattern != nullptr ? std::u16string(pattern) : std::u16string();
    if (env->return_invalid || env->entries.empty()) {
        return kVfsInvalidFindHandle;
    }
    env->cursor = 0u;
    copy_u16_to_find_data(env->entries[0u], find_data);
    return 42u;
}

std::int32_t mock_find_next(std::uint32_t handle, VfsFindData* find_data, void* user_data) {
    auto* env = static_cast<MockFindEnv*>(user_data);
    assert(handle == 42u);
    ++env->cursor;
    if (env->cursor >= env->entries.size()) {
        return 0;
    }
    copy_u16_to_find_data(env->entries[env->cursor], find_data);
    return 1;
}

std::int32_t mock_find_close(std::uint32_t handle, void* user_data) {
    auto* env = static_cast<MockFindEnv*>(user_data);
    assert(handle == 42u);
    ++env->close_calls;
    return 1;
}

void* mock_find_alloc(std::size_t bytes, void* user_data) {
    auto* env = static_cast<MockFindEnv*>(user_data);
    return tracked_alloc(bytes, &env->mem);
}

void mock_find_free(void* block, void* user_data) {
    auto* env = static_cast<MockFindEnv*>(user_data);
    tracked_free(block, &env->mem);
}

void test_vfs_directory_discover() {
    MockFindEnv env{};
    VfsDirectoryDiscoverHooks hooks{};
    hooks.find_first_file = &mock_find_first;
    hooks.find_next_file = &mock_find_next;
    hooks.find_close = &mock_find_close;
    hooks.allocate_storage = &mock_find_alloc;
    hooks.delete_storage = &mock_find_free;
    hooks.user_data = &env;

    char16_t base_buf[16] = u"C:\\Game\\";
    WideStringStorage base_dir = make_heap_wide(base_buf, 8u, 15u);

    // 1. Invalid handle produces empty vector and cleans up pattern.
    env.return_invalid = true;
    VfsDirectoryRecordVector out{};
    vfs_directory_discover(&base_dir, &out, hooks);
    assert(env.last_pattern == u"C:\\Game\\vfs*.dat");
    assert(out.begin == nullptr && out.end == nullptr);
    assert(env.close_calls == 0);
    assert(env.mem.allocs.size() == env.mem.frees.size());

    // 2. Mixed valid, skipped, uppercase/lowercase hex, and base vfs.dat.
    env.return_invalid = false;
    env.entries = {
        {kVfsFileAttributeDirectory, u"vfs9.dat"},  // directory -> skip
        {0u, u"vfsnodot"},                          // no '.' -> skip
        {0u, u"ab.dat"},                            // stem len 2 < 3 -> skip
        {0u, u"vfs.dat"},                           // base pack -> 0xffffffff then rewritten to 0
        {0u, u"vfs1F.dat"},                         // 0x1f
        {0u, u"vfs0.dat"},                          // parsed_index == 0 -> skip
        {0u, u"vfs000.dat"},                        // parsed_index == 0 -> skip
        {0u, u"vfs1g.dat"},                         // invalid hex -> skip
        {0u, u"vfs12345678.dat"},                   // 8 hex digits > 7 -> skip
        {0u, u"vfs2.dat"},                          // 0x2
        {0u, u"vfs0a.dat"},                         // 0xa
        {0u, u"vfs1234567.dat"},                    // max 7 hex digits = 0x1234567
    };
    vfs_directory_discover(&base_dir, &out, hooks);
    assert(env.close_calls == 1);
    const std::size_t count = static_cast<std::size_t>(out.end - out.begin);
    assert(count == 5u);
    assert(out.begin[0].index == 0x2u && read_wide(out.begin[0].path) == u"C:\\Game\\vfs2");
    assert(out.begin[1].index == 0xau && read_wide(out.begin[1].path) == u"C:\\Game\\vfs0a");
    assert(out.begin[2].index == 0x1fu && read_wide(out.begin[2].path) == u"C:\\Game\\vfs1F");
    assert(out.begin[3].index == 0x1234567u &&
           read_wide(out.begin[3].path) == u"C:\\Game\\vfs1234567");
    assert(out.begin[4].index == 0u && read_wide(out.begin[4].path) == u"C:\\Game\\vfs");

    // Clean up discovered vector and verify balanced allocations.
    DirectoryRecordDestroyHooks dh{&mock_find_free, &env};
    destroy_directory_records(out.begin, out.end, dh);
    mock_find_free(out.begin, &env);
    assert(env.mem.allocs.size() == env.mem.frees.size());
}

struct SecondaryLoaderTestEnv {
    TrackedAllocEnv mem{};
    MockFindEnv find_env{};
    std::vector<std::u16string> loaded_dat_paths;
    std::vector<std::u16string> opened_zip_paths;
    std::vector<std::uint32_t> closed_handles;
    std::vector<void*> freed_vfs_ptrs;
    std::vector<ArchiveIndex*> disposed_indices;
    int length_error_calls = 0;
    std::string last_length_error;
    std::uint32_t next_handle = 100u;
    std::uint32_t open_call_for_patch3 = 0u;
    bool fail_verify_patch2 = false;
    bool fail_open_second_patch3 = false;
    bool fail_header_patch35 = false;
};

void* sec_alloc(std::size_t bytes, void* user_data) {
    return tracked_alloc(bytes, &static_cast<SecondaryLoaderTestEnv*>(user_data)->mem);
}

void sec_free(void* ptr, void* user_data) {
    tracked_free(ptr, &static_cast<SecondaryLoaderTestEnv*>(user_data)->mem);
}

void sec_array_free(void* ptr, void* user_data) {
    tracked_array_free(ptr, &static_cast<SecondaryLoaderTestEnv*>(user_data)->mem);
}

std::int32_t sec_close_handle(std::uint32_t handle, void* user_data) {
    static_cast<SecondaryLoaderTestEnv*>(user_data)->closed_handles.push_back(handle);
    return 1;
}

void sec_vfs_free(void* ptr, void* user_data) {
    auto* env = static_cast<SecondaryLoaderTestEnv*>(user_data);
    if (ptr != nullptr) {
        env->freed_vfs_ptrs.push_back(ptr);
        tracked_free(ptr, &env->mem);
    }
}

bool sec_load_dat_header(VfsSecondaryManager*,
                         SecondaryMountRecord* mount,
                         const WideStringStorage* dat_path,
                         void* user_data) {
    auto* env = static_cast<SecondaryLoaderTestEnv*>(user_data);
    env->loaded_dat_paths.push_back(read_wide(*dat_path));
    if (env->fail_header_patch35 && mount->patch_index == 35u) {
        return false;
    }
    void* raw_idx = tracked_alloc(sizeof(ArchiveIndex), &env->mem);
    auto* idx = new (raw_idx) ArchiveIndex{};
    idx->names = reinterpret_cast<const char*>(static_cast<std::uintptr_t>(0x1111u));
    idx->records = reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(0x2222u));
    idx->entries = reinterpret_cast<ArchiveEntry*>(static_cast<std::uintptr_t>(0x3333u));
    mount->index = idx;
    mount->expected_sum = 0x1000u + mount->patch_index;
    return true;
}

VfsRecord* sec_open_archive(const char16_t* zip_path, void* user_data) {
    auto* env = static_cast<SecondaryLoaderTestEnv*>(user_data);
    const std::u16string zp(zip_path);
    env->opened_zip_paths.push_back(zp);
    if (env->fail_open_second_patch3 && zp.find(u"vfs3.zip") != std::u16string::npos) {
        ++env->open_call_for_patch3;
        if (env->open_call_for_patch3 == 2u) {
            return nullptr;
        }
    }
    auto* rec = new (tracked_alloc(sizeof(VfsRecord), &env->mem)) VfsRecord{};
    auto* inner = new (tracked_alloc(sizeof(VfsRecordInner), &env->mem)) VfsRecordInner{};
    inner->file_handle = env->next_handle++;
    inner->secondary_handle = env->next_handle++;
    rec->inner = inner;
    return rec;
}

bool sec_verify_mount(SecondaryMountRecord* mount, void* user_data) {
    auto* env = static_cast<SecondaryLoaderTestEnv*>(user_data);
    if (env->fail_verify_patch2 && mount->patch_index == 2u) {
        return false;
    }
    return true;
}

void sec_length_error(const char* msg, void* user_data) {
    auto* env = static_cast<SecondaryLoaderTestEnv*>(user_data);
    ++env->length_error_calls;
    env->last_length_error = msg != nullptr ? msg : "";
}

void test_vfs_secondary_loader() {
    SecondaryLoaderTestEnv env{};
    env.fail_verify_patch2 = true;
    env.fail_open_second_patch3 = true;
    env.fail_header_patch35 = true;
    env.find_env.entries = {
        {0u, u"vfs.dat"},   // patch 0 -> succeeds
        {0u, u"vfs2.dat"},  // patch 2 -> verify fails -> corrupt + bit 2
        {0u, u"vfs3.dat"},  // patch 3 -> second open fails -> corrupt + bit 3
        {0u, u"vfs10.dat"}, // patch 16 -> succeeds
        {0u, u"vfs23.dat"}, // patch 35 -> header fails -> bit 35 (word 1, bit 3)
    };

    VfsSecondaryLoaderHooks hooks{};
    // Route discovery through unified adapter so all allocations share env.mem.
    struct UnifiedEnv {
        SecondaryLoaderTestEnv* sec = nullptr;
    } unified{&env};
    hooks.discover_hooks.find_first_file = [](const char16_t* pat, VfsFindData* fd, void* ud) {
        return mock_find_first(pat, fd, &static_cast<UnifiedEnv*>(ud)->sec->find_env);
    };
    hooks.discover_hooks.find_next_file = [](std::uint32_t h, VfsFindData* fd, void* ud) {
        return mock_find_next(h, fd, &static_cast<UnifiedEnv*>(ud)->sec->find_env);
    };
    hooks.discover_hooks.find_close = [](std::uint32_t h, void* ud) {
        return mock_find_close(h, &static_cast<UnifiedEnv*>(ud)->sec->find_env);
    };
    hooks.discover_hooks.allocate_storage = [](std::size_t n, void* ud) {
        return sec_alloc(n, static_cast<UnifiedEnv*>(ud)->sec);
    };
    hooks.discover_hooks.delete_storage = [](void* p, void* ud) {
        sec_free(p, static_cast<UnifiedEnv*>(ud)->sec);
    };
    hooks.discover_hooks.user_data = &unified;
    hooks.load_dat_header = &sec_load_dat_header;
    hooks.open_archive_record = &sec_open_archive;
    hooks.verify_mount = &sec_verify_mount;
    hooks.on_length_error = &sec_length_error;
    hooks.vfs_hooks.close_handle = &sec_close_handle;
    hooks.vfs_hooks.free_storage = &sec_vfs_free;
    hooks.vfs_hooks.user_data = &env;
    hooks.allocate_storage = &sec_alloc;
    hooks.delete_storage = &sec_free;
    hooks.delete_array_storage = &sec_array_free;
    hooks.user_data = &env;

    VfsSecondaryManager manager{};
    char16_t base_buf[16] = u"C:\\Data\\";
    WideStringStorage base_dir = make_heap_wide(base_buf, 8u, 15u);

    vfs_secondary_loader(&manager, &base_dir, hooks);

    // Mounted packs sorted descending by patch_index: [16, 0].
    const std::size_t mounted = static_cast<std::size_t>(manager.mounts.end - manager.mounts.begin);
    assert(mounted == 2u);
    assert(manager.mounts.begin[0].patch_index == 16u);
    assert(manager.mounts.begin[1].patch_index == 0u);

    // Failed bitmap has bits 2, 3, and 35 (word 0: (1<<2)|(1<<3), word 1: (1<<3)).
    assert(manager.failed_bitmap.word_count == 2u);
    assert(manager.failed_bitmap.bit_count == 36u);
    assert(manager.failed_bitmap.words[0] == ((1u << 2u) | (1u << 3u)));
    assert(manager.failed_bitmap.words[1] == (1u << 3u));

    // Error message holds last corrupt pack (patch 3 failed after patch 2, patch 35 was header failure).
    assert(read_wide(manager.error_message) == u"'C:\\Data\\vfs3.dat' is corrupt!");

    // Patch 2 (verify fail) closed 2 records (4 handles), patch 3 (partial open) closed 1 record (2 handles).
    assert(env.closed_handles.size() == 6u);
    // Two corrupt packs each freed 3 array pointers (names, records, entries).
    assert(env.mem.array_frees.size() == 6u);

    // Clean up remaining live mounts, error_message, and failed_bitmap.
    for (std::size_t i = 0u; i < mounted; ++i) {
        (void)dispose_record(manager.mounts.begin[i].secondary_record, hooks.vfs_hooks);
        (void)dispose_record(manager.mounts.begin[i].primary_record, hooks.vfs_hooks);
        sec_free(manager.mounts.begin[i].index, &env);
    }
    sec_free(manager.mounts.begin, &env);
    sec_free(manager.failed_bitmap.words, &env);
    free_wide_tracked(manager.error_message, env.mem);
    assert(env.mem.allocs.size() == env.mem.frees.size());

    // Length-error guard when mounts + discovered > kVfsMountVectorMaxCapacity.
    VfsSecondaryManager overflow_mgr{};
    auto* fake_base = reinterpret_cast<SecondaryMountRecord*>(static_cast<std::uintptr_t>(0x1000u));
    overflow_mgr.mounts.begin = fake_base;
    overflow_mgr.mounts.end = fake_base + kVfsMountVectorMaxCapacity;
    overflow_mgr.mounts.capacity_end = fake_base + kVfsMountVectorMaxCapacity;
    vfs_secondary_loader(&overflow_mgr, &base_dir, hooks);
    assert(env.length_error_calls == 1);
    assert(env.last_length_error == "vector<T> too long");
    assert(env.mem.allocs.size() == env.mem.frees.size());
}

struct OpQueueTestEnv {
    TrackedAllocEnv mem{};
    VfsOperationQueue* queue = nullptr;
    std::vector<void*> ticked;
    std::vector<std::uint8_t> iterating_during_tick;
    std::vector<void*> started;
    int length_error_calls = 0;
    std::string last_length_error;
};

void mock_tick_task(void* task, void* user_data) {
    auto* env = static_cast<OpQueueTestEnv*>(user_data);
    env->ticked.push_back(task);
    env->iterating_during_tick.push_back(env->queue->iterating);
}

void mock_start_task(void* task, void* user_data) {
    auto* env = static_cast<OpQueueTestEnv*>(user_data);
    env->started.push_back(task);
}

void mock_queue_length_error(const char* message, void* user_data) {
    auto* env = static_cast<OpQueueTestEnv*>(user_data);
    ++env->length_error_calls;
    env->last_length_error = message != nullptr ? message : "";
}

void* mock_queue_alloc(std::size_t bytes, void* user_data) {
    return tracked_alloc(bytes, &static_cast<OpQueueTestEnv*>(user_data)->mem);
}

void mock_queue_free(void* ptr, void* user_data) {
    tracked_free(ptr, &static_cast<OpQueueTestEnv*>(user_data)->mem);
}

void test_vfs_update_operation_queue() {
    assert(!vfs_update_operation_queue(nullptr));

    int t1 = 1, t2 = 2, t3 = 3, t4 = 4, t5 = 5;
    VfsOperationQueue queue{};
    OpQueueTestEnv env{};
    env.queue = &queue;

    VfsOperationQueueHooks hooks{};
    hooks.on_tick_task = &mock_tick_task;
    hooks.on_start_task = &mock_start_task;
    hooks.on_length_error = &mock_queue_length_error;
    hooks.allocate_storage = &mock_queue_alloc;
    hooks.delete_storage = &mock_queue_free;
    hooks.user_data = &env;

    // 1. Seed initial active [t1, t2], pending_add [t3, t4], pending_remove [t1], priority_task = t4.
    void** initial_active = static_cast<void**>(mock_queue_alloc(2u * sizeof(void*), &env));
    initial_active[0] = &t1;
    initial_active[1] = &t2;
    queue.active.begin = initial_active;
    queue.active.end = initial_active + 2;
    queue.active.capacity_end = initial_active + 2;

    void* add_buf[2] = {&t3, &t4};
    queue.pending_add.begin = add_buf;
    queue.pending_add.end = add_buf + 2;
    queue.pending_add.capacity_end = add_buf + 2;

    void* rem_buf[2] = {&t1, &t5}; // t5 not present -> ignored
    queue.pending_remove.begin = rem_buf;
    queue.pending_remove.end = rem_buf + 2;
    queue.pending_remove.capacity_end = rem_buf + 2;

    queue.priority_task = &t4;

    assert(vfs_update_operation_queue(&queue, hooks));
    // Iterating guard was 1 during ticks and 0 afterward.
    assert(queue.iterating == 0u);
    assert(env.ticked.size() == 2u && env.ticked[0] == &t1 && env.ticked[1] == &t2);
    assert(env.iterating_during_tick.size() == 2u && env.iterating_during_tick[0] == 1u &&
           env.iterating_during_tick[1] == 1u);
    // Queues drained and priority cleared.
    assert(queue.pending_add.end == queue.pending_add.begin);
    assert(queue.pending_remove.end == queue.pending_remove.begin);
    assert(queue.priority_task == nullptr);
    // Resulting active order: t4 promoted to front, then [t2, t3].
    const std::size_t active_n = static_cast<std::size_t>(queue.active.end - queue.active.begin);
    assert(active_n == 3u);
    assert(queue.active.begin[0] == &t4);
    assert(queue.active.begin[1] == &t2);
    assert(queue.active.begin[2] == &t3);
    // Front task started because current_task was null.
    assert(queue.current_task == &t4);
    assert(env.started.size() == 1u && env.started[0] == &t4);

    // 2. Second update with non-null current_task and brand-new priority_task = t5:
    //    inserts t5 at front without restarting current_task.
    queue.priority_task = &t5;
    assert(vfs_update_operation_queue(&queue, hooks));
    assert(static_cast<std::size_t>(queue.active.end - queue.active.begin) == 4u);
    assert(queue.active.begin[0] == &t5);
    assert(queue.active.begin[1] == &t4);
    assert(queue.current_task == &t4);
    assert(env.started.size() == 1u);

    // 3. Duplicate element removal erases only first occurrence.
    void* dup_add[1] = {&t2};
    queue.pending_add.begin = dup_add;
    queue.pending_add.end = dup_add + 1;
    void* dup_rem[1] = {&t2};
    queue.pending_remove.begin = dup_rem;
    queue.pending_remove.end = dup_rem + 1;
    assert(vfs_update_operation_queue(&queue, hooks));
    // Active was [t5, t4, t2, t3] -> +t2 -> [t5, t4, t2, t3, t2] -> erase first t2 -> [t5, t4, t3, t2].
    assert(static_cast<std::size_t>(queue.active.end - queue.active.begin) == 4u);
    assert(queue.active.begin[0] == &t5 && queue.active.begin[1] == &t4 &&
           queue.active.begin[2] == &t3 && queue.active.begin[3] == &t2);

    mock_queue_free(queue.active.begin, &env);
    assert(env.mem.allocs.size() == env.mem.frees.size());

    // 4. Max-capacity length guard triggers "vectorfast<T> too long".
    VfsOperationQueue full_q{};
    auto* fake_vec = reinterpret_cast<void**>(static_cast<std::uintptr_t>(0x1000u));
    full_q.active.begin = fake_vec;
    full_q.active.end = fake_vec + kVfsPointerVectorMaxCapacity;
    full_q.active.capacity_end = fake_vec + kVfsPointerVectorMaxCapacity;
    void* one_add[1] = {&t1};
    full_q.pending_add.begin = one_add;
    full_q.pending_add.end = one_add + 1;
    VfsOperationQueueHooks guard_hooks{};
    guard_hooks.on_length_error = &mock_queue_length_error;
    guard_hooks.user_data = &env;
    assert(!vfs_update_operation_queue(&full_q, guard_hooks));
    assert(env.length_error_calls == 1);
    assert(env.last_length_error == "vectorfast<T> too long");
}

} // namespace

int main() {
    test_inflate_end_errors_and_reload();
    test_release_storage_null_and_flag_reload();
    test_dispose_record_end_to_end();
    test_directory_record_construct();
    test_save_device_dispose();
    test_save_device_read_and_write();
    test_save_device_construct();
    test_save_device_close();
    test_save_device_size();
    test_archive_component_lookup();
    test_archive_index_lookup();
    test_mounted_archive_search();
    test_archive_read_le16_and_le32();
    test_archive_central_record_read();
    test_archive_member_verify();
    test_archive_member_copy_range_48a350();
    test_normalize_narrow_path_slashes();
    test_select_directory_record_growth_capacity();
    test_swap_16_bytes_u16_and_wide_string_buffers();
    test_destroy_and_move_directory_records();
    test_rotate_directory_records();
    test_directory_record_vector_lifecycle();
    test_reallocate_archive_member_vector();
    test_archive_buffer_refill();
    test_archive_buffered_read();
    test_save_device_exists_delete_open_create();
    test_save_device_refresh_and_set_name();
    test_path_compose();
    test_append_terminated_wide_and_move();
    test_vfs_directory_path_construct();
    test_vfs_directory_discover();
    test_vfs_secondary_loader();
    test_vfs_update_operation_queue();
    std::printf("PASS: test-vfs\n");
    return 0;
}
