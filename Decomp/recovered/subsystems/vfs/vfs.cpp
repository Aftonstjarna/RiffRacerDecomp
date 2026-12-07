#include "vfs.hpp"

#include <cstring>
#include <new>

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

char* narrow_text_data(InlineNarrowText& text) {
    if (text.capacity < 16u) {
        return reinterpret_cast<char*>(text.buffer);
    }
    char* ptr = nullptr;
    std::memcpy(&ptr, text.buffer, sizeof(ptr));
    return ptr;
}

std::int32_t signed_difference_32(std::uint32_t difference) {
    return (difference <= 0x7fffffffu)
               ? static_cast<std::int32_t>(difference)
               : (-1 - static_cast<std::int32_t>(0xffffffffu - difference));
}

std::int32_t directory_record_count(const VfsDirectoryRecord* first,
                                    const VfsDirectoryRecord* last) {
    const std::uintptr_t diff =
        reinterpret_cast<std::uintptr_t>(last) - reinterpret_cast<std::uintptr_t>(first);
    const std::ptrdiff_t signed_diff = static_cast<std::ptrdiff_t>(diff);
    return static_cast<std::int32_t>(
        signed_diff / static_cast<std::ptrdiff_t>(sizeof(VfsDirectoryRecord)));
}

std::uint32_t directory_record_growth_from_capacity(std::uint32_t capacity,
                                                    std::uint32_t requested) {
    const std::uint32_t half = capacity >> 1u;
    const std::uint32_t candidate =
        (kDirectoryRecordMaxCapacity - half < capacity) ? 0u : (capacity + half);
    return candidate < requested ? requested : candidate;
}

char16_t cp1252_to_utf16(std::uint8_t byte) {
    static constexpr char16_t kCp1252High[32] = {
        0x20acu, 0x0081u, 0x201au, 0x0192u, 0x201eu, 0x2026u, 0x2020u, 0x2021u,
        0x02c6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0x008du, 0x017du, 0x008fu,
        0x0090u, 0x2018u, 0x2019u, 0x201cu, 0x201du, 0x2022u, 0x2013u, 0x2014u,
        0x02dcu, 0x2122u, 0x0161u, 0x203au, 0x0153u, 0x009du, 0x017eu, 0x0178u,
    };
    if (byte >= 0x80u && byte <= 0x9fu) {
        return kCp1252High[byte - 0x80u];
    }
    return static_cast<char16_t>(byte);
}

const char16_t* wide_cstr(const WideStringStorage& text) {
    return text.capacity < 8u ? text.storage.inline_chars : text.storage.heap_ptr;
}

char16_t* wide_data_mut(WideStringStorage& text) {
    return text.capacity < 8u ? text.storage.inline_chars : text.storage.heap_ptr;
}

void* wide_alloc_bytes(std::size_t bytes, SaveAllocateFn allocate, void* user_data) {
    if (allocate != nullptr) {
        return allocate(bytes, user_data);
    }
    return ::operator new(bytes, std::nothrow);
}

void wide_free_bytes(void* ptr, FreeStorageFn deallocate, void* user_data) {
    if (ptr == nullptr) {
        return;
    }
    if (deallocate != nullptr) {
        deallocate(ptr, user_data);
    } else {
        ::operator delete(ptr);
    }
}

void wide_reset_inline(WideStringStorage& text, FreeStorageFn deallocate, void* user_data) {
    if (text.capacity >= 8u) {
        wide_free_bytes(text.storage.heap_ptr, deallocate, user_data);
    }
    text.capacity = 7u;
    text.length = 0u;
    text.storage.inline_chars[0] = u'\0';
}

bool wide_assign_units(WideStringStorage& text,
                       const char16_t* units,
                       std::uint32_t count,
                       SaveAllocateFn allocate,
                       FreeStorageFn deallocate,
                       void* user_data) {
    if (count == 0u) {
        char16_t* const dst = wide_data_mut(text);
        if (dst != nullptr) {
            dst[0] = u'\0';
        }
        text.length = 0u;
        return true;
    }

    if (count <= text.capacity) {
        char16_t* const dst = wide_data_mut(text);
        if (units != nullptr) {
            std::memmove(dst, units, static_cast<std::size_t>(count) * sizeof(char16_t));
        }
        dst[count] = u'\0';
        text.length = count;
        return true;
    }

    const std::uint32_t new_capacity = count | 7u;
    const std::size_t bytes =
        static_cast<std::size_t>(new_capacity + 1u) * sizeof(char16_t);
    auto* const buffer = static_cast<char16_t*>(wide_alloc_bytes(bytes, allocate, user_data));
    if (buffer == nullptr) {
        return false;
    }
    if (units != nullptr) {
        std::memcpy(buffer, units, static_cast<std::size_t>(count) * sizeof(char16_t));
    }
    buffer[count] = u'\0';

    if (text.capacity >= 8u) {
        wide_free_bytes(text.storage.heap_ptr, deallocate, user_data);
    }
    text.storage.heap_ptr = buffer;
    text.length = count;
    text.capacity = new_capacity;
    return true;
}

bool wide_append_units(WideStringStorage& text,
                       const char16_t* units,
                       std::uint32_t count,
                       SaveAllocateFn allocate,
                       FreeStorageFn deallocate,
                       void* user_data) {
    if (count == 0u || units == nullptr) {
        return true;
    }

    const std::uint32_t old_len = text.length;
    const std::uint32_t new_len = old_len + count;
    if (new_len <= text.capacity) {
        char16_t* const dst = wide_data_mut(text);
        std::memmove(dst + old_len, units, static_cast<std::size_t>(count) * sizeof(char16_t));
        dst[new_len] = u'\0';
        text.length = new_len;
        return true;
    }

    const std::uint32_t half_growth = text.capacity + (text.capacity >> 1u);
    const std::uint32_t new_capacity = (half_growth > new_len ? half_growth : new_len) | 7u;
    const std::size_t bytes =
        static_cast<std::size_t>(new_capacity + 1u) * sizeof(char16_t);
    auto* const buffer = static_cast<char16_t*>(wide_alloc_bytes(bytes, allocate, user_data));
    if (buffer == nullptr) {
        return false;
    }

    const char16_t* const old_data = wide_cstr(text);
    if (old_len > 0u && old_data != nullptr) {
        std::memcpy(buffer, old_data, static_cast<std::size_t>(old_len) * sizeof(char16_t));
    }
    std::memcpy(buffer + old_len, units, static_cast<std::size_t>(count) * sizeof(char16_t));
    buffer[new_len] = u'\0';

    if (text.capacity >= 8u) {
        wide_free_bytes(text.storage.heap_ptr, deallocate, user_data);
    }
    text.storage.heap_ptr = buffer;
    text.length = new_len;
    text.capacity = new_capacity;
    return true;
}

bool wide_make_cp1252(WideStringStorage& dst,
                      const char* narrow_text,
                      SaveMakeWideFn make_wide_override,
                      SaveAllocateFn allocate,
                      void* user_data) {
    dst.capacity = 7u;
    dst.length = 0u;
    dst.storage.inline_chars[0] = u'\0';
    if (make_wide_override != nullptr) {
        (void)make_wide_override(&dst, narrow_text, user_data);
        return true;
    }
    if (narrow_text == nullptr) {
        return true;
    }

    std::uint32_t length = 0u;
    while (narrow_text[length] != '\0') {
        ++length;
    }
    if (length == 0u) {
        return true;
    }

    if (length < 8u) {
        for (std::uint32_t i = 0u; i < length; ++i) {
            dst.storage.inline_chars[i] =
                cp1252_to_utf16(static_cast<std::uint8_t>(narrow_text[i]));
        }
        dst.storage.inline_chars[length] = u'\0';
        dst.length = length;
        dst.capacity = 7u;
        return true;
    }

    const std::uint32_t new_capacity = length | 7u;
    const std::size_t bytes =
        static_cast<std::size_t>(new_capacity + 1u) * sizeof(char16_t);
    auto* const buffer = static_cast<char16_t*>(wide_alloc_bytes(bytes, allocate, user_data));
    if (buffer == nullptr) {
        return false;
    }
    for (std::uint32_t i = 0u; i < length; ++i) {
        buffer[i] = cp1252_to_utf16(static_cast<std::uint8_t>(narrow_text[i]));
    }
    buffer[length] = u'\0';
    dst.storage.heap_ptr = buffer;
    dst.length = length;
    dst.capacity = new_capacity;
    return true;
}

bool wide_join(WideStringStorage& out,
               const WideStringStorage& left,
               const WideStringStorage& right,
               SaveAllocateFn allocate,
               FreeStorageFn deallocate,
               void* user_data) {
    out.capacity = 7u;
    out.length = 0u;
    out.storage.inline_chars[0] = u'\0';
    if (!wide_assign_units(out, wide_cstr(left), left.length, allocate, deallocate, user_data)) {
        return false;
    }
    return wide_append_units(out, wide_cstr(right), right.length, allocate, deallocate, user_data);
}

void record_archive_last_error(std::uint32_t error_code, const ArchiveBufferRefillHooks& hooks) {
    if (hooks.last_error_slot != nullptr) {
        *hooks.last_error_slot = error_code;
    }
    if (hooks.record_last_error != nullptr) {
        hooks.record_last_error(error_code, hooks.user_data);
    }
}

