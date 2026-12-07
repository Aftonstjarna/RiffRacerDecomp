#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer VFS record, zlib
// stream disposal, directory record construction/vector management/rotation,
// directory discovery, secondary packfile loading, operation queue ticking,
// wide path composition, narrow path slash normalization, wide-string buffer
// swap, archive traversal/reading/verification/range-copy, and save-device
// lifecycle/I/O.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::vfs {

inline constexpr int kZStreamOk = 0;
inline constexpr int kZStreamError = -2;
inline constexpr std::int32_t kVfsOk = 0;
inline constexpr std::int32_t kVfsEndOfList = -100;
inline constexpr std::int32_t kVfsNullError = -102;
inline constexpr std::int32_t kVfsBadSignatureError = -103;
inline constexpr std::uint32_t kZipCentralHeaderSignature = 0x02014b50u;
inline constexpr std::uint16_t kArchiveInvalidEntryIndex = 0xffffu;
inline constexpr std::size_t kArchiveRecordStride = 28u;
inline constexpr std::uint32_t kArchiveCentralHeaderSize = 46u;
inline constexpr std::uint32_t kWsSaveDeviceBaseSecondaryVtable = 0x009ffe24u;
inline constexpr std::uint32_t kWsSaveDevicePrimaryVtable = 0x009ffe2cu;
inline constexpr std::uint32_t kWsSaveDeviceSecondaryVtable = 0x009ffe6cu;
inline constexpr std::uint32_t kElSaveDeviceVtable = 0x009f99d8u;
inline constexpr std::uint32_t kDirectoryRecordMaxCapacity = 0x09249249u;
inline constexpr const char* kDirectoryRecordVectorTooLongMessage = "vector<T> too long";
inline constexpr std::uint32_t kSaveDeviceInvalidFileAttributes = 0xffffffffu;
inline constexpr std::uint32_t kSaveDeviceCreateChunkSize = 0x1000u;
inline constexpr std::uint32_t kSaveDeviceModeRead = 1u;
inline constexpr std::uint32_t kSaveDeviceModeUpdate = 2u;
inline constexpr std::uint32_t kSaveDeviceModeReadWrite = 3u;
inline constexpr std::int32_t kSaveDeviceAppDataCsidl = 0x1a;
inline constexpr std::uint32_t kArchiveErrorIoPending = 0x3e5u;
inline constexpr std::int32_t kArchivePrefetchMaxBytes = 0x20000;
inline constexpr std::uint32_t kArchiveMemberMaxCapacity = 0x1fffffffu;
inline constexpr std::uint32_t kArchiveWaitInfinite = 0xffffffffu;
inline constexpr std::uint32_t kVfsInvalidFindHandle = 0xffffffffu;
inline constexpr std::uint32_t kVfsFileAttributeDirectory = 0x10u;
inline constexpr std::uint32_t kVfsBasePackSentinelIndex = 0xffffffffu;
inline constexpr std::uint32_t kVfsMaxPatchHexDigits = 7u;
inline constexpr std::uint32_t kVfsMountVectorMaxCapacity = 0x0cccccccu;
inline constexpr std::uint32_t kVfsPointerVectorMaxCapacity = 0x3fffffffu;
inline constexpr const char* kVfsFastVectorTooLongMessage = "vectorfast<T> too long";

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

using PublishSaveDeviceFn = void (*)(SaveDevice* device, void* user_data);

struct SaveDeviceConstructHooks {
    SaveDevice** active_slot = nullptr;
    PublishSaveDeviceFn publish_active = nullptr;
    void* user_data = nullptr;
};

using SaveCloseFn = std::int32_t (*)(void* stream, void* user_data);

struct SaveDeviceCloseHooks {
    SaveCloseFn close = nullptr;
    void* user_data = nullptr;
};

using SaveTellFn = std::int32_t (*)(void* stream, void* user_data);

struct SaveDeviceSizeHooks {
    SaveSeekFn seek = nullptr;
    SaveTellFn tell = nullptr;
    void* user_data = nullptr;
};

/// Archive directory tree node with packed 18-bit name offset and 14-bit record index.
struct ArchiveEntry {
    std::uint16_t name_offset_low = 0;
    std::uint16_t next = 0;
    std::uint16_t first_child = 0;
    std::uint16_t flags_and_index = 0;
};
static_assert(sizeof(ArchiveEntry) == 8, "ArchiveEntry size mismatch");

/// Archive path-traversal index containing entries, 28-byte records, and packed names.
struct ArchiveIndex {
    ArchiveEntry* entries = nullptr;
    std::uint32_t reserved_04[2]{};
    std::uint8_t* records = nullptr;
    std::uint32_t reserved_10[2]{};
    const char* names = nullptr;
    std::uint32_t reserved_1c[2]{};
    ArchiveEntry root{};
};

/// Mounted archive table entry.
struct MountRecord {
    std::uint32_t reserved_00 = 0;
    std::uint32_t reserved_04 = 0;
    ArchiveIndex* index = nullptr;
    std::uint32_t reserved_0c = 0;
    std::uint32_t reserved_10 = 0;
};

