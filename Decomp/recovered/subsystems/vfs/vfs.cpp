#include "vfs.hpp"

namespace rr::recovered::vfs {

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

} // namespace rr::recovered::vfs