std::int32_t archive_member_count(const WordPair8* first, const WordPair8* last) {
    const std::uintptr_t diff =
        reinterpret_cast<std::uintptr_t>(last) - reinterpret_cast<std::uintptr_t>(first);
    return static_cast<std::int32_t>(static_cast<std::ptrdiff_t>(diff) /
                                     static_cast<std::ptrdiff_t>(sizeof(WordPair8)));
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

// Original VA 0x43fd50, RVA 0x3fd50, source-606.
void normalize_narrow_path_slashes(InlineNarrowText* path) {
    if (path == nullptr) {
        return;
    }

    char* cursor = narrow_text_data(*path);
    while (cursor != narrow_text_data(*path) + path->length) {
        if (*cursor == '\\') {
            *cursor = '/';
        }
        ++cursor;
    }
}

// Original VA 0x49c050, RVA 0x9c050, source-1627.
std::uint32_t select_directory_record_growth_capacity(const VectorHeader32& header,
                                                      std::uint32_t requested) {
    const std::int32_t signed_diff = signed_difference_32(header.capacity_end - header.begin);
    const std::uint32_t capacity = static_cast<std::uint32_t>(signed_diff / 28);
    return directory_record_growth_from_capacity(capacity, requested);
}

std::uint32_t select_directory_record_growth_capacity(const VfsDirectoryRecordVector& vector,
                                                      std::uint32_t requested) {
    const std::uint32_t capacity =
        static_cast<std::uint32_t>(directory_record_count(vector.begin, vector.capacity_end));
    return directory_record_growth_from_capacity(capacity, requested);
}

// Original VA 0x562390, RVA 0x162390, source-2226.
void swap_16_bytes_u16(std::uint16_t* first, std::uint16_t* second) {
    if (first == second) {
        return;
    }

    for (std::size_t i = 0u; i < 8u; ++i) {
        const std::uint16_t saved_first = first[i];
        const std::uint16_t saved_second = second[i];
        first[i] = saved_second;
        second[i] = saved_first;
    }
}

void swap_16_bytes_u16(char16_t* first, char16_t* second) {
    if (first == second) {
        return;
    }

    for (std::size_t i = 0u; i < 8u; ++i) {
        const char16_t saved_first = first[i];
        const char16_t saved_second = second[i];
        first[i] = saved_second;
        second[i] = saved_first;
    }
}

// Original VA 0x562310, RVA 0x162310, Decomp/native/wide_string_swap.S.
void swap_wide_string_buffers(WideStringStorage* left,
                              WideStringStorage* right,
                              const WideStringSwapHooks& hooks) {
    if (left == nullptr || right == nullptr) {
        return;
    }

    if (left->capacity >= 8u) {
        if (right->capacity >= 8u) {
            char16_t* const saved = left->storage.heap_ptr;
            left->storage.heap_ptr = right->storage.heap_ptr;
            right->storage.heap_ptr = saved;
            return;
        }

        char16_t* const saved_heap = left->storage.heap_ptr;
        const std::uint32_t units = right->length + 1u;
        const std::uint32_t byte_count = units * 2u;
        if (units != 0u && byte_count != 0u && units <= 8u) {
            std::memmove(left->storage.inline_chars,
                         right->storage.inline_chars,
                         static_cast<std::size_t>(byte_count));
        }
        right->storage.heap_ptr = saved_heap;
        return;
    }

    if (right->capacity >= 8u) {
        char16_t* const saved_heap = right->storage.heap_ptr;
        const std::uint32_t units = left->length + 1u;
        const std::uint32_t byte_count = units * 2u;
        if (units != 0u && byte_count != 0u && units <= 8u) {
            std::memmove(right->storage.inline_chars,
                         left->storage.inline_chars,
                         static_cast<std::size_t>(byte_count));
        }
        left->storage.heap_ptr = saved_heap;
        return;
    }

    if (hooks.swap_inline_u16 != nullptr) {
        if (left == right) {
            std::uint16_t buf[8]{};
            std::memcpy(buf, left->storage.inline_chars, sizeof(buf));
            hooks.swap_inline_u16(buf, buf, hooks.user_data);
            std::memcpy(left->storage.inline_chars, buf, sizeof(buf));
        } else {
            std::uint16_t lhs[8]{};
            std::uint16_t rhs[8]{};
            std::memcpy(lhs, left->storage.inline_chars, sizeof(lhs));
            std::memcpy(rhs, right->storage.inline_chars, sizeof(rhs));
            hooks.swap_inline_u16(lhs, rhs, hooks.user_data);
            std::memcpy(left->storage.inline_chars, lhs, sizeof(lhs));
            std::memcpy(right->storage.inline_chars, rhs, sizeof(rhs));
        }
    } else {
        swap_16_bytes_u16(left->storage.inline_chars, right->storage.inline_chars);
    }
}

// Original VA 0x5620e0, RVA 0x1620e0, Decomp/native/wide_entry_destroy_elements.S.
void destroy_directory_records(VfsDirectoryRecord* first,
                               VfsDirectoryRecord* last,
                               const DirectoryRecordDestroyHooks& hooks) {
    for (VfsDirectoryRecord* cur = first; cur != last; ++cur) {
        if (cur->path.capacity >= 8u && hooks.deallocate != nullptr) {
            hooks.deallocate(cur->path.storage.heap_ptr, hooks.user_data);
        }
        cur->path.capacity = 7u;
        cur->path.length = 0u;
        cur->path.storage.inline_chars[0] = u'\0';
    }
}

// Original VA 0x562260, RVA 0x162260, Decomp/native/wide_entry_move_elements.S.
VfsDirectoryRecord* move_directory_records(VfsDirectoryRecord* first,
                                           VfsDirectoryRecord* last,
                                           VfsDirectoryRecord* destination) {
    std::uintptr_t dst_addr = reinterpret_cast<std::uintptr_t>(destination);
    for (VfsDirectoryRecord* src = first; src != last; ++src) {
        if (dst_addr != 0u) {
            auto* const dst = reinterpret_cast<VfsDirectoryRecord*>(dst_addr);
            dst->index = src->index;
            wide_move_construct(&dst->path, &src->path);
        }
        dst_addr += sizeof(VfsDirectoryRecord);
    }
    return reinterpret_cast<VfsDirectoryRecord*>(dst_addr);
}

// Original VA 0x562120, RVA 0x162120, Decomp/native/wide_entry_destroy_elements.S.
void rotate_directory_records(VfsDirectoryRecord* first,
                              VfsDirectoryRecord* middle,
                              VfsDirectoryRecord* last,
                              const DirectoryRecordRotateHooks& hooks) {
    const std::int32_t shift = directory_record_count(first, middle);
    const std::int32_t count = directory_record_count(first, last);
    std::int32_t cycles = count;
    std::int32_t remainder = shift;
    while (remainder != 0) {
        const std::int32_t next_rem = cycles % remainder;
        cycles = remainder;
        remainder = next_rem;
    }

    if (cycles >= count || cycles <= 0) {
        return;
    }

    for (std::int32_t cycle = cycles; cycle > 0; --cycle) {
        VfsDirectoryRecord* const start = first + static_cast<std::ptrdiff_t>(cycle);
        VfsDirectoryRecord* next = start + static_cast<std::ptrdiff_t>(shift);
        if (next == last) {
            next = first;
        }
        VfsDirectoryRecord* current = start;
        do {
            if (current != next) {
                const std::uint32_t saved_index = current->index;
                current->index = next->index;
                next->index = saved_index;

                if (&current->path != &next->path) {
                    if (hooks.swap_wide_buffers != nullptr) {
                        hooks.swap_wide_buffers(&current->path, &next->path, hooks.user_data);
                    } else {
                        swap_wide_string_buffers(&current->path, &next->path, hooks.swap_hooks);
                    }
                    const std::uint32_t saved_length = current->path.length;
                    current->path.length = next->path.length;
                    next->path.length = saved_length;

                    const std::uint32_t saved_capacity = current->path.capacity;
                    current->path.capacity = next->path.capacity;
                    next->path.capacity = saved_capacity;
                }
            }
            current = next;
            const std::int32_t remaining = directory_record_count(next, last);
            if (shift < remaining) {
                next += static_cast<std::ptrdiff_t>(shift);
            } else {
                next = first + static_cast<std::ptrdiff_t>(shift - remaining);
            }
        } while (next != start);
    }
}

// Original VA 0x561c80, RVA 0x161c80, source-1701.
bool reallocate_directory_record_vector(VfsDirectoryRecordVector& vector,
                                        std::uint32_t capacity,
                                        const DirectoryRecordVectorHooks& hooks) {
    VfsDirectoryRecord* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kDirectoryRecordMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes =
            static_cast<std::size_t>(capacity) * sizeof(VfsDirectoryRecord);
        replacement = hooks.allocate != nullptr
                          ? static_cast<VfsDirectoryRecord*>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<VfsDirectoryRecord*>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    if (hooks.move_records_override != nullptr) {
        (void)hooks.move_records_override(vector.begin, vector.end, replacement, hooks.user_data);
    } else {
        (void)move_directory_records(vector.begin, vector.end, replacement);
    }

    // Reload header after move helper, as in original 0x561c80.
    VfsDirectoryRecord* const old_begin = vector.begin;
    VfsDirectoryRecord* const old_end = vector.end;
    const std::int32_t old_count = directory_record_count(old_begin, old_end);

    if (old_begin != nullptr) {
        if (hooks.destroy_records_override != nullptr) {
            hooks.destroy_records_override(old_begin, old_end, hooks.user_data);
        } else {
            destroy_directory_records(old_begin, old_end, hooks.element_destroy_hooks);
        }
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<VfsDirectoryRecord*>(
        base + static_cast<std::uintptr_t>(capacity) * sizeof(VfsDirectoryRecord));
    vector.end = reinterpret_cast<VfsDirectoryRecord*>(
        base + static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(old_count)) *
                   sizeof(VfsDirectoryRecord));
    return true;
}

// Original VA 0x561b80, RVA 0x161b80, source-1686.
bool ensure_directory_record_vector_spare(VfsDirectoryRecordVector& vector,
                                          const void* unused_slot,
                                          const DirectoryRecordVectorHooks& hooks) {
    (void)unused_slot;
    const std::int32_t spare = directory_record_count(vector.end, vector.capacity_end);
    if (static_cast<std::uint32_t>(spare) >= 1u) {
        return true;
    }

    const std::uint32_t size =
        static_cast<std::uint32_t>(directory_record_count(vector.begin, vector.end));
    if (static_cast<std::uint32_t>(kDirectoryRecordMaxCapacity - size) < 1u) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kDirectoryRecordVectorTooLongMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t required = static_cast<std::uint32_t>(size + 1u);
    const std::uint32_t new_capacity =
        hooks.growth_policy_override != nullptr
            ? hooks.growth_policy_override(vector, required, hooks.user_data)
            : select_directory_record_growth_capacity(vector, required);
    if (hooks.reallocate_override != nullptr) {
        return hooks.reallocate_override(vector, new_capacity, hooks.user_data);
    }
    return reallocate_directory_record_vector(vector, new_capacity, hooks);
}

// Original VA 0x5614e0, RVA 0x1614e0, source-1664.
bool append_directory_record(VfsDirectoryRecordVector& vector,
                             VfsDirectoryRecord& value,
                             const DirectoryRecordVectorHooks& hooks) {
    const std::uintptr_t arg_addr = reinterpret_cast<std::uintptr_t>(&value);
    const std::uintptr_t old_begin_addr = reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t old_end_addr = reinterpret_cast<std::uintptr_t>(vector.end);
    const bool is_alias = (arg_addr < old_end_addr) && (arg_addr >= old_begin_addr);

    std::ptrdiff_t alias_index = 0;
    if (is_alias) {
        alias_index = static_cast<std::ptrdiff_t>(arg_addr - old_begin_addr) /
                      static_cast<std::ptrdiff_t>(sizeof(VfsDirectoryRecord));
    }

    if (vector.end == vector.capacity_end) {
        const bool ok = hooks.ensure_spare_override != nullptr
                            ? hooks.ensure_spare_override(vector, vector.end, hooks.user_data)
                            : ensure_directory_record_vector_spare(vector, vector.end, hooks);
        if (!ok) {
            return false;
        }
    }

    // Reload begin and end after possible reallocation.
    VfsDirectoryRecord* const current_begin = vector.begin;
    VfsDirectoryRecord* const current_end = vector.end;
    if (current_end != nullptr) {
        VfsDirectoryRecord* const source = is_alias ? (current_begin + alias_index) : &value;
        current_end->index = source->index;
        if (hooks.wide_move_override != nullptr) {
            hooks.wide_move_override(&current_end->path, &source->path, hooks.user_data);
        } else {
            wide_move_construct(&current_end->path, &source->path);
        }
    }

    // Read-modify-write end after helper call; integer arithmetic avoids null-pointer UB.
    vector.end = reinterpret_cast<VfsDirectoryRecord*>(
        reinterpret_cast<std::uintptr_t>(vector.end) + sizeof(VfsDirectoryRecord));
    return true;
}

// Original VA 0x561ff0, RVA 0x161ff0, Decomp/native/vfs_directory_record_insert.S.
VfsDirectoryRecord** insert_directory_record(VfsDirectoryRecordVector& vector,
                                             VfsDirectoryRecord** result,
                                             const VfsDirectoryRecord* where,
                                             VfsDirectoryRecord& value,
                                             const DirectoryRecordVectorHooks& hooks) {
    const std::ptrdiff_t offset =
        static_cast<std::ptrdiff_t>(directory_record_count(vector.begin, where));

    if (vector.end == vector.capacity_end) {
        const bool ok = hooks.ensure_spare_override != nullptr
                            ? hooks.ensure_spare_override(vector, &vector, hooks.user_data)
                            : ensure_directory_record_vector_spare(vector, &vector, hooks);
        if (!ok) {
            if (result != nullptr) {
                *result = nullptr;
            }
            return nullptr;
        }
    }

    VfsDirectoryRecord* const current_end = vector.end;
    if (current_end != nullptr) {
        current_end->index = value.index;
        if (hooks.wide_move_override != nullptr) {
            hooks.wide_move_override(&current_end->path, &value.path, hooks.user_data);
        } else {
            wide_move_construct(&current_end->path, &value.path);
        }
    }

    vector.end = reinterpret_cast<VfsDirectoryRecord*>(
        reinterpret_cast<std::uintptr_t>(vector.end) + sizeof(VfsDirectoryRecord));

    const std::uintptr_t begin_addr = reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t new_end_addr = reinterpret_cast<std::uintptr_t>(vector.end);
    auto* const insert_pos = reinterpret_cast<VfsDirectoryRecord*>(
        begin_addr + static_cast<std::uintptr_t>(offset) * sizeof(VfsDirectoryRecord));
    auto* const old_end = reinterpret_cast<VfsDirectoryRecord*>(
        new_end_addr - sizeof(VfsDirectoryRecord));

    if (insert_pos != old_end && old_end != vector.end) {
        if (hooks.rotate_override != nullptr) {
            hooks.rotate_override(insert_pos, old_end, vector.end, hooks.user_data);
        } else {
            rotate_directory_records(insert_pos, old_end, vector.end, hooks.rotate_hooks);
        }
    }

    auto* const final_pos = reinterpret_cast<VfsDirectoryRecord*>(
        reinterpret_cast<std::uintptr_t>(vector.begin) +
        static_cast<std::uintptr_t>(offset) * sizeof(VfsDirectoryRecord));
    if (result != nullptr) {
        *result = final_pos;
    }
    return result;
}

// Original VA 0x48a260, RVA 0x8a260, Decomp/native/archive_member_clone.S.
bool reallocate_archive_member_vector(ArchiveMemberVector& vector,
                                      std::uint32_t capacity,
                                      const ArchiveMemberCloneHooks& hooks) {
    WordPair8* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kArchiveMemberMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes = static_cast<std::size_t>(capacity) * sizeof(WordPair8);
        replacement = hooks.allocate != nullptr
                          ? static_cast<WordPair8*>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<WordPair8*>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    if (hooks.copy_range_override != nullptr) {
        (void)hooks.copy_range_override(vector.begin, vector.end, replacement, hooks.user_data);
    } else {
        (void)archive_member_copy_range_48a350(vector.begin, vector.end, replacement);
    }

    // Reload begin/end after copy helper, matching original 0x48a2a7..0x48a2b4.
    WordPair8* const old_begin = vector.begin;
    WordPair8* const old_end = vector.end;
    const std::int32_t old_count = archive_member_count(old_begin, old_end);

    if (old_begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<WordPair8*>(
        base + static_cast<std::uintptr_t>(capacity) * sizeof(WordPair8));
    vector.end = reinterpret_cast<WordPair8*>(
        base + static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(old_count)) *
                   sizeof(WordPair8));
    return true;
}

// Original VA 0x597e30, RVA 0x197e30, Decomp/native/archive_buffer_refill.S.
std::int32_t archive_buffer_refill(ArchiveReader* reader,
                                   std::uint8_t* destination,
                                   std::int32_t byte_count,
                                   std::uint32_t offset_low,
                                   std::uint32_t offset_high,
                                   const ArchiveBufferRefillHooks& hooks) {
    if (reader == nullptr || reader->state == nullptr) {
        return -1;
    }

    ArchiveState* const state = reader->state;
    std::int32_t total_read = 0;

    auto fail_with_last_error = [&]() -> std::int32_t {
        const std::uint32_t err =
            hooks.get_last_error != nullptr ? hooks.get_last_error(hooks.user_data) : 0u;
        record_archive_last_error(err, hooks);
        return -1;
    };

    if (state->prefetch_pending != 0u) {
        if (hooks.wait_for_single_object != nullptr) {
            (void)hooks.wait_for_single_object(
                state->overlapped.event_handle, kArchiveWaitInfinite, hooks.user_data);
        }
        state->prefetch_pending = 0u;
        std::uint32_t transferred = 0u;
        const std::int32_t ok =
            hooks.get_overlapped_result != nullptr
                ? hooks.get_overlapped_result(
                      state->prefetch_file_handle, &state->overlapped, &transferred, 0, hooks.user_data)
                : 0;
        if (ok == 0) {
            return fail_with_last_error();
        }

        state->prefetch_size = transferred;
        if (offset_low == state->prefetch_offset_low &&
            offset_high == state->prefetch_offset_high) {
            const std::int32_t signed_transferred = static_cast<std::int32_t>(transferred);
            if (byte_count <= signed_transferred) {
                if (byte_count > 0 && destination != nullptr && state->prefetch_buffer != nullptr) {
                    std::memcpy(destination,
                                state->prefetch_buffer,
                                static_cast<std::size_t>(byte_count));
                }
                total_read = byte_count;
            } else {
                if (transferred > 0u && destination != nullptr && state->prefetch_buffer != nullptr) {
                    std::memcpy(destination,
                                state->prefetch_buffer,
                                static_cast<std::size_t>(transferred));
                }
                total_read = signed_transferred;
            }
        }
    }

    if (total_read < byte_count) {
        const std::uint64_t read_offset =
            combine_archive_offset(offset_low, offset_high) +
            static_cast<std::uint64_t>(static_cast<std::int64_t>(total_read));
        state->overlapped.offset_low = static_cast<std::uint32_t>(read_offset);
        state->overlapped.offset_high = static_cast<std::uint32_t>(read_offset >> 32u);

        const std::uint32_t remaining = static_cast<std::uint32_t>(byte_count - total_read);
        std::uint8_t* const target =
            destination != nullptr ? (destination + total_read) : nullptr;
        const std::int32_t read_ok =
            hooks.read_file != nullptr
                ? hooks.read_file(state->file_handle,
                                  target,
                                  remaining,
                                  nullptr,
                                  &state->overlapped,
                                  hooks.user_data)
                : 0;
        if (read_ok == 0) {
            const std::uint32_t err =
                hooks.get_last_error != nullptr ? hooks.get_last_error(hooks.user_data) : 0u;
            if (err != kArchiveErrorIoPending) {
                record_archive_last_error(err, hooks);
                return -1;
            }
        }

        if (hooks.wait_for_single_object != nullptr) {
            (void)hooks.wait_for_single_object(
                state->overlapped.event_handle, kArchiveWaitInfinite, hooks.user_data);
        }
        std::uint32_t transferred = 0u;
        const std::int32_t overlapped_ok =
            hooks.get_overlapped_result != nullptr
                ? hooks.get_overlapped_result(
                      state->file_handle, &state->overlapped, &transferred, 0, hooks.user_data)
                : 0;
        if (overlapped_ok == 0) {
            return fail_with_last_error();
        }
        total_read = static_cast<std::int32_t>(static_cast<std::uint32_t>(total_read) + transferred);
    }

    const std::uint64_t next_offset =
        combine_archive_offset(offset_low, offset_high) +
        static_cast<std::uint64_t>(static_cast<std::int64_t>(byte_count));
    const std::uint64_t file_size =
        combine_archive_offset(state->file_size_low, state->file_size_high);
    if (next_offset < file_size) {
        state->prefetch_offset_low = static_cast<std::uint32_t>(next_offset);
        state->prefetch_offset_high = static_cast<std::uint32_t>(next_offset >> 32u);
        const std::int32_t prefetch_len =
            state->buffer_capacity > kArchivePrefetchMaxBytes ? kArchivePrefetchMaxBytes
                                                              : state->buffer_capacity;
        state->prefetch_pending = 1u;
        state->prefetch_size = static_cast<std::uint32_t>(prefetch_len);
        state->overlapped.offset_low = state->prefetch_offset_low;
        state->overlapped.offset_high = state->prefetch_offset_high;

        const std::int32_t prefetch_ok =
            hooks.read_file != nullptr
                ? hooks.read_file(state->prefetch_file_handle,
                                  state->prefetch_buffer,
                                  state->prefetch_size,
                                  nullptr,
                                  &state->overlapped,
                                  hooks.user_data)
                : 0;
        if (prefetch_ok == 0) {
            const std::uint32_t err =
                hooks.get_last_error != nullptr ? hooks.get_last_error(hooks.user_data) : 0u;
            if (err != kArchiveErrorIoPending) {
                record_archive_last_error(err, hooks);
                return -1;
            }
        }
    }

    return total_read;
}

// Original VA 0x597fc0, RVA 0x197fc0, Decomp/native/archive_buffered_read.S.
std::int32_t archive_buffered_read(ArchiveReader* reader,
                                   std::uint8_t* destination,
                                   std::int32_t requested_bytes,
                                   const ArchiveBufferedReadHooks& hooks) {
    if (reader == nullptr || reader->state == nullptr) {
        return -1;
    }

    std::uint8_t* cursor = destination;
    std::int32_t remaining = requested_bytes;

    for (;;) {
        ArchiveState* const state = reader->state;
        std::int32_t copied_this_iter = 0;

        const std::uint64_t capacity_u64 =
            static_cast<std::uint64_t>(static_cast<std::int64_t>(state->buffer_capacity));
        const std::uint64_t win_start =
            combine_archive_offset(state->window_start_low, state->window_start_high);
        std::uint64_t win_end =
            combine_archive_offset(state->window_end_low, state->window_end_high);
        if (win_end - win_start > capacity_u64) {
            win_end = win_start + capacity_u64;
            state->window_end_low = static_cast<std::uint32_t>(win_end);
            state->window_end_high = static_cast<std::uint32_t>(win_end >> 32u);
        }

        const std::uint64_t position =
            combine_archive_offset(state->position_low, state->position_high);
        if (position >= win_start && position < win_end) {
            const std::uint32_t buffer_offset = state->position_low - state->window_start_low;
            const std::int32_t available =
                static_cast<std::int32_t>(state->window_end_low - state->position_low);
            const std::int32_t chunk = (remaining <= available) ? remaining : available;
            copied_this_iter = chunk;
            if (chunk > 0 && cursor != nullptr && state->window_buffer != nullptr) {
                std::memcpy(cursor,
                            state->window_buffer + buffer_offset,
                            static_cast<std::size_t>(chunk));
            }
            remaining -= chunk;
            const std::uint64_t advanced =
                position + static_cast<std::uint64_t>(static_cast<std::int64_t>(chunk));
            state->position_low = static_cast<std::uint32_t>(advanced);
            state->position_high = static_cast<std::uint32_t>(advanced >> 32u);
        }

        if (remaining <= 0) {
            return copied_this_iter;
        }

        const std::uint64_t current_pos =
            combine_archive_offset(state->position_low, state->position_high);
        state->last_read_pos_low = state->position_low;
        state->last_read_pos_high = state->position_high;

        const std::uint64_t file_size =
            combine_archive_offset(state->file_size_low, state->file_size_high);
        const std::uint64_t refill_capacity_u64 =
            static_cast<std::uint64_t>(static_cast<std::int64_t>(state->buffer_capacity));
        const std::uint64_t projected_end = current_pos + refill_capacity_u64;

        std::uint64_t refill_offset = current_pos;
        std::int32_t refill_count = state->buffer_capacity;
        if (projected_end > file_size) {
            refill_count = static_cast<std::int32_t>(state->file_size_low - state->position_low);
            refill_offset =
                file_size - static_cast<std::uint64_t>(static_cast<std::int64_t>(refill_count));
        } else if (state->prefetch_pending != 0u) {
            const std::uint64_t prefetch_offset =
                combine_archive_offset(state->prefetch_offset_low, state->prefetch_offset_high);
            const std::uint64_t prefetch_size_u64 = static_cast<std::uint64_t>(
                static_cast<std::int64_t>(static_cast<std::int32_t>(state->prefetch_size)));
            if (current_pos - prefetch_offset < prefetch_size_u64) {
                refill_offset = prefetch_offset;
            }
        }

        const std::uint32_t refill_low = static_cast<std::uint32_t>(refill_offset);
        const std::uint32_t refill_high = static_cast<std::uint32_t>(refill_offset >> 32u);
        const std::int32_t refilled =
            hooks.refill_override != nullptr
                ? hooks.refill_override(reader,
                                        state->window_buffer,
                                        refill_count,
                                        refill_low,
                                        refill_high,
                                        hooks.user_data)
                : archive_buffer_refill(reader,
                                        state->window_buffer,
                                        refill_count,
                                        refill_low,
                                        refill_high,
                                        hooks.refill_hooks);

        state->window_start_low = refill_low;
        state->window_start_high = refill_high;
        if (refilled < 0) {
            return -1;
        }

        const std::uint64_t new_end =
            refill_offset + static_cast<std::uint64_t>(static_cast<std::int64_t>(refilled));
        state->window_end_low = static_cast<std::uint32_t>(new_end);
        state->window_end_high = static_cast<std::uint32_t>(new_end >> 32u);
        if (cursor != nullptr) {
            cursor += copied_this_iter;
        }
    }
}

// Original VA 0x535810, RVA 0x135810, Decomp/native/save_device_exists.S.
bool save_device_exists(SaveDevice* device,
                        const char* filename,
                        const SaveDeviceFileHooks& hooks) {
    if (device == nullptr || hooks.wfopen == nullptr) {
        return false;
    }

    WideStringStorage wide_name{};
    if (!wide_make_cp1252(wide_name,
                          filename,
                          hooks.make_wide_override,
                          hooks.allocate_storage,
                          hooks.user_data)) {
        return false;
    }

    WideStringStorage full_path{};
    const bool joined = wide_join(
        full_path, device->first, wide_name, hooks.allocate_storage, hooks.delete_storage, hooks.user_data);
    wide_reset_inline(wide_name, hooks.delete_storage, hooks.user_data);
    if (!joined) {
        wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
        return false;
    }

    static constexpr char16_t kModeRead[] = u"rb";
    void* const handle = hooks.wfopen(wide_cstr(full_path), kModeRead, hooks.user_data);
    bool exists = false;
    if (handle != nullptr) {
        if (hooks.fclose != nullptr) {
            (void)hooks.fclose(handle, hooks.user_data);
        }
        exists = true;
    }

    wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
    return exists;
}

// Original VA 0x5358f0, RVA 0x1358f0, Decomp/native/save_device_create.S.
bool save_device_create(SaveDevice* device,
                        const char* filename,
                        std::uint32_t byte_size,
                        const SaveDeviceFileHooks& hooks) {
    if (device == nullptr || hooks.wfopen == nullptr) {
        return false;
    }

    WideStringStorage wide_name{};
    if (!wide_make_cp1252(wide_name,
                          filename,
                          hooks.make_wide_override,
                          hooks.allocate_storage,
                          hooks.user_data)) {
        return false;
    }

    WideStringStorage full_path{};
    const bool joined = wide_join(
        full_path, device->first, wide_name, hooks.allocate_storage, hooks.delete_storage, hooks.user_data);
    wide_reset_inline(wide_name, hooks.delete_storage, hooks.user_data);
    if (!joined) {
        wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
        return false;
    }

    for (std::uint32_t index = 2u; index < full_path.length; ++index) {
        const char16_t ch = wide_cstr(full_path)[index];
        if (ch != u'\\' && ch != u'/') {
            continue;
        }

        WideStringStorage prefix{};
        if (!wide_assign_units(prefix,
                               wide_cstr(full_path),
                               index + 1u,
                               hooks.allocate_storage,
                               hooks.delete_storage,
                               hooks.user_data)) {
            wide_reset_inline(prefix, hooks.delete_storage, hooks.user_data);
            wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
            return false;
        }

        const std::uint32_t attrs =
            hooks.get_file_attributes != nullptr
                ? hooks.get_file_attributes(wide_cstr(prefix), hooks.user_data)
                : kSaveDeviceInvalidFileAttributes;
        if (attrs == kSaveDeviceInvalidFileAttributes) {
            const std::int32_t created =
                hooks.create_directory != nullptr
                    ? hooks.create_directory(wide_cstr(prefix), nullptr, hooks.user_data)
                    : 0;
            if (created == 0) {
                wide_reset_inline(prefix, hooks.delete_storage, hooks.user_data);
                wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
                return false;
            }
        }
        wide_reset_inline(prefix, hooks.delete_storage, hooks.user_data);
    }

    static constexpr char16_t kModeWrite[] = u"wb";
    void* const handle = hooks.wfopen(wide_cstr(full_path), kModeWrite, hooks.user_data);
    if (handle == nullptr) {
        wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
        return false;
    }

    std::uint8_t zero_chunk[kSaveDeviceCreateChunkSize];
    std::memset(zero_chunk, 0, sizeof(zero_chunk));

    std::uint32_t remaining = byte_size;
    while (remaining != 0u) {
        const std::uint32_t chunk =
            remaining > kSaveDeviceCreateChunkSize ? kSaveDeviceCreateChunkSize : remaining;
        const std::uint32_t written =
            hooks.fwrite != nullptr
                ? hooks.fwrite(zero_chunk, 1u, chunk, handle, hooks.user_data)
                : 0u;
        if (written != chunk) {
            if (hooks.fclose != nullptr) {
                (void)hooks.fclose(handle, hooks.user_data);
            }
            wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
            return false;
        }
        remaining -= written;
    }

    if (hooks.fclose != nullptr) {
        (void)hooks.fclose(handle, hooks.user_data);
    }
    wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
    return true;
}

// Original VA 0x535b10, RVA 0x135b10, Decomp/native/save_device_open.S.
bool save_device_open(SaveDevice* device,
                      const char* filename,
                      std::uint32_t open_mode,
                      const SaveDeviceFileHooks& hooks) {
    if (device == nullptr) {
        return false;
    }

    static constexpr char16_t kModeRead[] = u"rb";
    static constexpr char16_t kModeUpdate[] = u"r+b";
    const char16_t* mode_text = nullptr;
    if (open_mode == kSaveDeviceModeRead) {
        mode_text = kModeRead;
    } else if (open_mode == kSaveDeviceModeUpdate || open_mode == kSaveDeviceModeReadWrite) {
        mode_text = kModeUpdate;
    } else {
        return false;
    }

    WideStringStorage wide_name{};
    if (!wide_make_cp1252(wide_name,
                          filename,
                          hooks.make_wide_override,
                          hooks.allocate_storage,
                          hooks.user_data)) {
        return false;
    }

    WideStringStorage full_path{};
    const bool joined = wide_join(
        full_path, device->first, wide_name, hooks.allocate_storage, hooks.delete_storage, hooks.user_data);
    wide_reset_inline(wide_name, hooks.delete_storage, hooks.user_data);
    if (!joined) {
        wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
        return false;
    }

    bool opened = false;
    const std::uint32_t attrs =
        hooks.get_file_attributes != nullptr
            ? hooks.get_file_attributes(wide_cstr(full_path), hooks.user_data)
            : kSaveDeviceInvalidFileAttributes;
    if (attrs != kSaveDeviceInvalidFileAttributes && hooks.wfopen != nullptr) {
        void* const handle = hooks.wfopen(wide_cstr(full_path), mode_text, hooks.user_data);
        device->stream = handle;
        if (handle != nullptr) {
            device->mode = open_mode;
            opened = true;
        }
    }

    wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
    return opened;
}

// Original VA 0x535cc0, RVA 0x135cc0, Decomp/native/save_device_delete.S.
bool save_device_delete(SaveDevice* device,
                        const char* filename,
                        const SaveDeviceFileHooks& hooks) {
    if (device == nullptr || hooks.delete_file == nullptr) {
        return false;
    }

    WideStringStorage wide_name{};
    if (!wide_make_cp1252(wide_name,
                          filename,
                          hooks.make_wide_override,
                          hooks.allocate_storage,
                          hooks.user_data)) {
        return false;
    }

    WideStringStorage full_path{};
    const bool joined = wide_join(
        full_path, device->first, wide_name, hooks.allocate_storage, hooks.delete_storage, hooks.user_data);
    wide_reset_inline(wide_name, hooks.delete_storage, hooks.user_data);
    if (!joined) {
        wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
        return false;
    }

    const bool deleted = hooks.delete_file(wide_cstr(full_path), hooks.user_data) != 0;
    wide_reset_inline(full_path, hooks.delete_storage, hooks.user_data);
    return deleted;
}

// Original VA 0x535ec0, RVA 0x135ec0, Decomp/native/save_device_refresh.S.
void save_device_refresh(SaveDevice* device, const SaveDevicePathHooks& hooks) {
    if (device == nullptr || hooks.get_folder_path == nullptr) {
        return;
    }

    char16_t folder_buffer[260]{};
    const std::int32_t hr = hooks.get_folder_path(
        nullptr, kSaveDeviceAppDataCsidl, nullptr, 0u, folder_buffer, hooks.user_data);
    if (hr < 0) {
        return;
    }

    std::uint32_t folder_len = 0u;
    while (folder_len < 260u && folder_buffer[folder_len] != u'\0') {
        ++folder_len;
    }

    (void)wide_assign_units(device->first,
                            folder_buffer,
                            folder_len,
                            hooks.allocate_storage,
                            hooks.delete_storage,
                            hooks.user_data);

    static constexpr char16_t kBackslash = u'\\';
    (void)wide_append_units(device->first,
                            &kBackslash,
                            1u,
                            hooks.allocate_storage,
                            hooks.delete_storage,
                            hooks.user_data);

    if (device->second.length != 0u) {
        (void)wide_append_units(device->first,
                                wide_cstr(device->second),
                                device->second.length,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
    } else {
        static constexpr char16_t kOctaneFolder[] = u"Octane";
        (void)wide_append_units(device->first,
                                kOctaneFolder,
                                6u,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
        (void)wide_append_units(device->first,
                                &kBackslash,
                                1u,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);

        const char16_t* const runtime_name =
            hooks.get_runtime_app_name != nullptr ? hooks.get_runtime_app_name(hooks.user_data)
                                                  : nullptr;
        WideStringStorage temp_name{};
        if (runtime_name != nullptr) {
            std::uint32_t name_len = 0u;
            while (runtime_name[name_len] != u'\0') {
                ++name_len;
            }
            (void)wide_assign_units(temp_name,
                                    runtime_name,
                                    name_len,
                                    hooks.allocate_storage,
                                    hooks.delete_storage,
                                    hooks.user_data);
        }
        (void)wide_append_units(device->first,
                                wide_cstr(temp_name),
                                temp_name.length,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
        wide_reset_inline(temp_name, hooks.delete_storage, hooks.user_data);
    }

    (void)wide_append_units(device->first,
                            &kBackslash,
                            1u,
                            hooks.allocate_storage,
                            hooks.delete_storage,
                            hooks.user_data);
}

// Original VA 0x535e30, RVA 0x135e30, Decomp/native/save_device_set_name.S.
void save_device_set_name(SaveDevice* device,
                          const char* narrow_name,
                          const SaveDevicePathHooks& hooks) {
    if (device == nullptr) {
        return;
    }

    WideStringStorage temp{};
    if (!wide_make_cp1252(temp,
                          narrow_name,
                          hooks.make_wide_override,
                          hooks.allocate_storage,
                          hooks.user_data)) {
        return;
    }

    wide_reset_inline(device->second, hooks.delete_storage, hooks.user_data);
    (void)wide_move_construct(&device->second, &temp);
    if (temp.capacity >= 8u) {
        wide_reset_inline(temp, hooks.delete_storage, hooks.user_data);
    }

    if (hooks.refresh_override != nullptr) {
        hooks.refresh_override(device, hooks.user_data);
    } else {
        save_device_refresh(device, hooks);
    }
}

namespace {

std::uint32_t wide_cstr_length(const char16_t* text) {
    if (text == nullptr || text[0] == u'\0') {
        return 0u;
    }
    std::uint32_t length = 0u;
    while (text[length] != u'\0') {
        ++length;
    }
    return length;
}

WideStringStorage* wide_prepend_default(WideStringStorage* suffix,
                                        const WideStringStorage* prefix,
                                        SaveAllocateFn allocate,
                                        FreeStorageFn deallocate,
                                        void* user_data) {
    if (suffix == nullptr || prefix == nullptr || prefix->length == 0u) {
        return suffix;
    }

    const std::uint32_t prefix_len = prefix->length;
    const std::uint32_t suffix_len = suffix->length;
    const std::uint32_t new_len = prefix_len + suffix_len;

    if (prefix != suffix && new_len <= suffix->capacity) {
        char16_t* const dst = wide_data_mut(*suffix);
        if (suffix_len > 0u) {
            std::memmove(dst + prefix_len,
                         dst,
                         static_cast<std::size_t>(suffix_len) * sizeof(char16_t));
        }
        std::memcpy(dst, wide_cstr(*prefix), static_cast<std::size_t>(prefix_len) * sizeof(char16_t));
        dst[new_len] = u'\0';
        suffix->length = new_len;
        return suffix;
    }

    std::uint32_t new_capacity = suffix->capacity;
    if (new_len > new_capacity) {
        const std::uint32_t half_growth = suffix->capacity + (suffix->capacity >> 1u);
        new_capacity = (half_growth > new_len ? half_growth : new_len) | 7u;
    } else if (new_capacity < 8u) {
        // Self-aliased inline prepend (prefix == suffix) that still fits inline.
        char16_t temp[8]{};
        std::memcpy(temp, wide_cstr(*prefix), static_cast<std::size_t>(prefix_len) * sizeof(char16_t));
        char16_t* const dst = wide_data_mut(*suffix);
        std::memmove(dst + prefix_len, dst, static_cast<std::size_t>(suffix_len) * sizeof(char16_t));
        std::memcpy(dst, temp, static_cast<std::size_t>(prefix_len) * sizeof(char16_t));
        dst[new_len] = u'\0';
        suffix->length = new_len;
        return suffix;
    }

    const std::size_t bytes = static_cast<std::size_t>(new_capacity + 1u) * sizeof(char16_t);
    auto* const buffer = static_cast<char16_t*>(wide_alloc_bytes(bytes, allocate, user_data));
    if (buffer == nullptr) {
        return suffix;
    }

    const char16_t* const prefix_data = wide_cstr(*prefix);
    const char16_t* const suffix_data = wide_cstr(*suffix);
    if (prefix_data != nullptr) {
        std::memcpy(buffer, prefix_data, static_cast<std::size_t>(prefix_len) * sizeof(char16_t));
    }
    if (suffix_len > 0u && suffix_data != nullptr) {
        std::memcpy(buffer + prefix_len,
                    suffix_data,
                    static_cast<std::size_t>(suffix_len) * sizeof(char16_t));
    }
    buffer[new_len] = u'\0';

    if (suffix->capacity >= 8u) {
        wide_free_bytes(suffix->storage.heap_ptr, deallocate, user_data);
    }
    suffix->storage.heap_ptr = buffer;
    suffix->length = new_len;
    suffix->capacity = new_capacity;
    return suffix;
}

bool set_failed_bitmap_bit(VfsFailedBitmap& bitmap,
                           std::uint32_t bit_index,
                           const VfsSecondaryLoaderHooks& hooks) {
    const std::uint32_t required_bits = bit_index + 1u;
    if (hooks.ensure_bitmap_bits_override != nullptr) {
        if (!hooks.ensure_bitmap_bits_override(&bitmap, required_bits, hooks.user_data)) {
            return false;
        }
    } else if (required_bits > bitmap.bit_count) {
        const std::uint32_t needed_words = (required_bits + 31u) >> 5u;
        if (needed_words > bitmap.word_count) {
            const std::size_t bytes =
                static_cast<std::size_t>(needed_words) * sizeof(std::uint32_t);
            auto* const fresh = static_cast<std::uint32_t*>(
                wide_alloc_bytes(bytes, hooks.allocate_storage, hooks.user_data));
            if (fresh == nullptr) {
                return false;
            }
            std::memset(fresh, 0, bytes);
            if (bitmap.words != nullptr && bitmap.word_count > 0u) {
                std::memcpy(fresh,
                            bitmap.words,
                            static_cast<std::size_t>(bitmap.word_count) * sizeof(std::uint32_t));
                wide_free_bytes(bitmap.words, hooks.delete_storage, hooks.user_data);
            }
            bitmap.words = fresh;
            bitmap.word_count = needed_words;
        }
        bitmap.bit_count = required_bits;
    }

    if (bitmap.words == nullptr) {
        return false;
    }
    const std::uint32_t word_index = bit_index >> 5u;
    const std::uint32_t mask = 1u << (bit_index & 31u);
    bitmap.words[word_index] = (bitmap.words[word_index] & ~mask) | mask;
    return true;
}

bool reallocate_secondary_mounts_default(SecondaryMountVector& mounts,
                                         std::uint32_t new_capacity,
                                         SaveAllocateFn allocate,
                                         FreeStorageFn deallocate,
                                         void* user_data) {
    const std::size_t count =
        mounts.begin != nullptr ? static_cast<std::size_t>(mounts.end - mounts.begin) : 0u;
    SecondaryMountRecord* replacement = nullptr;
    if (new_capacity != 0u) {
        const std::size_t bytes =
            static_cast<std::size_t>(new_capacity) * sizeof(SecondaryMountRecord);
        replacement = static_cast<SecondaryMountRecord*>(
            wide_alloc_bytes(bytes, allocate, user_data));
        if (replacement == nullptr) {
            return false;
        }
        if (count > 0u && mounts.begin != nullptr) {
            std::memcpy(replacement, mounts.begin, count * sizeof(SecondaryMountRecord));
        }
    }

    if (mounts.begin != nullptr) {
        wide_free_bytes(mounts.begin, deallocate, user_data);
    }
    mounts.begin = replacement;
    mounts.end = replacement != nullptr ? (replacement + count) : nullptr;
    mounts.capacity_end = replacement != nullptr ? (replacement + new_capacity) : nullptr;
    return true;
}

void dispose_secondary_record_inlined(VfsRecord* record, const VfsSecondaryLoaderHooks& hooks) {
    if (record == nullptr) {
        return;
    }
    if (hooks.dispose_record_override != nullptr) {
        (void)hooks.dispose_record_override(record, hooks.user_data);
        return;
    }
    if (record->storage != nullptr) {
        if (hooks.release_storage_override != nullptr) {
            (void)hooks.release_storage_override(record, hooks.user_data);
        } else {
            (void)release_storage(record, hooks.vfs_hooks);
        }
    }
    VfsRecordInner* const inner = record->inner;
    if (inner != nullptr) {
        if (hooks.vfs_hooks.close_handle != nullptr) {
            (void)hooks.vfs_hooks.close_handle(inner->secondary_handle, hooks.vfs_hooks.user_data);
            (void)hooks.vfs_hooks.close_handle(inner->file_handle, hooks.vfs_hooks.user_data);
        }
        if (hooks.vfs_hooks.free_storage != nullptr) {
            hooks.vfs_hooks.free_storage(inner->buffer_6c, hooks.vfs_hooks.user_data);
            hooks.vfs_hooks.free_storage(inner->buffer_70, hooks.vfs_hooks.user_data);
            hooks.vfs_hooks.free_storage(inner, hooks.vfs_hooks.user_data);
        }
    }
    if (hooks.vfs_hooks.free_storage != nullptr) {
        hooks.vfs_hooks.free_storage(record, hooks.vfs_hooks.user_data);
    }
}

void dispose_secondary_archive_index(ArchiveIndex* index, const VfsSecondaryLoaderHooks& hooks) {
    if (index == nullptr) {
        return;
    }
    if (hooks.dispose_archive_index_override != nullptr) {
        hooks.dispose_archive_index_override(index, hooks.user_data);
        return;
    }
    auto delete_array = [&hooks](void* ptr) {
        if (hooks.delete_array_storage != nullptr) {
            hooks.delete_array_storage(ptr, hooks.user_data);
        } else if (hooks.delete_storage != nullptr) {
            hooks.delete_storage(ptr, hooks.user_data);
        } else {
            ::operator delete[](ptr);
        }
    };
    delete_array(const_cast<char*>(index->names));
    index->names = nullptr;
    delete_array(index->records);
    index->records = nullptr;
    delete_array(index->entries);
    index->entries = nullptr;
    wide_free_bytes(index, hooks.delete_storage, hooks.user_data);
}

void set_corrupt_pack_error(VfsSecondaryManager& manager,
                            const WideStringStorage& dat_path,
                            const VfsSecondaryLoaderHooks& hooks) {
    static constexpr char16_t kQuotePrefix[] = u"'";
    static constexpr char16_t kCorruptSuffix[] = u"' is corrupt!";

    // Original 0x561e50: "'" + dat_path
    WideStringStorage quoted{};
    (void)wide_assign_units(quoted,
                            kQuotePrefix,
                            1u,
                            hooks.allocate_storage,
                            hooks.delete_storage,
                            hooks.user_data);
    (void)wide_append_units(quoted,
                            wide_cstr(dat_path),
                            dat_path.length,
                            hooks.allocate_storage,
                            hooks.delete_storage,
                            hooks.user_data);

    // Original 0x561f40: quoted + "' is corrupt!" moved into full_error
    WideStringStorage full_error{};
    WideAppendMoveHooks append_hooks{};
    append_hooks.allocate_storage = hooks.allocate_storage;
    append_hooks.delete_storage = hooks.delete_storage;
    append_hooks.user_data = hooks.user_data;
    (void)append_terminated_wide_and_move(&full_error, &quoted, kCorruptSuffix, append_hooks);

    // Move-assign into manager.error_message (original 0x55f008..0x55f03d)
    if (&manager.error_message != &full_error) {
        wide_reset_inline(manager.error_message, hooks.delete_storage, hooks.user_data);
        (void)wide_move_construct(&manager.error_message, &full_error);
    }

    wide_reset_inline(full_error, hooks.delete_storage, hooks.user_data);
    wide_reset_inline(quoted, hooks.delete_storage, hooks.user_data);
}

bool reallocate_pointer_vector(VfsPointerVector& vector,
                               std::uint32_t new_capacity,
                               const VfsOperationQueueHooks& hooks) {
    if (hooks.reallocate_override != nullptr) {
        return hooks.reallocate_override(&vector, new_capacity, hooks.user_data);
    }

    const std::size_t count =
        vector.begin != nullptr ? static_cast<std::size_t>(vector.end - vector.begin) : 0u;
    void** replacement = nullptr;
    if (new_capacity != 0u) {
        const std::size_t bytes = static_cast<std::size_t>(new_capacity) * sizeof(void*);
        replacement =
            static_cast<void**>(wide_alloc_bytes(bytes, hooks.allocate_storage, hooks.user_data));
        if (replacement == nullptr) {
            return false;
        }
        if (count > 0u && vector.begin != nullptr) {
            std::memcpy(replacement, vector.begin, count * sizeof(void*));
        }
    }

    if (vector.begin != nullptr) {
        wide_free_bytes(vector.begin, hooks.delete_storage, hooks.user_data);
    }
    vector.begin = replacement;
    vector.end = replacement != nullptr ? (replacement + count) : nullptr;
    vector.capacity_end = replacement != nullptr ? (replacement + new_capacity) : nullptr;
    return true;
}

bool ensure_pointer_vector_one_spare(VfsPointerVector& vector,
                                     const VfsOperationQueueHooks& hooks) {
    if (vector.end != vector.capacity_end) {
        return true;
    }

    const std::uint32_t size =
        vector.begin != nullptr ? static_cast<std::uint32_t>(vector.end - vector.begin) : 0u;
    if (kVfsPointerVectorMaxCapacity - size < 1u) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kVfsFastVectorTooLongMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t capacity =
        vector.begin != nullptr ? static_cast<std::uint32_t>(vector.capacity_end - vector.begin)
                                : 0u;
    const std::uint32_t required = size + 1u;
    const std::uint32_t half = capacity >> 1u;
    const std::uint32_t grown =
        (kVfsPointerVectorMaxCapacity - half < capacity) ? 0u : (capacity + half);
    const std::uint32_t new_capacity = grown < required ? required : grown;
    return reallocate_pointer_vector(vector, new_capacity, hooks);
}

void erase_first_pointer_match(VfsPointerVector& vector, void* target) {
    for (void** cursor = vector.begin; cursor != vector.end; ++cursor) {
        if (*cursor == target) {
            const std::size_t tail_count = static_cast<std::size_t>(vector.end - (cursor + 1));
            if (tail_count > 0u) {
                std::memmove(cursor, cursor + 1, tail_count * sizeof(void*));
            }
            --vector.end;
            return;
        }
    }
}

} // namespace

// Original VA 0x536220, RVA 0x136220, Decomp/native/path_compose.S.
WideStringStorage* path_compose(WideStringStorage* result,
                                const WideStringStorage* prefix,
                                WideStringStorage* suffix,
                                const PathComposeHooks& hooks) {
    if (result == nullptr) {
        return nullptr;
    }

    WideStringStorage* const prepended =
        hooks.wide_prepend_override != nullptr
            ? hooks.wide_prepend_override(suffix, prefix, hooks.user_data)
            : wide_prepend_default(
                  suffix, prefix, hooks.allocate_storage, hooks.delete_storage, hooks.user_data);

    if (hooks.wide_move_override != nullptr) {
        (void)hooks.wide_move_override(result, prepended, hooks.user_data);
    } else {
        (void)wide_move_construct(result, prepended);
    }
    return result;
}

// Original VA 0x561f40, RVA 0x161f40, Decomp/native/wide_string_assign_terminated_561f40.S.
WideStringStorage* append_terminated_wide_and_move(WideStringStorage* result,
                                                   WideStringStorage* prefix,
                                                   const char16_t* suffix,
                                                   const WideAppendMoveHooks& hooks) {
    if (result == nullptr) {
        return nullptr;
    }

    const std::uint32_t suffix_len = wide_cstr_length(suffix);
    WideStringStorage* appended = prefix;
    if (hooks.wide_append_override != nullptr) {
        appended = hooks.wide_append_override(prefix, suffix, suffix_len, hooks.user_data);
    } else if (prefix != nullptr && suffix_len > 0u) {
        (void)wide_append_units(*prefix,
                                suffix,
                                suffix_len,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
    }

    if (hooks.wide_move_override != nullptr) {
        (void)hooks.wide_move_override(result, appended, hooks.user_data);
    } else {
        (void)wide_move_construct(result, appended);
    }
    return result;
}

// Original VA 0x561d40, RVA 0x161d40, Decomp/native/vfs_directory_path_construct.S.
WideStringStorage* vfs_directory_path_construct(WideStringStorage* result,
                                                const WideStringStorage* prefix,
                                                const char16_t* suffix,
                                                const VfsDirectoryPathHooks& hooks) {
    if (result == nullptr) {
        return nullptr;
    }

    result->capacity = 7u;
    result->length = 0u;
    result->storage.inline_chars[0] = u'\0';

    const std::uint32_t prefix_len = prefix != nullptr ? prefix->length : 0u;
    const std::uint32_t initial_suffix_len = wide_cstr_length(suffix);
    const std::uint32_t total_len = prefix_len + initial_suffix_len;
    const std::uint32_t current_len = result->length;

    if (current_len <= total_len && result->capacity != total_len) {
        if (hooks.wide_reserve_override != nullptr) {
            if (hooks.wide_reserve_override(result, total_len, true, hooks.user_data)) {
                result->length = current_len;
                char16_t* const dst = wide_data_mut(*result);
                if (dst != nullptr) {
                    dst[current_len] = u'\0';
                }
            }
        } else if (total_len >= 8u && total_len > result->capacity) {
            const std::uint32_t new_capacity = total_len | 7u;
            const std::size_t bytes =
                static_cast<std::size_t>(new_capacity + 1u) * sizeof(char16_t);
            auto* const buffer = static_cast<char16_t*>(
                wide_alloc_bytes(bytes, hooks.allocate_storage, hooks.user_data));
            if (buffer != nullptr) {
                buffer[0] = u'\0';
                result->storage.heap_ptr = buffer;
                result->capacity = new_capacity;
                result->length = current_len;
            }
        }
    }

    if (hooks.wide_append_string_override != nullptr) {
        (void)hooks.wide_append_string_override(result, prefix, 0u, 0xffffffffu, hooks.user_data);
    } else if (prefix != nullptr && prefix->length > 0u) {
        (void)wide_append_units(*result,
                                wide_cstr(*prefix),
                                prefix->length,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
    }

    const std::uint32_t final_suffix_len = wide_cstr_length(suffix);
    if (hooks.wide_append_pointer_override != nullptr) {
        (void)hooks.wide_append_pointer_override(result, suffix, final_suffix_len, hooks.user_data);
    } else if (final_suffix_len > 0u) {
        (void)wide_append_units(*result,
                                suffix,
                                final_suffix_len,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);
    }

    return result;
}

// Original VA 0x55e130, RVA 0x15e130, Decomp/native/vfs_directory_discover.S.
void vfs_directory_discover(const WideStringStorage* base_dir,
                            VfsDirectoryRecordVector* out_records,
                            const VfsDirectoryDiscoverHooks& hooks) {
    if (base_dir == nullptr || out_records == nullptr || hooks.find_first_file == nullptr) {
        return;
    }

    SaveAllocateFn const alloc_fn = hooks.allocate_storage;
    FreeStorageFn const free_fn = hooks.delete_storage;

    VfsDirectoryPathHooks path_hooks = hooks.path_hooks;
    if (path_hooks.allocate_storage == nullptr) {
        path_hooks.allocate_storage = alloc_fn;
        path_hooks.delete_storage = free_fn;
        if (path_hooks.user_data == nullptr) {
            path_hooks.user_data = hooks.user_data;
        }
    }

    DirectoryRecordVectorHooks vector_hooks = hooks.vector_hooks;
    if (vector_hooks.allocate == nullptr && alloc_fn != nullptr) {
        vector_hooks.allocate = alloc_fn;
        vector_hooks.deallocate = free_fn;
        if (vector_hooks.user_data == nullptr) {
            vector_hooks.user_data = hooks.user_data;
        }
    }
    if (vector_hooks.element_destroy_hooks.deallocate == nullptr && free_fn != nullptr) {
        vector_hooks.element_destroy_hooks.deallocate = free_fn;
        vector_hooks.element_destroy_hooks.user_data = hooks.user_data;
    }

    static constexpr char16_t kVfsPrefix[] = u"vfs";
    static constexpr char16_t kWildcard = u'*';
    static constexpr char16_t kDatSuffix[] = u".dat";

    WideStringStorage pattern{};
    (void)wide_assign_units(
        pattern, wide_cstr(*base_dir), base_dir->length, alloc_fn, free_fn, hooks.user_data);
    (void)wide_append_units(pattern, kVfsPrefix, 3u, alloc_fn, free_fn, hooks.user_data);
    (void)wide_append_units(pattern, &kWildcard, 1u, alloc_fn, free_fn, hooks.user_data);
    (void)wide_append_units(pattern, kDatSuffix, 4u, alloc_fn, free_fn, hooks.user_data);

    VfsFindData find_data{};
    const std::uint32_t handle =
        hooks.find_first_file(wide_cstr(pattern), &find_data, hooks.user_data);
    if (handle == kVfsInvalidFindHandle) {
        wide_reset_inline(pattern, free_fn, hooks.user_data);
        return;
    }

    do {
        if ((find_data.file_attributes & kVfsFileAttributeDirectory) == 0u) {
            char16_t* last_dot = nullptr;
            for (std::size_t i = 0u; i < 260u && find_data.file_name[i] != u'\0'; ++i) {
                if (find_data.file_name[i] == u'.') {
                    last_dot = &find_data.file_name[i];
                }
            }

            if (last_dot != nullptr) {
                *last_dot = u'\0';
                const std::uint32_t stem_len =
                    static_cast<std::uint32_t>(last_dot - find_data.file_name);
                if (stem_len >= 3u) {
                    const std::uint32_t suffix_len = stem_len - 3u;
                    const char16_t* const hex = find_data.file_name + 3u;
                    if (hex[0] == u'\0') {
                        const std::uint32_t base_index = kVfsBasePackSentinelIndex;
                        WideStringStorage built_path{};
                        (void)vfs_directory_path_construct(
                            &built_path, base_dir, find_data.file_name, path_hooks);
                        VfsDirectoryRecord record{};
                        (void)construct_directory_record(
                            &record, &base_index, &built_path, hooks.record_hooks);
                        (void)append_directory_record(*out_records, record, vector_hooks);
                        wide_reset_inline(record.path, free_fn, hooks.user_data);
                        wide_reset_inline(built_path, free_fn, hooks.user_data);
                    } else if (suffix_len <= kVfsMaxPatchHexDigits) {
                        std::uint32_t shift = suffix_len * 4u - 4u;
                        std::uint32_t parsed_index = 0u;
                        bool valid_hex = true;
                        for (const char16_t* cur = hex; *cur != u'\0'; ++cur) {
                            const std::uint16_t raw = static_cast<std::uint16_t>(*cur);
                            const std::uint32_t lowered =
                                (raw >= u'A' && raw <= u'Z') ? static_cast<std::uint32_t>(raw + 32u)
                                                             : static_cast<std::uint32_t>(raw);
                            std::uint32_t digit = 0u;
                            if (lowered >= static_cast<std::uint32_t>('0') &&
                                lowered <= static_cast<std::uint32_t>('9')) {
                                digit = lowered - static_cast<std::uint32_t>('0');
                            } else if (lowered >= static_cast<std::uint32_t>('a') &&
                                       lowered <= static_cast<std::uint32_t>('f')) {
                                digit = lowered - static_cast<std::uint32_t>('a') + 10u;
                            } else {
                                valid_hex = false;
                                break;
                            }
                            parsed_index |= (digit << (shift & 31u));
                            shift -= 4u;
                        }

                        if (valid_hex && parsed_index != 0u) {
                            const std::size_t count =
                                out_records->begin != nullptr
                                    ? static_cast<std::size_t>(out_records->end -
                                                               out_records->begin)
                                    : 0u;
                            bool inserted = false;
                            for (std::size_t i = 0u; i < count; ++i) {
                                if (out_records->begin[i].index > parsed_index) {
                                    WideStringStorage built_path{};
                                    (void)vfs_directory_path_construct(
                                        &built_path, base_dir, find_data.file_name, path_hooks);
                                    VfsDirectoryRecord record{};
                                    (void)construct_directory_record(
                                        &record, &parsed_index, &built_path, hooks.record_hooks);
                                    VfsDirectoryRecord* inserted_ptr = nullptr;
                                    (void)insert_directory_record(*out_records,
                                                                  &inserted_ptr,
                                                                  &out_records->begin[i],
                                                                  record,
                                                                  vector_hooks);
                                    wide_reset_inline(record.path, free_fn, hooks.user_data);
                                    wide_reset_inline(built_path, free_fn, hooks.user_data);
                                    inserted = true;
                                    break;
                                }
                            }
                            if (!inserted) {
                                WideStringStorage built_path{};
                                (void)vfs_directory_path_construct(
                                    &built_path, base_dir, find_data.file_name, path_hooks);
                                VfsDirectoryRecord record{};
                                (void)construct_directory_record(
                                    &record, &parsed_index, &built_path, hooks.record_hooks);
                                (void)append_directory_record(*out_records, record, vector_hooks);
                                wide_reset_inline(record.path, free_fn, hooks.user_data);
                                wide_reset_inline(built_path, free_fn, hooks.user_data);
                            }
                        }
                    }
                }
            }
        }
    } while (hooks.find_next_file != nullptr &&
             hooks.find_next_file(handle, &find_data, hooks.user_data) != 0);

    if (hooks.find_close != nullptr) {
        (void)hooks.find_close(handle, hooks.user_data);
    }

    if (out_records->begin != out_records->end) {
        VfsDirectoryRecord* const last = out_records->end - 1;
        if (last->index == kVfsBasePackSentinelIndex) {
            last->index = 0u;
        }
    }

    wide_reset_inline(pattern, free_fn, hooks.user_data);
}

// Original VA 0x55ed80, RVA 0x15ed80, Decomp/native/vfs_secondary_loader.S.
void vfs_secondary_loader(VfsSecondaryManager* manager,
                          const WideStringStorage* base_dir,
                          const VfsSecondaryLoaderHooks& hooks) {
    if (manager == nullptr) {
        return;
    }

    VfsDirectoryRecordVector discovered{};
    if (hooks.discover_override != nullptr) {
        hooks.discover_override(base_dir, &discovered, hooks.user_data);
    } else {
        VfsDirectoryDiscoverHooks discover_hooks = hooks.discover_hooks;
        if (discover_hooks.allocate_storage == nullptr) {
            discover_hooks.allocate_storage = hooks.allocate_storage;
            discover_hooks.delete_storage = hooks.delete_storage;
            if (discover_hooks.user_data == nullptr) {
                discover_hooks.user_data = hooks.user_data;
            }
        }
        vfs_directory_discover(base_dir, &discovered, discover_hooks);
    }

    auto cleanup_discovered = [&discovered, &hooks]() {
        if (discovered.begin != nullptr) {
            for (VfsDirectoryRecord* cur = discovered.begin; cur != discovered.end; ++cur) {
                wide_reset_inline(cur->path, hooks.delete_storage, hooks.user_data);
            }
            wide_free_bytes(discovered.begin, hooks.delete_storage, hooks.user_data);
            discovered.begin = nullptr;
            discovered.end = nullptr;
            discovered.capacity_end = nullptr;
        }
    };

    const std::size_t discovered_count =
        discovered.begin != nullptr
            ? static_cast<std::size_t>(discovered.end - discovered.begin)
            : 0u;
    const std::size_t current_mounts =
        manager->mounts.begin != nullptr
            ? static_cast<std::size_t>(manager->mounts.end - manager->mounts.begin)
            : 0u;
    const std::size_t current_capacity =
        manager->mounts.begin != nullptr
            ? static_cast<std::size_t>(manager->mounts.capacity_end - manager->mounts.begin)
            : 0u;
    const std::size_t required_capacity = current_mounts + discovered_count;

    if (current_capacity < required_capacity) {
        if (required_capacity > kVfsMountVectorMaxCapacity) {
            if (hooks.on_length_error != nullptr) {
                hooks.on_length_error(kDirectoryRecordVectorTooLongMessage, hooks.user_data);
            }
            cleanup_discovered();
            return;
        }
        const bool reallocated =
            hooks.reallocate_mounts_override != nullptr
                ? hooks.reallocate_mounts_override(&manager->mounts,
                                                   static_cast<std::uint32_t>(required_capacity),
                                                   hooks.user_data)
                : reallocate_secondary_mounts_default(manager->mounts,
                                                      static_cast<std::uint32_t>(required_capacity),
                                                      hooks.allocate_storage,
                                                      hooks.delete_storage,
                                                      hooks.user_data);
        if (!reallocated) {
            cleanup_discovered();
            return;
        }
    }

    VfsDirectoryPathHooks path_hooks{};
    path_hooks.allocate_storage = hooks.allocate_storage;
    path_hooks.delete_storage = hooks.delete_storage;
    path_hooks.user_data = hooks.user_data;

    static constexpr char16_t kDatSuffix[] = u".dat";
    static constexpr char16_t kZipSuffix[] = u".zip";

    for (std::size_t entry_i = 0u; entry_i < discovered_count; ++entry_i) {
        const VfsDirectoryRecord& entry = discovered.begin[entry_i];
        SecondaryMountRecord local_mount{};
        local_mount.patch_index = entry.index;

        WideStringStorage dat_path{};
        (void)vfs_directory_path_construct(&dat_path, &entry.path, kDatSuffix, path_hooks);

        WideStringStorage dat_path_copy{};
        (void)wide_assign_units(dat_path_copy,
                                wide_cstr(dat_path),
                                dat_path.length,
                                hooks.allocate_storage,
                                hooks.delete_storage,
                                hooks.user_data);

        const bool header_loaded =
            hooks.load_dat_header != nullptr
                ? hooks.load_dat_header(manager, &local_mount, &dat_path_copy, hooks.user_data)
                : false;
        wide_reset_inline(dat_path_copy, hooks.delete_storage, hooks.user_data);

        if (!header_loaded) {
            (void)set_failed_bitmap_bit(manager->failed_bitmap, local_mount.patch_index, hooks);
            wide_reset_inline(dat_path, hooks.delete_storage, hooks.user_data);
            continue;
        }

        WideStringStorage zip_path{};
        (void)vfs_directory_path_construct(&zip_path, &entry.path, kZipSuffix, path_hooks);

        local_mount.primary_record =
            hooks.open_archive_record != nullptr
                ? hooks.open_archive_record(wide_cstr(zip_path), hooks.user_data)
                : nullptr;
        local_mount.secondary_record =
            hooks.open_archive_record != nullptr
                ? hooks.open_archive_record(wide_cstr(zip_path), hooks.user_data)
                : nullptr;

        if (local_mount.primary_record == nullptr || local_mount.secondary_record == nullptr) {
            set_corrupt_pack_error(*manager, dat_path, hooks);
            dispose_secondary_record_inlined(local_mount.secondary_record, hooks);
            dispose_secondary_record_inlined(local_mount.primary_record, hooks);
            dispose_secondary_archive_index(local_mount.index, hooks);
            (void)set_failed_bitmap_bit(manager->failed_bitmap, local_mount.patch_index, hooks);
        } else {
            const bool verified =
                hooks.verify_mount != nullptr
                    ? hooks.verify_mount(&local_mount, hooks.user_data)
                    : false;
            if (!verified) {
                set_corrupt_pack_error(*manager, dat_path, hooks);
                if (hooks.dispose_record_override != nullptr) {
                    (void)hooks.dispose_record_override(local_mount.secondary_record,
                                                        hooks.user_data);
                    (void)hooks.dispose_record_override(local_mount.primary_record,
                                                        hooks.user_data);
                } else {
                    (void)dispose_record(local_mount.secondary_record, hooks.vfs_hooks);
                    (void)dispose_record(local_mount.primary_record, hooks.vfs_hooks);
                }
                dispose_secondary_archive_index(local_mount.index, hooks);
                (void)set_failed_bitmap_bit(
                    manager->failed_bitmap, local_mount.patch_index, hooks);
            } else {
                const std::size_t mount_count =
                    manager->mounts.begin != nullptr
                        ? static_cast<std::size_t>(manager->mounts.end - manager->mounts.begin)
                        : 0u;
                std::size_t insert_index = mount_count;
                for (std::size_t i = 0u; i < mount_count; ++i) {
                    if (manager->mounts.begin[i].patch_index <= local_mount.patch_index) {
                        insert_index = i;
                        break;
                    }
                }

                if (hooks.insert_mount_override != nullptr) {
                    (void)hooks.insert_mount_override(
                        &manager->mounts, insert_index, local_mount, hooks.user_data);
                } else if (manager->mounts.end != manager->mounts.capacity_end) {
                    const std::size_t tail = mount_count - insert_index;
                    if (tail > 0u) {
                        std::memmove(manager->mounts.begin + insert_index + 1u,
                                     manager->mounts.begin + insert_index,
                                     tail * sizeof(SecondaryMountRecord));
                    }
                    manager->mounts.begin[insert_index] = local_mount;
                    ++manager->mounts.end;
                }
            }
        }

        wide_reset_inline(zip_path, hooks.delete_storage, hooks.user_data);
        wide_reset_inline(dat_path, hooks.delete_storage, hooks.user_data);
    }

    cleanup_discovered();
}

// Original VA 0x561170, RVA 0x161170, Decomp/native/fast_vector_erase.S.
bool vfs_update_operation_queue(VfsOperationQueue* queue,
                                const VfsOperationQueueHooks& hooks) {
    if (queue == nullptr) {
        return false;
    }

    queue->iterating = 1u;
    if (hooks.on_tick_task != nullptr) {
        for (void** cursor = queue->active.begin; cursor != queue->active.end; ++cursor) {
            hooks.on_tick_task(*cursor, hooks.user_data);
        }
    }
    queue->iterating = 0u;

    for (void** src = queue->pending_add.begin; src != queue->pending_add.end; ++src) {
        const std::uintptr_t src_addr = reinterpret_cast<std::uintptr_t>(src);
        const std::uintptr_t active_begin_addr =
            reinterpret_cast<std::uintptr_t>(queue->active.begin);
        const std::uintptr_t active_end_addr = reinterpret_cast<std::uintptr_t>(queue->active.end);
        const bool is_alias = (src_addr < active_end_addr) && (src_addr >= active_begin_addr);
        std::size_t alias_index = 0u;
        if (is_alias) {
            alias_index = static_cast<std::size_t>((src_addr - active_begin_addr) / sizeof(void*));
        }

        if (!ensure_pointer_vector_one_spare(queue->active, hooks)) {
            return false;
        }

        if (queue->active.end != nullptr) {
            *queue->active.end = is_alias ? queue->active.begin[alias_index] : *src;
        }
        ++queue->active.end;
    }
    queue->pending_add.end = queue->pending_add.begin;

    for (void** rem = queue->pending_remove.begin; rem != queue->pending_remove.end; ++rem) {
        erase_first_pointer_match(queue->active, *rem);
    }
    queue->pending_remove.end = queue->pending_remove.begin;

    if (queue->priority_task != nullptr) {
        void* const promoted = queue->priority_task;
        erase_first_pointer_match(queue->active, promoted);

        if (hooks.insert_front_override != nullptr) {
            if (!hooks.insert_front_override(&queue->active, promoted, hooks.user_data)) {
                return false;
            }
        } else {
            if (!ensure_pointer_vector_one_spare(queue->active, hooks)) {
                return false;
            }
            const std::size_t count =
                static_cast<std::size_t>(queue->active.end - queue->active.begin);
            if (count > 0u) {
                std::memmove(queue->active.begin + 1u, queue->active.begin, count * sizeof(void*));
            }
            queue->active.begin[0] = promoted;
            ++queue->active.end;
        }
        queue->priority_task = nullptr;
    }

    if (queue->current_task == nullptr && queue->active.begin != queue->active.end) {
        queue->current_task = queue->active.begin[0];
        if (hooks.on_start_task != nullptr) {
            hooks.on_start_task(queue->current_task, hooks.user_data);
        }
    }

    return true;
}

} // namespace rr::recovered::vfs