/// Mounted-archive container holding contiguous mount records [begin, end).
struct MountedArchives {
    std::uint8_t reserved_00[0x48]{};
    MountRecord* begin = nullptr;
    MountRecord* end = nullptr;
};

using ArchiveComponentLookupFn = ArchiveEntry* (*)(const ArchiveIndex* index,
                                                   const char* component,
                                                   const ArchiveEntry* parent,
                                                   void* user_data);

struct ArchiveIndexHooks {
    ArchiveComponentLookupFn component_lookup = nullptr;
    void* user_data = nullptr;
};

using ArchiveIndexLookupFn = void* (*)(const ArchiveIndex* index,
                                       const char* path,
                                       void* user_data);

struct MountedArchiveSearchHooks {
    ArchiveIndexLookupFn index_lookup = nullptr;
    ArchiveComponentLookupFn component_lookup = nullptr;
    void* user_data = nullptr;
};

/// Portable Win32 OVERLAPPED subset used by archive_buffer_refill (original VA 0x597e30).
struct ArchiveOverlapped {
    std::uint32_t internal = 0;
    std::uint32_t internal_high = 0;
    std::uint32_t offset_low = 0;
    std::uint32_t offset_high = 0;
    std::uint32_t event_handle = 0;
};

/// Underlying buffered-stream state tracking 64-bit read position, cache window,
/// and asynchronous prefetch state (offsets 0x00..0x6b in original ArchiveState).
struct ArchiveState {
    std::uint32_t file_handle = 0;
    std::uint32_t reserved_04 = 0;
    std::uint32_t file_size_low = 0;
    std::uint32_t file_size_high = 0;
    std::uint32_t last_read_pos_low = 0;
    std::uint32_t last_read_pos_high = 0;
    std::uint8_t* window_buffer = nullptr;
    std::uint32_t window_start_low = 0;
    std::uint32_t window_start_high = 0;
    std::uint32_t window_end_low = 0;
    std::uint32_t window_end_high = 0;
    std::uint32_t position_low = 0;
    std::uint32_t position_high = 0;
    std::uint8_t* prefetch_buffer = nullptr;
    std::uint32_t prefetch_file_handle = 0;
    ArchiveOverlapped overlapped{};
    std::uint32_t prefetch_offset_low = 0;
    std::uint32_t prefetch_offset_high = 0;
    std::uint32_t prefetch_size = 0;
    std::uint32_t prefetch_pending = 0;
    std::int32_t buffer_capacity = 0;
};

/// Selected fields parsed from a 46-byte ZIP central directory record.
struct ArchiveCentralRecord {
    std::uint32_t flags = 0;
    std::uint32_t method = 0;
    std::uint32_t compressed_size = 0;
    std::uint32_t uncompressed_size = 0;
    std::uint32_t variable_length_sum = 0;
};

/// Archive central-directory reader and cursor state.
struct ArchiveReader {
    ArchiveState* state = nullptr;
    std::uint32_t reserved_04 = 0;
    std::uint32_t entry_count = 0;
    std::uint32_t reserved_0c = 0;
    std::uint32_t base_low = 0;
    std::uint32_t base_high = 0;
    std::uint32_t current_index = 0;
    std::uint32_t reserved_1c = 0;
    std::uint32_t record_low = 0;
    std::uint32_t record_high = 0;
    std::uint32_t current_valid = 0;
    std::uint8_t reserved_2c[0x10]{};
    std::uint32_t central_offset = 0;
    ArchiveCentralRecord record{};
    std::uint32_t local_header_offset = 0;
};

/// Archive member descriptor verified against summed central-directory CRCs.
struct ArchiveMember {
    ArchiveReader* reader = nullptr;
    std::uint8_t reserved_04[12]{};
    std::uint32_t expected_sum = 0;
};

using ArchiveReadBytesFn = std::int32_t (*)(ArchiveReader* reader,
                                            std::uint8_t* destination,
                                            std::int32_t count,
                                            void* user_data);

struct ArchiveReaderHooks {
    ArchiveReadBytesFn read_bytes = nullptr;
    void* user_data = nullptr;
};

using ArchiveCentralRecordReadFn = std::int32_t (*)(ArchiveReader* reader,
                                                    ArchiveCentralRecord* record,
                                                    std::uint32_t* local_header_offset,
                                                    void* user_data);
using ArchiveReadLe32Fn = std::int32_t (*)(ArchiveReader* reader,
                                           std::uint32_t* result,
                                           void* user_data);

struct ArchiveMemberVerifyHooks {
    ArchiveReaderHooks reader{};
    ArchiveCentralRecordReadFn read_central_record_override = nullptr;
    ArchiveReadLe32Fn read_le32_override = nullptr;
    void* user_data = nullptr;
};

/// Eight-byte record copied word-by-word by archive_member_copy_range_48a350.
struct WordPair8 {
    std::uint32_t low = 0;
    std::uint32_t high = 0;
};
static_assert(sizeof(WordPair8) == 8, "WordPair8 size mismatch");

/// Move-constructs a UTF-16 small-string (original VA 0x44f6f0).
WideStringStorage* wide_move_construct(WideStringStorage* dst, WideStringStorage* src);

