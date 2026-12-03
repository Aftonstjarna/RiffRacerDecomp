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

std::uint32_t read_archive_byte(ArchiveReader* reader, const ArchiveReaderHooks& hooks) {
    if (hooks.read_bytes == nullptr) {
        return 0u;
    }
    std::uint8_t byte = 0u;
    return hooks.read_bytes(reader, &byte, 1, hooks.user_data) == 1 ? byte : 0u;
}

std::uint32_t read_archive_u16(ArchiveReader* reader, const ArchiveReaderHooks& hooks) {
    const std::uint32_t low = read_archive_byte(reader, hooks);
    const std::uint32_t high = read_archive_byte(reader, hooks);
    return low + (high << 8u);
}

std::uint32_t read_archive_u32(ArchiveReader* reader, const ArchiveReaderHooks& hooks) {
    const std::uint32_t b0 = read_archive_byte(reader, hooks);
    const std::uint32_t b1 = read_archive_byte(reader, hooks);
    const std::uint32_t b2 = read_archive_byte(reader, hooks);
    const std::uint32_t b3 = read_archive_byte(reader, hooks);
    return b0 + (b1 << 8u) + (b2 << 16u) + (b3 << 24u);
}

std::uint64_t combine_archive_offset(std::uint32_t low, std::uint32_t high) {
    return (static_cast<std::uint64_t>(high) << 32u) | static_cast<std::uint64_t>(low);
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

SaveDevice* save_device_construct(SaveDevice* device, const SaveDeviceConstructHooks& hooks) {
    if (device == nullptr) {
        return nullptr;
    }

    device->enabled = 1u;
    device->secondary_vtable = kWsSaveDeviceBaseSecondaryVtable;
    device->primary_vtable = kWsSaveDevicePrimaryVtable;
    device->secondary_vtable = kWsSaveDeviceSecondaryVtable;
    device->mode = 0u;
    device->stream = nullptr;
    device->first.capacity = 7u;
    device->first.length = 0u;
    device->first.storage.inline_chars[0] = u'\0';
    device->second.length = 0u;
    device->second.capacity = 7u;
    device->second.storage.inline_chars[0] = u'\0';

    if (hooks.active_slot != nullptr) {
        *hooks.active_slot = device;
    }
    if (hooks.publish_active != nullptr) {
        hooks.publish_active(device, hooks.user_data);
    }
    return device;
}

bool save_device_close(SaveDevice* device, const SaveDeviceCloseHooks& hooks) {
    if (device == nullptr) {
        return false;
    }

    void* const stream = device->stream;
    if (stream != nullptr) {
        device->mode = 0u;
        if (hooks.close != nullptr) {
            (void)hooks.close(stream, hooks.user_data);
        }
        device->stream = nullptr;
    }
    return true;
}

std::int32_t save_device_size(SaveDevice* device, const SaveDeviceSizeHooks& hooks) {
    if (device == nullptr || device->stream == nullptr || hooks.seek == nullptr ||
        hooks.tell == nullptr) {
        return 0;
    }

    // Original caches ftell once while reloading stream and fseek for each call.
    SaveTellFn const tell = hooks.tell;
    const std::int32_t position = tell(device->stream, hooks.user_data);
    if (hooks.seek(device->stream, 0, 2, hooks.user_data) != 0) {
        return 0;
    }
    const std::int32_t end = tell(device->stream, hooks.user_data);
    if (hooks.seek(device->stream, position, 0, hooks.user_data) != 0) {
        return 0;
    }
    return end;
}

ArchiveEntry* archive_component_lookup(const ArchiveIndex* index,
                                       const char* component,
                                       const ArchiveEntry* parent) {
    if (index == nullptr || component == nullptr || parent == nullptr) {
        return nullptr;
    }

    std::uint16_t entry_index = parent->first_child;
    while (entry_index != kArchiveInvalidEntryIndex) {
        if (index->entries == nullptr || index->names == nullptr) {
            return nullptr;
        }
        ArchiveEntry* const entry = index->entries + entry_index;
        const std::uint32_t offset =
            static_cast<std::uint32_t>(entry->name_offset_low) |
            (static_cast<std::uint32_t>(entry->flags_and_index & 0xc000u) << 2u);
        const char* a = index->names + offset;
        const char* b = component;
        while (*a == *b && *a != '\0') {
            ++a;
            ++b;
        }
        if (*a == *b) {
            return entry;
        }
        entry_index = entry->next;
    }
    return nullptr;
}

void* archive_index_lookup(const ArchiveIndex* index,
                           const char* path,
                           const ArchiveIndexHooks& hooks) {
    if (index == nullptr || path == nullptr) {
        return nullptr;
    }

    char copy[512];
    std::size_t length = 0u;
    while (path[length] != '\0') {
        if (length + 1u >= sizeof(copy)) {
            return nullptr;
        }
        copy[length] = path[length];
        ++length;
    }
    copy[length] = '\0';

    std::size_t separators = 0u;
    for (std::size_t i = 0u; i < length; ++i) {
        if (copy[i] == '\\') {
            copy[i] = '\0';
            ++separators;
        }
    }

    const char* part = copy;
    const ArchiveEntry* parent = &index->root;
    for (std::size_t i = 0u; i <= separators; ++i) {
        parent = hooks.component_lookup != nullptr
                     ? hooks.component_lookup(index, part, parent, hooks.user_data)
                     : archive_component_lookup(index, part, parent);
        if (parent == nullptr) {
            return nullptr;
        }
        while (*part != '\0') {
            ++part;
        }
        ++part;
    }

    if (index->records == nullptr) {
        return nullptr;
    }
    return index->records +
           static_cast<std::size_t>(parent->flags_and_index & 0x3fffu) * kArchiveRecordStride;
}

void* mounted_archive_search(const MountedArchives* archives,
                             const char* path,
                             std::uint32_t* mount_index,
                             const MountedArchiveSearchHooks& hooks) {
    if (archives == nullptr || path == nullptr || archives->begin == nullptr ||
        archives->end == nullptr) {
        if (mount_index != nullptr) {
            *mount_index = 0u;
        }
        return nullptr;
    }

    std::uint32_t i = 0u;
    std::ptrdiff_t count = archives->end - archives->begin;
    if (count > 0) {
        const ArchiveIndexHooks index_hooks{hooks.component_lookup, hooks.user_data};
        do {
            const ArchiveIndex* const idx = archives->begin[i].index;
            void* const result = hooks.index_lookup != nullptr
                                     ? hooks.index_lookup(idx, path, hooks.user_data)
                                     : archive_index_lookup(idx, path, index_hooks);
            if (result != nullptr) {
                if (mount_index != nullptr) {
                    *mount_index = i;
                }
                return result;
            }
            ++i;
            count = archives->end - archives->begin;
        } while (count > 0 && i < static_cast<std::uint32_t>(count));
    }

    if (mount_index != nullptr) {
        *mount_index = 0u;
    }
    return nullptr;
}

std::int32_t archive_read_le16(ArchiveReader* reader,
                               std::uint32_t* result,
                               const ArchiveReaderHooks& hooks) {
    if (reader == nullptr) {
        if (result != nullptr) {
            *result = 0u;
        }
        return kVfsNullError;
    }

    const std::uint32_t value = read_archive_u16(reader, hooks);
    if (result != nullptr) {
        *result = value;
    }
    return kVfsOk;
}

std::int32_t archive_read_le32(ArchiveReader* reader,
                               std::uint32_t* result,
                               const ArchiveReaderHooks& hooks) {
    if (reader == nullptr) {
        if (result != nullptr) {
            *result = 0u;
        }
        return kVfsNullError;
    }

    const std::uint32_t value = read_archive_u32(reader, hooks);
    if (result != nullptr) {
        *result = value;
    }
    return kVfsOk;
}

std::int32_t archive_central_record_read(ArchiveReader* reader,
                                         ArchiveCentralRecord* record,
                                         std::uint32_t* local_header_offset,
                                         const ArchiveReaderHooks& hooks) {
    if (reader == nullptr || reader->state == nullptr) {
        return kVfsNullError;
    }

    const std::uint64_t position =
        combine_archive_offset(reader->base_low, reader->base_high) +
        combine_archive_offset(reader->record_low, reader->record_high);
    reader->state->position_low = static_cast<std::uint32_t>(position);
    reader->state->position_high = static_cast<std::uint32_t>(position >> 32u);

    const std::int32_t status =
        read_archive_u32(reader, hooks) == kZipCentralHeaderSignature ? kVfsOk
                                                                      : kVfsBadSignatureError;

    // Version made by / needed are ignored, as are date, time, CRC,
    // disk number and attributes, while all 46 header bytes are consumed.
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);

    ArchiveCentralRecord decoded{};
    decoded.flags = read_archive_u16(reader, hooks);
    decoded.method = read_archive_u16(reader, hooks);
    (void)read_archive_u32(reader, hooks); // DOS time/date
    (void)read_archive_u32(reader, hooks); // CRC
    decoded.compressed_size = read_archive_u32(reader, hooks);
    decoded.uncompressed_size = read_archive_u32(reader, hooks);
    const std::uint32_t name_length = read_archive_u16(reader, hooks);
    const std::uint32_t extra_length = read_archive_u16(reader, hooks);
    const std::uint32_t comment_length = read_archive_u16(reader, hooks);
    decoded.variable_length_sum = name_length + extra_length + comment_length;
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_byte(reader, hooks);
    (void)read_archive_u32(reader, hooks); // external attributes
    const std::uint32_t offset = read_archive_u32(reader, hooks);

    if (status == kVfsOk) {
        if (record != nullptr) {
            *record = decoded;
        }
        if (local_header_offset != nullptr) {
            *local_header_offset = offset;
        }
    }
    return status;
}

