#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer VFS record & zlib
// stream disposal (VAs 0x5b57f0, 0x598770, and 0x598ba0).
#include "../common/types.hpp"
#include <cstdint>

namespace rr::recovered::vfs {

inline constexpr int kZStreamOk = 0;
inline constexpr int kZStreamError = -2;
inline constexpr std::int32_t kVfsOk = 0;
inline constexpr std::int32_t kVfsNullError = -102;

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

} // namespace rr::recovered::vfs
