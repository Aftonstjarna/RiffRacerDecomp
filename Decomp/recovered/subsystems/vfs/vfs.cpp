#include "vfs.hpp"

#include <cstring>

namespace rr::recovered::vfs {

namespace {

void destroy_wide_string(WideStringStorage& text, const SaveDeviceDisposeHooks& hooks) {
    if (text.capacity >= 8u && hooks.delete_storage != nullptr) {
        hooks.delete_storage(text.storage.heap_ptr, hooks.user_data);
    }
    text.capacity = 7u;
    text.length = 0u;
    text.storage.inline_chars[0] = u'\0';
}

} // namespace

int inflate_end(ZStream* stream) {
    if (stream == nullptr || stream->state == nullptr || stream->zfree == nullptr) {
        return kZStreamError;
    }

    InflateState* const initial_state = stream->state;
    if (initial_state->window != nullptr) {
        stream->zfree(stream->opaque, initial_state->window);
    }

    // Reload zfree, opaque, and state because the window free callback may mutate stream.
    ZFreeFn const zfree = stream->zfree;
    void* const opaque = stream->opaque;
    InflateState* const state = stream->state;
    zfree(opaque, state);
    stream->state = nullptr;
    return kZStreamOk;
}

std::int32_t release_storage(VfsRecord* record, const VfsHooks& hooks) {
    if (record == nullptr || record->storage == nullptr) {
        return kVfsNullError;
    }

    VfsRecordStorage* const storage = record->storage;
    if (hooks.free_storage != nullptr) {
        hooks.free_storage(storage->buffer, hooks.user_data);
    }
    storage->buffer = nullptr;

    // Reload inflate_initialized after freeing the compressed buffer.
    if (storage->inflate_initialized != 0u) {
        InflateEndFn const end_fn =
            hooks.inflate_end_override != nullptr ? hooks.inflate_end_override : &inflate_end;
        end_fn(&storage->stream);
    }
    storage->inflate_initialized = 0u;

    if (hooks.free_storage != nullptr) {
        hooks.free_storage(storage, hooks.user_data);
    }
    record->storage = nullptr;
    return kVfsOk;
}

std::int32_t dispose_record(VfsRecord* record, const VfsHooks& hooks) {
    if (record == nullptr) {
        return kVfsNullError;
    }

    if (record->storage != nullptr) {
        release_storage(record, hooks);
    }

    VfsRecordInner* const inner = record->inner;
    if (hooks.close_handle != nullptr) {
        hooks.close_handle(inner->secondary_handle, hooks.user_data);
        hooks.close_handle(inner->file_handle, hooks.user_data);
    }

    if (hooks.free_storage != nullptr) {
        hooks.free_storage(inner->buffer_6c, hooks.user_data);
        hooks.free_storage(inner->buffer_70, hooks.user_data);
        hooks.free_storage(inner, hooks.user_data);
        hooks.free_storage(record, hooks.user_data);
    }
    return kVfsOk;
}

WideStringStorage* wide_move_construct(WideStringStorage* dst, WideStringStorage* src) {
    if (dst == nullptr || src == nullptr) {
        return dst;
    }

    dst->capacity = 7u;
    dst->length = 0u;
    dst->storage.inline_chars[0] = u'\0';

    if (src->capacity < 8u) {
        const std::uint32_t units = src->length + 1u;
        const std::uint32_t byte_count = units * 2u;
        if (units != 0u && byte_count != 0u && units <= 8u) {
            std::memmove(dst->storage.inline_chars,
                         src->storage.inline_chars,
                         static_cast<std::size_t>(byte_count));
        }
    } else {
        dst->storage.heap_ptr = src->storage.heap_ptr;
        src->storage.heap_ptr = nullptr;
    }

    dst->length = src->length;
    dst->capacity = src->capacity;
    src->capacity = 7u;
    src->length = 0u;
    src->storage.inline_chars[0] = u'\0';
    return dst;
}

VfsDirectoryRecord* construct_directory_record(VfsDirectoryRecord* record,
                                               const std::uint32_t* entry_index,
                                               WideStringStorage* source_path,
                                               const DirectoryRecordHooks& hooks) {
    if (record == nullptr || entry_index == nullptr || source_path == nullptr) {
        return nullptr;
    }

    record->index = *entry_index;
    if (hooks.wide_move_override != nullptr) {
        hooks.wide_move_override(&record->path, source_path, hooks.user_data);
    } else {
        wide_move_construct(&record->path, source_path);
    }
    return record;
}

void save_device_destruct(SaveDevice* device, const SaveDeviceDisposeHooks& hooks) {
    if (device == nullptr) {
        return;
    }

    device->primary_vtable = kWsSaveDevicePrimaryVtable;
    device->secondary_vtable = kWsSaveDeviceSecondaryVtable;
    destroy_wide_string(device->second, hooks);
    destroy_wide_string(device->first, hooks);
    device->primary_vtable = kElSaveDeviceVtable;
}

SaveDevice* save_device_dispose(SaveDevice* device,
                                std::uint32_t flags,
                                const SaveDeviceDisposeHooks& hooks) {
    if (device == nullptr) {
        return nullptr;
    }

    if (hooks.destruct_override != nullptr) {
        hooks.destruct_override(device, hooks.user_data);
    } else {
        save_device_destruct(device, hooks);
    }

    if ((flags & 1u) != 0u && hooks.delete_storage != nullptr) {
        hooks.delete_storage(device, hooks.user_data);
    }
    return device;
}

bool save_device_read(SaveDevice* device,
                      std::int32_t offset,
                      void* buffer,
                      std::uint32_t byte_count,
                      std::uint32_t* bytes_read,
                      const SaveDeviceIoHooks& hooks) {
    if (device == nullptr || device->stream == nullptr || hooks.seek == nullptr ||
        hooks.read == nullptr || hooks.error == nullptr) {
        if (bytes_read != nullptr) {
            *bytes_read = 0u;
        }
        return false;
    }

    if (hooks.seek(device->stream, offset, 0, hooks.user_data) != 0) {
        if (bytes_read != nullptr) {
            *bytes_read = 0u;
        }
        return false;
    }

    // Reload device->stream across callbacks (seek / read) as in 0x535d80.
    const std::uint32_t read_count =
        hooks.read(buffer, 1u, byte_count, device->stream, hooks.user_data);
    if (bytes_read != nullptr) {
        *bytes_read = read_count;
    }
    return hooks.error(device->stream, hooks.user_data) == 0;
}

bool save_device_write(SaveDevice* device,
                       std::int32_t offset,
                       const void* buffer,
                       std::uint32_t byte_count,
                       const SaveDeviceIoHooks& hooks) {
    if (device == nullptr || device->stream == nullptr || hooks.seek == nullptr ||
        hooks.write == nullptr) {
        return false;
    }

    if (hooks.seek(device->stream, offset, 0, hooks.user_data) != 0) {
        return false;
    }

    // Reload device->stream after seek as in 0x535de0.
    const std::uint32_t written =
        hooks.write(buffer, 1u, byte_count, device->stream, hooks.user_data);
    return written == byte_count;
}

} // namespace rr::recovered::vfs