/// Constructs a VfsDirectoryRecord from an entry index and moved wide path
/// (original VA 0x561e30).
VfsDirectoryRecord* construct_directory_record(VfsDirectoryRecord* record,
                                               const std::uint32_t* entry_index,
                                               WideStringStorage* source_path,
                                               const DirectoryRecordHooks& hooks = {});

/// Initializes a SaveDevice and optionally publishes it to an active slot
/// (original VA 0x535710).
SaveDevice* save_device_construct(SaveDevice* device,
                                  const SaveDeviceConstructHooks& hooks = {});

/// Non-deleting SaveDevice destructor (original VA 0x5357a0).
void save_device_destruct(SaveDevice* device, const SaveDeviceDisposeHooks& hooks);

/// SaveDevice scalar deleting destructor (original VA 0x535770).
SaveDevice* save_device_dispose(SaveDevice* device,
                                std::uint32_t flags,
                                const SaveDeviceDisposeHooks& hooks);

/// Closes an open SaveDevice stream, clearing mode before close and stream after
/// (original VA 0x535c20).
bool save_device_close(SaveDevice* device, const SaveDeviceCloseHooks& hooks);

/// Queries total stream byte size while preserving the original file position
/// (original VA 0x535c50).
std::int32_t save_device_size(SaveDevice* device, const SaveDeviceSizeHooks& hooks);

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

/// Case-sensitively searches direct children of parent for component
/// (original VA 0x5991e0).
ArchiveEntry* archive_component_lookup(const ArchiveIndex* index,
                                       const char* component,
                                       const ArchiveEntry* parent);

/// Traverses backslash-separated components from index->root and returns the
/// matching 28-byte record pointer (original VA 0x598d50).
void* archive_index_lookup(const ArchiveIndex* index,
                           const char* path,
                           const ArchiveIndexHooks& hooks = {});

/// Searches mounted archives in order, storing the matching mount index
/// (original VA 0x560230).
void* mounted_archive_search(const MountedArchives* archives,
                             const char* path,
                             std::uint32_t* mount_index,
                             const MountedArchiveSearchHooks& hooks = {});

/// Reads a little-endian 16-bit value from reader, substituting 0 per failed byte
/// (original VA 0x598150).
std::int32_t archive_read_le16(ArchiveReader* reader,
                               std::uint32_t* result,
                               const ArchiveReaderHooks& hooks);

/// Reads a little-endian 32-bit value from reader, substituting 0 per failed byte
/// (original VA 0x5981c0).
std::int32_t archive_read_le32(ArchiveReader* reader,
                               std::uint32_t* result,
                               const ArchiveReaderHooks& hooks);

/// Seeks to base+record and parses a 46-byte ZIP central directory header
/// (original VA 0x5987c0).
std::int32_t archive_central_record_read(ArchiveReader* reader,
                                         ArchiveCentralRecord* record,
                                         std::uint32_t* local_header_offset,
                                         const ArchiveReaderHooks& hooks);

/// Iterates central directory records and checks summed 32-bit CRCs against
/// member->expected_sum (original VA 0x560cb0).
bool archive_member_verify(ArchiveMember* member, const ArchiveMemberVerifyHooks& hooks);

/// Copies [first, last) of 8-byte records as interleaved 32-bit load/store pairs
/// and returns the advanced destination pointer (original VA 0x48a350).
WordPair8* archive_member_copy_range_48a350(const WordPair8* first,
                                            const WordPair8* last,
                                            WordPair8* destination);

/// Portable vector header managing contiguous VfsDirectoryRecord entries
/// (original 28-byte wide-entry vector header, VAs 0x49c050..0x562260).
struct VfsDirectoryRecordVector {
    VfsDirectoryRecord* begin = nullptr;
    VfsDirectoryRecord* end = nullptr;
    VfsDirectoryRecord* capacity_end = nullptr;
};

/// Explicit deallocation hook for destroy_directory_records (original VA 0x5620e0).
struct DirectoryRecordDestroyHooks {
    FreeStorageFn deallocate = nullptr;
    void* user_data = nullptr;
};