bool archive_member_verify(ArchiveMember* member, const ArchiveMemberVerifyHooks& hooks) {
    if (member == nullptr) {
        return false;
    }

    std::uint32_t sum = 0u;
    ArchiveReader* reader = member->reader;
    if (reader == nullptr) {
        return false;
    }

    auto read_central = [&hooks](ArchiveReader* target) -> std::int32_t {
        if (hooks.read_central_record_override != nullptr) {
            return hooks.read_central_record_override(target,
                                                      &target->record,
                                                      &target->local_header_offset,
                                                      hooks.user_data);
        }
        return archive_central_record_read(target,
                                           &target->record,
                                           &target->local_header_offset,
                                           hooks.reader);
    };

    auto read_u32 = [&hooks](ArchiveReader* target, std::uint32_t* out) {
        if (hooks.read_le32_override != nullptr) {
            (void)hooks.read_le32_override(target, out, hooks.user_data);
        } else {
            (void)archive_read_le32(target, out, hooks.reader);
        }
    };

    reader->record_low = reader->central_offset;
    reader->record_high = 0u;
    reader->current_index = 0u;
    std::int32_t status = read_central(reader);
    reader->current_valid = status == kVfsOk ? 1u : 0u;

    while (status == kVfsOk) {
        std::uint32_t value = 0u;
        reader = member->reader;
        if (reader != nullptr && reader->current_valid != 0u) {
            if (reader->state != nullptr) {
                const std::uint64_t position =
                    combine_archive_offset(reader->base_low, reader->base_high) +
                    combine_archive_offset(reader->record_low, reader->record_high) + 16u;
                reader->state->position_low = static_cast<std::uint32_t>(position);
                reader->state->position_high = static_cast<std::uint32_t>(position >> 32u);
            }
            read_u32(reader, &value);
        }
        sum += value;
        reader = member->reader;
        if (reader == nullptr) {
            return false;
        }
        if (reader->current_valid == 0u) {
            return sum == member->expected_sum;
        }
        const std::uint32_t next = reader->current_index + 1u;
        if (next == reader->entry_count) {
            return sum == member->expected_sum;
        }
        reader->current_index = next;

        // Wrap 32-bit step before propagating carry into record_high.
        const std::uint32_t step = reader->record.variable_length_sum + kArchiveCentralHeaderSize;
        const std::uint32_t old = reader->record_low;
        reader->record_low += step;
        reader->record_high += reader->record_low < old ? 1u : 0u;
        status = read_central(reader);
        reader->current_valid = status == kVfsOk ? 1u : 0u;
    }

    return status == kVfsEndOfList && sum == member->expected_sum;
}

WordPair8* archive_member_copy_range_48a350(const WordPair8* first,
                                            const WordPair8* last,
                                            WordPair8* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t out = reinterpret_cast<std::uintptr_t>(destination);
    while (source != end) {
        if (out != 0u) {
            std::uint32_t word0 = 0u;
            std::uint32_t word1 = 0u;
            std::memcpy(&word0, reinterpret_cast<const void*>(source), sizeof(word0));
            std::memcpy(reinterpret_cast<void*>(out), &word0, sizeof(word0));
            std::memcpy(&word1, reinterpret_cast<const void*>(source + 4u), sizeof(word1));
            std::memcpy(reinterpret_cast<void*>(out + 4u), &word1, sizeof(word1));
        }
        source += 8u;
        out += 8u;
    }
    return reinterpret_cast<WordPair8*>(out);
}

} // namespace rr::recovered::vfs
