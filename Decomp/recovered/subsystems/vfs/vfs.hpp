#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer VFS record, zlib
// stream disposal, directory record construction, and save-device I/O
// (VAs 0x5b57f0, 0x598770, 0x598ba0, 0x561e30, 0x535770, 0x5357a0, 0x535d80, 0x535de0).
#include "../common/types.hpp"
#include <cstdint>

namespace rr::recovered::vfs {

inline constexpr int kZStreamOk = 0;
inline constexpr int kZStreamError = -2;
inline constexpr std::int32_t kVfsOk = 0;
inline constexpr std::int32_t kVfsNullError = -102;
inline constexpr std::uint32_t kWsSaveDevicePrimaryVtable = 0x009ffe2cu;
inline constexpr std::uint32_t kWsSaveDeviceSecondaryVtable = 0x009ffe6cu;
inline constexpr std::uint32_t kElSaveDeviceVtable = 0x009f99d8u;

struct InflateState {
    std::uint8_t reserved_00[0x34]{};
    void* window = nullptr;
};

using ZAllocFn = void* (*)(void* opaque, unsigned item_count, unsigned item_size);
using ZFreeFn = void (*)(void* opaque, void* address);

struct ZStream {
    std::uint8_t* next_in = nullptr;
    std::uint32_t avail_in = 0;
    std::uint32_t total_in = 0;
    std::uint8_t* next_out = nullptr;
    std::uint32_t avail_out = 0;
    std::uint32_t total_out = 0;
    char* msg = nullptr;
    InflateState* state = nullptr;
    ZAllocFn zalloc = nullptr;
    ZFreeFn zfree = nullptr;
    void* opaque = nullptr;
};

struct VfsRecordStorage {
    void* buffer = nullptr;
    ZStream stream{};
    std::uint32_t inflate_initialized = 0;
};

struct VfsRecordInner {
    std::uint32_t file_handle = 0;
    std::uint32_t secondary_handle = 0;
    void* buffer_6c = nullptr;
    void* buffer_70 = nullptr;
};

struct VfsRecord {
    VfsRecordInner* inner = nullptr;
    VfsRecordStorage* storage = nullptr;
};

using CloseHandleFn = std::int32_t (*)(std::uint32_t handle, void* user_data);
using FreeStorageFn = void (*)(void* block, void* user_data);
using InflateEndFn = int (*)(ZStream* stream);

struct VfsHooks {
    CloseHandleFn close_handle = nullptr;
    FreeStorageFn free_storage = nullptr;
    InflateEndFn inflate_end_override = nullptr;
    void* user_data = nullptr;
};

/// Releases a zlib 1.2.8 inflate stream (original VA 0x5b57f0), reloading
/// stream fields after freeing an optional sliding window.
int inflate_end(ZStream* stream);

/// Releases optional VFS decompression storage at record->storage (original
/// VA 0x598ba0), reloading inflate_initialized after freeing buffer.
std::int32_t release_storage(VfsRecord* record, const VfsHooks& hooks);

/// Disposes an entire VFS record, optional storage, handles, and buffers
/// (original VA 0x598770).
std::int32_t dispose_record(VfsRecord* record, const VfsHooks& hooks);

/// Portable UTF-16 small-string storage (inline capacity < 8, heap >= 8).
struct WideStringStorage {
    union Storage {
        char16_t inline_chars[8]{};
        char16_t* heap_ptr;
    } storage{};
    std::uint32_t length = 0;
    std::uint32_t capacity = 7;
};

/// VFS directory entry pairing an index/tag with its wide path.
struct VfsDirectoryRecord {
    std::uint32_t index = 0;
    WideStringStorage path{};
};

using WideMoveConstructFn = WideStringStorage* (*)(WideStringStorage* dst,
                                                   WideStringStorage* src,
                                                   void* user_data);

struct DirectoryRecordHooks {
    WideMoveConstructFn wide_move_override = nullptr;
    void* user_data = nullptr;
};

/// Portable representation of wsSaveDevice / elSaveDevicePC.
struct SaveDevice {
    std::uint32_t primary_vtable = 0;
    std::uint8_t enabled = 0;
    std::uint8_t reserved_05[3]{};
    std::uint32_t secondary_vtable = 0;
    std::uint32_t mode = 0;
    void* stream = nullptr;
    WideStringStorage first{};
    WideStringStorage second{};
};

using SaveDeviceDestructFn = void (*)(SaveDevice* device, void* user_data);

struct SaveDeviceDisposeHooks {
    FreeStorageFn delete_storage = nullptr;
    SaveDeviceDestructFn destruct_override = nullptr;
    void* user_data = nullptr;
};

using SaveSeekFn =
    std::int32_t (*)(void* stream, std::int32_t offset, std::int32_t origin, void* user_data);
using SaveReadFn = std::uint32_t (*)(void* buffer,
                                     std::uint32_t element_size,
                                     std::uint32_t element_count,
                                     void* stream,
                                     void* user_data);
using SaveErrorFn = std::int32_t (*)(void* stream, void* user_data);
using SaveWriteFn = std::uint32_t (*)(const void* buffer,
                                      std::uint32_t element_size,
                                      std::uint32_t element_count,
                                      void* stream,
                                      void* user_data);

struct SaveDeviceIoHooks {
    SaveSeekFn seek = nullptr;
    SaveReadFn read = nullptr;
    SaveErrorFn error = nullptr;
    SaveWriteFn write = nullptr;
    void* user_data = nullptr;
};

/// Move-constructs a UTF-16 small-string (original VA 0x44f6f0).
WideStringStorage* wide_move_construct(WideStringStorage* dst, WideStringStorage* src);

/// Constructs a VfsDirectoryRecord from an entry index and moved wide path
/// (original VA 0x561e30).
VfsDirectoryRecord* construct_directory_record(VfsDirectoryRecord* record,
                                               const std::uint32_t* entry_index,
                                               WideStringStorage* source_path,
                                               const DirectoryRecordHooks& hooks = {});

/// Non-deleting SaveDevice destructor (original VA 0x5357a0).
void save_device_destruct(SaveDevice* device, const SaveDeviceDisposeHooks& hooks);

/// SaveDevice scalar deleting destructor (original VA 0x535770).
SaveDevice* save_device_dispose(SaveDevice* device,
                                std::uint32_t flags,
                                const SaveDeviceDisposeHooks& hooks);

/// Seeks to offset from start, reads byte_count bytes, stores *bytes_read,
/// and returns whether stream error indicator is clear (original VA 0x535d80).
bool save_device_read(SaveDevice* device,
                      std::int32_t offset,
                      void* buffer,
                      std::uint32_t byte_count,
                      std::uint32_t* bytes_read,
                      const SaveDeviceIoHooks& hooks);

/// Seeks to offset from start, writes byte_count bytes, and returns whether
/// all requested bytes were written (original VA 0x535de0).
bool save_device_write(SaveDevice* device,
                       std::int32_t offset,
                       const void* buffer,
                       std::uint32_t byte_count,
                       const SaveDeviceIoHooks& hooks);

} // namespace rr::recovered::vfs