/// Explicit inline-word-swap hook for swap_wide_string_buffers (original VA 0x562310).
struct WideStringSwapHooks {
    void (*swap_inline_u16)(std::uint16_t* first,
                            std::uint16_t* second,
                            void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for rotate_directory_records (original VA 0x562120).
struct DirectoryRecordRotateHooks {
    void (*swap_wide_buffers)(WideStringStorage* left,
                              WideStringStorage* right,
                              void* user_data) = nullptr;
    WideStringSwapHooks swap_hooks{};
    void* user_data = nullptr;
};

using DirectoryRecordAllocateFn = void* (*)(std::size_t bytes, void* user_data);
using DirectoryRecordBadAllocFn = void (*)(void* user_data);
using DirectoryRecordLengthErrorFn = void (*)(const char* message, void* user_data);
using DirectoryRecordMoveRangeFn =
    VfsDirectoryRecord* (*)(VfsDirectoryRecord* first,
                            VfsDirectoryRecord* last,
                            VfsDirectoryRecord* destination,
                            void* user_data);
using DirectoryRecordDestroyRangeFn = void (*)(VfsDirectoryRecord* first,
                                               VfsDirectoryRecord* last,
                                               void* user_data);
using DirectoryRecordGrowthPolicyFn =
    std::uint32_t (*)(const VfsDirectoryRecordVector& vector,
                      std::uint32_t requested,
                      void* user_data);
using DirectoryRecordReallocateFn = bool (*)(VfsDirectoryRecordVector& vector,
                                             std::uint32_t capacity,
                                             void* user_data);
using DirectoryRecordEnsureSpareFn = bool (*)(VfsDirectoryRecordVector& vector,
                                              const void* unused_slot,
                                              void* user_data);
using DirectoryRecordRotateRangeFn = void (*)(VfsDirectoryRecord* first,
                                              VfsDirectoryRecord* middle,
                                              VfsDirectoryRecord* last,
                                              void* user_data);

/// Explicit hooks for VfsDirectoryRecordVector reallocation, growth, append,
/// and insertion routines (no global mutable state).
struct DirectoryRecordVectorHooks {
    DirectoryRecordAllocateFn allocate = nullptr;
    FreeStorageFn deallocate = nullptr;
    DirectoryRecordBadAllocFn on_bad_alloc = nullptr;
    DirectoryRecordLengthErrorFn on_length_error = nullptr;
    DirectoryRecordMoveRangeFn move_records_override = nullptr;
    DirectoryRecordDestroyRangeFn destroy_records_override = nullptr;
    DirectoryRecordGrowthPolicyFn growth_policy_override = nullptr;
    DirectoryRecordReallocateFn reallocate_override = nullptr;
    DirectoryRecordEnsureSpareFn ensure_spare_override = nullptr;
    WideMoveConstructFn wide_move_override = nullptr;
    DirectoryRecordRotateRangeFn rotate_override = nullptr;
    DirectoryRecordDestroyHooks element_destroy_hooks{};
    DirectoryRecordRotateHooks rotate_hooks{};
    void* user_data = nullptr;
};

/// Replaces '\\' (0x5c) with '/' (0x2f) across [0, path->length) in a VS2013
/// narrow small-string (original VA 0x43fd50, RVA 0x3fd50, source-606).
void normalize_narrow_path_slashes(InlineNarrowText* path);

/// Computes the 1.5x growth capacity for a 28-byte wide-entry vector header
/// using 32-bit wrapped subtraction and the 0x09249249 overflow guard
/// (original VA 0x49c050, RVA 0x9c050, source-1627).
std::uint32_t select_directory_record_growth_capacity(const VectorHeader32& header,
                                                      std::uint32_t requested);

/// Portable VfsDirectoryRecordVector overload of the 1.5x growth policy
/// (original VA 0x49c050, RVA 0x9c050, source-1627).
std::uint32_t select_directory_record_growth_capacity(const VfsDirectoryRecordVector& vector,
                                                      std::uint32_t requested);

/// Exchanges 16 bytes between two buffers as eight little-endian 16-bit words
/// in ascending order; equal pointers return without accessing memory
/// (original VA 0x562390, RVA 0x162390, source-2226).
void swap_16_bytes_u16(std::uint16_t* first, std::uint16_t* second);
void swap_16_bytes_u16(char16_t* first, char16_t* second);

/// Swaps the inline/heap storage union of two WideStringStorage objects without
/// swapping length or capacity (original VA 0x562310, RVA 0x162310,
/// Decomp/native/wide_string_swap.S).
void swap_wide_string_buffers(WideStringStorage* left,
                              WideStringStorage* right,
                              const WideStringSwapHooks& hooks = {});

/// Destroys [first, last) of VfsDirectoryRecord, releasing heap path buffers
/// when capacity >= 8 and resetting each path to empty inline without altering
/// record.index (original VA 0x5620e0, RVA 0x1620e0,
/// Decomp/native/wide_entry_destroy_elements.S).
void destroy_directory_records(VfsDirectoryRecord* first,
                               VfsDirectoryRecord* last,
                               const DirectoryRecordDestroyHooks& hooks = {});

/// Move-constructs [first, last) of VfsDirectoryRecord into destination,
/// consuming each source path and returning the advanced destination pointer
/// (original VA 0x562260, RVA 0x162260, Decomp/native/wide_entry_move_elements.S).
VfsDirectoryRecord* move_directory_records(VfsDirectoryRecord* first,
                                           VfsDirectoryRecord* last,
                                           VfsDirectoryRecord* destination);

/// In-place GCD-cycle rotation of [first, middle, last) of VfsDirectoryRecord
/// (original VA 0x562120, RVA 0x162120, Decomp/native/wide_entry_destroy_elements.S).
void rotate_directory_records(VfsDirectoryRecord* first,
                              VfsDirectoryRecord* middle,
                              VfsDirectoryRecord* last,
                              const DirectoryRecordRotateHooks& hooks = {});

/// Reallocates VfsDirectoryRecordVector storage to capacity elements, moving
/// live elements and destroying/freeing old storage (original VA 0x561c80,
/// RVA 0x161c80, source-1701).
bool reallocate_directory_record_vector(VfsDirectoryRecordVector& vector,
                                        std::uint32_t capacity,
                                        const DirectoryRecordVectorHooks& hooks = {});

/// Ensures at least one spare slot in VfsDirectoryRecordVector, enforcing the
/// max-capacity length guard and growing via growth policy + reallocate
/// (original VA 0x561b80, RVA 0x161b80, source-1686).
bool ensure_directory_record_vector_spare(VfsDirectoryRecordVector& vector,
                                          const void* unused_slot = nullptr,
                                          const DirectoryRecordVectorHooks& hooks = {});

/// Appends value to VfsDirectoryRecordVector by move-constructing its wide path,
/// rebasing self-aliased sources across reallocation (original VA 0x5614e0,
/// RVA 0x1614e0, source-1664).
bool append_directory_record(VfsDirectoryRecordVector& vector,
                             VfsDirectoryRecord& value,
                             const DirectoryRecordVectorHooks& hooks = {});

/// Inserts value at position where in VfsDirectoryRecordVector by growing if
/// full, move-constructing at end, and rotating into place; stores the inserted
/// element pointer in *result and returns result (original VA 0x561ff0,
/// RVA 0x161ff0, Decomp/native/vfs_directory_record_insert.S).
VfsDirectoryRecord** insert_directory_record(VfsDirectoryRecordVector& vector,
                                             VfsDirectoryRecord** result,
                                             const VfsDirectoryRecord* where,
                                             VfsDirectoryRecord& value,
                                             const DirectoryRecordVectorHooks& hooks = {});

/// Contiguous vector header managing 8-byte WordPair8 archive member entries
/// (original VA 0x48a260, Decomp/native/archive_member_clone.S).
struct ArchiveMemberVector {
    WordPair8* begin = nullptr;
    WordPair8* end = nullptr;
    WordPair8* capacity_end = nullptr;
};

using ArchiveMemberAllocateFn = void* (*)(std::size_t bytes, void* user_data);
using ArchiveMemberBadAllocFn = void (*)(void* user_data);
using ArchiveMemberCopyRangeFn = WordPair8* (*)(const WordPair8* first,
                                                const WordPair8* last,
                                                WordPair8* destination,
                                                void* user_data);

struct ArchiveMemberCloneHooks {
    ArchiveMemberAllocateFn allocate = nullptr;
    FreeStorageFn deallocate = nullptr;
    ArchiveMemberBadAllocFn on_bad_alloc = nullptr;
    ArchiveMemberCopyRangeFn copy_range_override = nullptr;
    void* user_data = nullptr;
};

using ArchiveWaitFn = std::uint32_t (*)(std::uint32_t event_handle,
                                        std::uint32_t timeout_ms,
                                        void* user_data);
using ArchiveGetOverlappedResultFn = std::int32_t (*)(std::uint32_t file_handle,
                                                      ArchiveOverlapped* overlapped,
                                                      std::uint32_t* bytes_transferred,
                                                      std::int32_t wait,
                                                      void* user_data);
using ArchiveReadFileFn = std::int32_t (*)(std::uint32_t file_handle,
                                           void* buffer,
                                           std::uint32_t byte_count,
                                           std::uint32_t* bytes_read,
                                           ArchiveOverlapped* overlapped,
                                           void* user_data);
using ArchiveGetLastErrorFn = std::uint32_t (*)(void* user_data);
using ArchiveRecordLastErrorFn = void (*)(std::uint32_t error_code, void* user_data);

/// Explicit hooks for archive_buffer_refill (original VA 0x597e30, no global mutable state).
struct ArchiveBufferRefillHooks {
    ArchiveWaitFn wait_for_single_object = nullptr;
    ArchiveGetOverlappedResultFn get_overlapped_result = nullptr;
    ArchiveReadFileFn read_file = nullptr;
    ArchiveGetLastErrorFn get_last_error = nullptr;
    std::uint32_t* last_error_slot = nullptr;
    ArchiveRecordLastErrorFn record_last_error = nullptr;
    void* user_data = nullptr;
};

using ArchiveBufferRefillFn = std::int32_t (*)(ArchiveReader* reader,
                                               std::uint8_t* destination,
                                               std::int32_t byte_count,
                                               std::uint32_t offset_low,
                                               std::uint32_t offset_high,
                                               void* user_data);

/// Explicit hooks for archive_buffered_read (original VA 0x597fc0).
struct ArchiveBufferedReadHooks {
    ArchiveBufferRefillHooks refill_hooks{};
    ArchiveBufferRefillFn refill_override = nullptr;
    void* user_data = nullptr;
};

using SaveAllocateFn = void* (*)(std::size_t bytes, void* user_data);
using SaveWideOpenFn = void* (*)(const char16_t* path, const char16_t* mode, void* user_data);
using SaveGetFileAttributesFn = std::uint32_t (*)(const char16_t* path, void* user_data);
using SaveCreateDirectoryFn = std::int32_t (*)(const char16_t* path,
                                               void* security_attributes,
                                               void* user_data);
using SaveDeleteFileFn = std::int32_t (*)(const char16_t* path, void* user_data);
using SaveMakeWideFn = WideStringStorage* (*)(WideStringStorage* dst,
                                              const char* narrow_text,
                                              void* user_data);

/// Explicit hooks for SaveDevice file operations (exists/create/open/delete).
struct SaveDeviceFileHooks {
    SaveWideOpenFn wfopen = nullptr;
    SaveCloseFn fclose = nullptr;
    SaveWriteFn fwrite = nullptr;
    SaveGetFileAttributesFn get_file_attributes = nullptr;
    SaveCreateDirectoryFn create_directory = nullptr;
    SaveDeleteFileFn delete_file = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    SaveMakeWideFn make_wide_override = nullptr;
    void* user_data = nullptr;
};

using SaveGetFolderPathFn = std::int32_t (*)(void* hwnd_owner,
                                             std::int32_t csidl,
                                             void* token,
                                             std::uint32_t flags,
                                             char16_t* path_buffer,
                                             void* user_data);
using SaveGetRuntimeAppNameFn = const char16_t* (*)(void* user_data);
using SaveDeviceRefreshFn = void (*)(SaveDevice* device, void* user_data);

/// Explicit hooks for SaveDevice path refresh and name assignment.
struct SaveDevicePathHooks {
    SaveGetFolderPathFn get_folder_path = nullptr;
    SaveGetRuntimeAppNameFn get_runtime_app_name = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    SaveMakeWideFn make_wide_override = nullptr;
    SaveDeviceRefreshFn refresh_override = nullptr;
    void* user_data = nullptr;
};

/// Reallocates an ArchiveMemberVector to capacity 8-byte WordPair8 entries,
/// copying [begin, end) via archive_member_copy_range_48a350 and freeing old
/// storage (original VA 0x48a260, RVA 0x8a260, Decomp/native/archive_member_clone.S).
bool reallocate_archive_member_vector(ArchiveMemberVector& vector,
                                      std::uint32_t capacity,
                                      const ArchiveMemberCloneHooks& hooks = {});

/// Refills destination from pending overlapped prefetch and/or synchronous
/// overlapped ReadFile, then issues the next async prefetch up to 128 KiB
/// (original VA 0x597e30, RVA 0x197e30, Decomp/native/archive_buffer_refill.S).
std::int32_t archive_buffer_refill(ArchiveReader* reader,
                                   std::uint8_t* destination,
                                   std::int32_t byte_count,
                                   std::uint32_t offset_low,
                                   std::uint32_t offset_high,
                                   const ArchiveBufferRefillHooks& hooks);

/// Reads requested_bytes from an ArchiveReader using its buffered window cache,
/// refilling via archive_buffer_refill on window misses
/// (original VA 0x597fc0, RVA 0x197fc0, Decomp/native/archive_buffered_read.S).
std::int32_t archive_buffered_read(ArchiveReader* reader,
                                   std::uint8_t* destination,
                                   std::int32_t requested_bytes,
                                   const ArchiveBufferedReadHooks& hooks);

/// Tests save file existence by opening with wide "rb" and closing on success
/// (original VA 0x535810, RVA 0x135810, Decomp/native/save_device_exists.S).
bool save_device_exists(SaveDevice* device,
                        const char* filename,
                        const SaveDeviceFileHooks& hooks);

/// Ensures parent directories from index 2 onward, opens with wide "wb", writes
/// byte_size zero bytes in <=4096-byte chunks, and closes the stream
/// (original VA 0x5358f0, RVA 0x1358f0, Decomp/native/save_device_create.S).
bool save_device_create(SaveDevice* device,
                        const char* filename,
                        std::uint32_t byte_size,
                        const SaveDeviceFileHooks& hooks);

/// Opens an existing save file (mode 1 -> "rb", modes 2/3 -> "r+b") after
/// verifying GetFileAttributesW != INVALID_FILE_ATTRIBUTES
/// (original VA 0x535b10, RVA 0x135b10, Decomp/native/save_device_open.S).
bool save_device_open(SaveDevice* device,
                      const char* filename,
                      std::uint32_t open_mode,
                      const SaveDeviceFileHooks& hooks);

/// Deletes a file under device->first using DeleteFileW
/// (original VA 0x535cc0, RVA 0x135cc0, Decomp/native/save_device_delete.S).
bool save_device_delete(SaveDevice* device,
                        const char* filename,
                        const SaveDeviceFileHooks& hooks);

/// Refreshes device->first from SHGetFolderPathW(CSIDL_APPDATA) plus
/// device->second (when non-empty) or "Octane\\<runtime_app_name>", terminated
/// with '\\' (original VA 0x535ec0, RVA 0x135ec0, Decomp/native/save_device_refresh.S).
void save_device_refresh(SaveDevice* device, const SaveDevicePathHooks& hooks);

/// Converts narrow_name (CP-1252) into device->second, releasing prior heap
/// storage when capacity >= 8, then calls save_device_refresh
/// (original VA 0x535e30, RVA 0x135e30, Decomp/native/save_device_set_name.S).
void save_device_set_name(SaveDevice* device,
                          const char* narrow_name,
                          const SaveDevicePathHooks& hooks);

/// Explicit hooks for path_compose (original VA 0x536220, Decomp/native/path_compose.S).
struct PathComposeHooks {
    WideStringStorage* (*wide_prepend_override)(WideStringStorage* suffix,
                                                const WideStringStorage* prefix,
                                                void* user_data) = nullptr;
    WideMoveConstructFn wide_move_override = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

/// Prepends prefix into mutable suffix and move-constructs result from the
/// returned string (original VA 0x536220, RVA 0x136220, Decomp/native/path_compose.S).
WideStringStorage* path_compose(WideStringStorage* result,
                                const WideStringStorage* prefix,
                                WideStringStorage* suffix,
                                const PathComposeHooks& hooks = {});

/// Explicit hooks for append_terminated_wide_and_move
/// (original VA 0x561f40, Decomp/native/wide_string_assign_terminated_561f40.S).
struct WideAppendMoveHooks {
    WideStringStorage* (*wide_append_override)(WideStringStorage* target,
                                               const char16_t* units,
                                               std::uint32_t count,
                                               void* user_data) = nullptr;
    WideMoveConstructFn wide_move_override = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

/// Scans NUL-terminated UTF-16 suffix, appends it onto mutable prefix, and
/// move-constructs result from the returned string (original VA 0x561f40,
/// RVA 0x161f40, Decomp/native/wide_string_assign_terminated_561f40.S).
WideStringStorage* append_terminated_wide_and_move(WideStringStorage* result,
                                                   WideStringStorage* prefix,
                                                   const char16_t* suffix,
                                                   const WideAppendMoveHooks& hooks = {});

/// Explicit hooks for vfs_directory_path_construct
/// (original VA 0x561d40, Decomp/native/vfs_directory_path_construct.S).
struct VfsDirectoryPathHooks {
    bool (*wide_reserve_override)(WideStringStorage* text,
                                  std::uint32_t target_capacity,
                                  bool trim,
                                  void* user_data) = nullptr;
    WideStringStorage* (*wide_append_string_override)(WideStringStorage* target,
                                                      const WideStringStorage* source,
                                                      std::uint32_t offset,
                                                      std::uint32_t count,
                                                      void* user_data) = nullptr;
    WideStringStorage* (*wide_append_pointer_override)(WideStringStorage* target,
                                                       const char16_t* units,
                                                       std::uint32_t count,
                                                       void* user_data) = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

/// Constructs result by reserving prefix->length + wcslen(suffix), appending
/// prefix, and appending NUL-terminated UTF-16 suffix (original VA 0x561d40,
/// RVA 0x161d40, Decomp/native/vfs_directory_path_construct.S).
WideStringStorage* vfs_directory_path_construct(WideStringStorage* result,
                                                const WideStringStorage* prefix,
                                                const char16_t* suffix,
                                                const VfsDirectoryPathHooks& hooks = {});

/// Portable subset of WIN32_FIND_DATAW used by vfs_directory_discover
/// (original VA 0x55e130: attributes at +0x00, cFileName[260] at +0x2c).
struct VfsFindData {
    std::uint32_t file_attributes = 0;
    char16_t file_name[260]{};
};

using VfsFindFirstFileFn = std::uint32_t (*)(const char16_t* pattern,
                                             VfsFindData* find_data,
                                             void* user_data);
using VfsFindNextFileFn = std::int32_t (*)(std::uint32_t handle,
                                           VfsFindData* find_data,
                                           void* user_data);
using VfsFindCloseFn = std::int32_t (*)(std::uint32_t handle, void* user_data);

/// Explicit hooks for vfs_directory_discover (original VA 0x55e130,
/// Decomp/native/vfs_directory_discover.S).
struct VfsDirectoryDiscoverHooks {
    VfsFindFirstFileFn find_first_file = nullptr;
    VfsFindNextFileFn find_next_file = nullptr;
    VfsFindCloseFn find_close = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    DirectoryRecordVectorHooks vector_hooks{};
    VfsDirectoryPathHooks path_hooks{};
    DirectoryRecordHooks record_hooks{};
    void* user_data = nullptr;
};

/// Discovers "<base_dir>vfs*.dat" packfiles, parses trailing hex patch numbers
/// (1..7 hex digits, non-zero; bare "vfs.dat" uses sentinel 0xffffffff rewritten
/// to 0 at end), and populates out_records in ascending patch-index order
/// (original VA 0x55e130, RVA 0x15e130, Decomp/native/vfs_directory_discover.S).
void vfs_directory_discover(const WideStringStorage* base_dir,
                            VfsDirectoryRecordVector* out_records,
                            const VfsDirectoryDiscoverHooks& hooks);

/// Full 20-byte mounted packfile entry constructed by vfs_secondary_loader
/// (original offsets +0x00..+0x13 matching MountRecord / ArchiveMember).
struct SecondaryMountRecord {
    VfsRecord* primary_record = nullptr;
    VfsRecord* secondary_record = nullptr;
    ArchiveIndex* index = nullptr;
    std::uint32_t patch_index = 0;
    std::uint32_t expected_sum = 0;
};

/// Contiguous vector header managing SecondaryMountRecord entries
/// (original VfsManager offsets +0x48..+0x50).
struct SecondaryMountVector {
    SecondaryMountRecord* begin = nullptr;
    SecondaryMountRecord* end = nullptr;
    SecondaryMountRecord* capacity_end = nullptr;
};

/// Dynamic bitset tracking failed packfile indices (original VfsManager +0x58).
struct VfsFailedBitmap {
    std::uint32_t* words = nullptr;
    std::uint32_t word_count = 0;
    std::uint32_t bit_count = 0;
};

/// Portable VFS manager subset used by vfs_secondary_loader (original VA 0x55ed80).
struct VfsSecondaryManager {
    WideStringStorage error_message{}; // +0x30
    SecondaryMountVector mounts{};     // +0x48..+0x50
    VfsFailedBitmap failed_bitmap{};   // +0x58
};

/// Explicit hooks for vfs_secondary_loader (original VA 0x55ed80,
/// Decomp/native/vfs_secondary_loader.S).
struct VfsSecondaryLoaderHooks {
    void (*discover_override)(const WideStringStorage* base_dir,
                              VfsDirectoryRecordVector* out_records,
                              void* user_data) = nullptr;
    VfsDirectoryDiscoverHooks discover_hooks{};
    bool (*load_dat_header)(VfsSecondaryManager* manager,
                            SecondaryMountRecord* mount,
                            const WideStringStorage* dat_path,
                            void* user_data) = nullptr;
    VfsRecord* (*open_archive_record)(const char16_t* zip_path, void* user_data) = nullptr;
    bool (*verify_mount)(SecondaryMountRecord* mount, void* user_data) = nullptr;
    std::int32_t (*dispose_record_override)(VfsRecord* record, void* user_data) = nullptr;
    std::int32_t (*release_storage_override)(VfsRecord* record, void* user_data) = nullptr;
    void (*dispose_archive_index_override)(ArchiveIndex* index, void* user_data) = nullptr;
    bool (*ensure_bitmap_bits_override)(VfsFailedBitmap* bitmap,
                                        std::uint32_t required_bits,
                                        void* user_data) = nullptr;
    bool (*reallocate_mounts_override)(SecondaryMountVector* mounts,
                                       std::uint32_t new_capacity,
                                       void* user_data) = nullptr;
    bool (*insert_mount_override)(SecondaryMountVector* mounts,
                                  std::size_t index,
                                  const SecondaryMountRecord& record,
                                  void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    VfsHooks vfs_hooks{};
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    FreeStorageFn delete_array_storage = nullptr;
    void* user_data = nullptr;
};

/// Discovers secondary packfiles under base_dir, reserves mount capacity, loads
/// each ".dat" header and dual ".zip" archive handles, verifies CRC sums,
/// inserts valid mounts in descending patch_index order, and records corrupt
/// messages plus failed-bitmap bits on errors (original VA 0x55ed80,
/// RVA 0x15ed80, Decomp/native/vfs_secondary_loader.S).
void vfs_secondary_loader(VfsSecondaryManager* manager,
                          const WideStringStorage* base_dir,
                          const VfsSecondaryLoaderHooks& hooks);

/// Contiguous vector header managing opaque task/operation pointers
/// (original vectorfast<void*> at VfsManager offsets +0x8c, +0x98, +0xa4).
struct VfsPointerVector {
    void** begin = nullptr;
    void** end = nullptr;
    void** capacity_end = nullptr;
};

/// Portable VFS per-frame operation queue state used by vfs_update_operation_queue
/// (original VA 0x561170, Decomp/native/fast_vector_erase.S).
struct VfsOperationQueue {
    VfsPointerVector active{};         // +0x8c..+0x94
    VfsPointerVector pending_remove{}; // +0x98..+0xa0
    VfsPointerVector pending_add{};    // +0xa4..+0xac
    void* current_task = nullptr;      // +0xe4
    void* priority_task = nullptr;     // +0xe8
    std::uint8_t iterating = 0;        // +0xf0
};

/// Explicit hooks for vfs_update_operation_queue (original VA 0x561170,
/// Decomp/native/fast_vector_erase.S).
struct VfsOperationQueueHooks {
    void (*on_tick_task)(void* task, void* user_data) = nullptr;
    void (*on_start_task)(void* task, void* user_data) = nullptr;
    bool (*reallocate_override)(VfsPointerVector* vector,
                                std::uint32_t capacity,
                                void* user_data) = nullptr;
    bool (*insert_front_override)(VfsPointerVector* vector,
                                  void* task,
                                  void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    SaveAllocateFn allocate_storage = nullptr;
    FreeStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

/// Ticks active VFS tasks under the iterating guard, drains pending additions
/// with alias-aware 1.5x growth, erases pending removals with memmove, promotes
/// priority_task to front of active, and starts active[0] when current_task is
/// null (original VA 0x561170, RVA 0x161170, Decomp/native/fast_vector_erase.S).
bool vfs_update_operation_queue(VfsOperationQueue* queue,
                                const VfsOperationQueueHooks& hooks = {});

} // namespace rr::recovered::vfs
