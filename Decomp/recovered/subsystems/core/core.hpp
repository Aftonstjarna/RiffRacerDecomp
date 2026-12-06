#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer first-party low-level
// byte/UTF-16 buffer utilities, fixed-stride opaque record copy/assign/init
// routines, vector growth/length guards, fixed-stride pool & allocator
// snapshot helpers, record disposal/recycling, RNG, and object flag checks:
//   - record520-range-copy            (VA 0x416A20, RVA 0x16A20, source-766)
//   - record520-range-copy-construct  (VA 0x416A60, RVA 0x16A60, source-772)
//   - record513-range-copy            (VA 0x416AA0, RVA 0x16AA0, source-771)
//   - record32-index-reference        (VA 0x41DFB0, RVA 0x1DFB0, source-578)
//   - block64-zero-initialize         (VA 0x41E770, RVA 0x1E770, source-918)
//   - record36-copy-range             (VA 0x422580, RVA 0x22580, source-566)
//   - byte-range-compare              (VA 0x4225C0, RVA 0x225C0, source-454)
//   - utf16-terminated-length         (VA 0x425BC0, RVA 0x25BC0, source-531)
//   - byte-widen-terminated           (VA 0x425C40, RVA 0x25C40, source-565)
//   - record40-range-copy             (VA 0x42BA60, RVA 0x2BA60, source-1302)
//   - record40-copy-assign            (VA 0x434320, RVA 0x34320, source-734)
//   - four-record20-initialize        (VA 0x439220, RVA 0x39220, source-604)
//   - fixed-stride-array-construct    (VA 0x442BD0, RVA 0x42BD0, source-1980)
//   - object-flags-channel-enabled    (VA 0x443110, RVA 0x43110, source-674)
//   - random-range-inclusive          (VA 0x478850, RVA 0x78850, source-638)
//   - record16-range-copy             (VA 0x4B3DF0, RVA 0xB3DF0, source-419)
//   - allocator-statistics-snapshot   (VA 0x4B53C0, RVA 0xB53C0, source-1983)
//   - u32-vector-growth-capacity      (VA 0x50DFE0, RVA 0x10DFE0, source-574)
//   - record88-copy-construct         (VA 0x542120, RVA 0x142120, source-735)
//   - record-pointer-stack-recycle    (VA 0x548B30, RVA 0x148B30, source-608)
//   - three-pointer-record-dispose    (VA 0x55ED40, RVA 0x15ED40, source-2225)
//   - fast-vector-length-guard        (VA 0x561740, RVA 0x161740, source-1685)
//   - record52-default-initialize     (VA 0x568200, RVA 0x168200, source-770)
//   - byte-range-transform-callback   (VA 0x5C2740, RVA 0x1C2740, source-510)
//
// Completes the byte-*, utf16-*, record16-*, four-*, record32-*, record36-*,
// record40-*, record52-*, block64-*, record88-*, record513-*, record520-*,
// u32-*, fast-*, fixed-*, allocator-*, three-*, record-*, random-*, and
// object-* batch clusters.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::core {

inline constexpr std::uint32_t kRecord32ReferenceTableVa = 0x00ba2150u;
inline constexpr std::size_t kRecord16Stride = 16u;
inline constexpr std::size_t kCoreRecord20Stride = 20u;
inline constexpr std::size_t kRecord32Stride = 32u;
inline constexpr std::size_t kRecord36Stride = 36u;
inline constexpr std::size_t kRecord40Stride = 40u;
inline constexpr std::size_t kRecord52Stride = 52u;
inline constexpr std::size_t kBlock64Size = 64u;
inline constexpr std::size_t kRecord88Stride = 88u;
inline constexpr std::size_t kRecord513Stride = 513u;
inline constexpr std::size_t kRecord520Stride = 520u;
inline constexpr std::uint32_t kU32VectorMaxSize = 0x3fffffffu;
inline constexpr const char* kFastVectorLengthErrorMessage = "vectorfast<T> too long";
inline constexpr const char* kFixedStridePoolLengthErrorMessage = "vector<T> too long";

/// Explicit callback hook for byte_range_transform_callback (VA 0x5C2740,
/// source-510). Receives each source byte sign-extended to int (-128..127)
/// and returns a value whose low 8 bits are written to the destination.
struct ByteTransformHooks {
    int (*transform)(int signed_byte, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Opaque 36-byte record storage (VA 0x422580, source-566).
struct Record36 {
    std::uint8_t bytes[kRecord36Stride]{};
};
static_assert(sizeof(Record36) == kRecord36Stride, "Record36 size mismatch");

/// Opaque 40-byte record layout (10 ascending 32-bit words; VAs 0x42BA60,
/// 0x434320; source-1302, source-734).
struct Record40 {
    std::uint32_t words[10]{};
};
static_assert(sizeof(Record40) == kRecord40Stride, "Record40 size mismatch");

/// Opaque 64-byte subobject zero-initialized as 16 ascending 32-bit words
/// (VA 0x41E770, source-918).
struct Block64 {
    std::uint32_t words[16]{};
};
static_assert(sizeof(Block64) == kBlock64Size, "Block64 size mismatch");

/// Opaque 513-byte record storage (VA 0x416AA0, source-771).
struct Record513 {
    std::uint8_t bytes[kRecord513Stride]{};
};
static_assert(sizeof(Record513) == kRecord513Stride, "Record513 size mismatch");

/// Opaque 520-byte record storage (VAs 0x416A20, 0x416A60; source-766, source-772).
struct Record520 {
    std::uint8_t bytes[kRecord520Stride]{};
};
static_assert(sizeof(Record520) == kRecord520Stride, "Record520 size mismatch");

/// Metadata subobject supplying the base record index at +0x08 (VA 0x41DFB0,
/// source-578).
struct RecordIndex32Metadata {
    std::uint32_t unknown_00 = 0; // +0x00
    std::uint32_t unknown_04 = 0; // +0x04
    std::uint32_t base_index = 0; // +0x08
};
static_assert(offsetof(RecordIndex32Metadata, base_index) == 0x08u,
              "RecordIndex32Metadata base_index offset mismatch");

/// Owner subobject supplying the 32-byte record array base pointer at +0x0C
/// (original 32-bit offset +0x0C; VA 0x41DFB0, source-578).
struct RecordIndex32Owner {
    std::uint32_t unknown_00 = 0;         // +0x00
    std::uint32_t unknown_04 = 0;         // +0x04
    std::uint32_t unknown_08 = 0;         // +0x08
    std::uint8_t* records_base = nullptr; // +0x0c
};

/// 3-field reference descriptor written by record32_index_reference
/// (VA 0x41DFB0, source-578).
struct RecordReference32 {
    std::uint32_t table_address = 0;     // +0x00 (kRecord32ReferenceTableVa)
    std::uint8_t* record = nullptr;      // +0x04 (records_base + uint32_t(base_index + index) * 32)
    RecordIndex32Owner* owner = nullptr; // +0x08
};

/// Portable view pairing metadata (+0x04) and owner (+0x08) for 32-byte
/// record index lookup (VA 0x41DFB0, source-578).
struct RecordIndex32 {
    std::uint32_t unknown_00 = 0;                    // +0x00
    const RecordIndex32Metadata* metadata = nullptr; // +0x04
    RecordIndex32Owner* owner = nullptr;             // +0x08
};

/// Compares `count` unsigned bytes in 4-byte equality steps with unsigned
/// lexicographic mismatch ordering, returning -1, 0, or +1 (original VA 0x4225C0,
/// RVA 0x225C0, source-454). Zero `count` reads neither pointer and returns 0.
int byte_range_compare(const void* left, const void* right, std::uint32_t count);

/// Transforms bytes in `[begin, end)` through `hooks.transform` on sign-extended
/// bytes, writing each low result byte to `destination`, storing the advanced
/// destination into `*result`, and returning `result` (original VA 0x5C2740,
/// RVA 0x1C2740, source-510). Reversed address ranges (`begin > end`) clamp to
/// zero iterations without reading `begin` or invoking the callback.
std::uint8_t** byte_range_transform_callback(std::uint8_t** result,
                                             const std::uint8_t* begin,
                                             const std::uint8_t* end,
                                             std::uint8_t* destination,
                                             const ByteTransformHooks& hooks);

/// Widens a NUL-terminated byte string into 16-bit code units without code-page
/// conversion (original VA 0x425C40, RVA 0x25C40, source-565). Halves
/// `destination_bytes` (rounding down), reserves one 16-bit slot for the
/// terminator, reads `*source` before checking capacity, and always writes a
/// trailing zero code unit (even when `destination_bytes < 2`).
void byte_widen_terminated(std::uint16_t* destination,
                           const std::uint8_t* source,
                           std::uint32_t destination_bytes);
void byte_widen_terminated(char16_t* destination,
                           const std::uint8_t* source,
                           std::uint32_t destination_bytes);

/// Scans a NUL-terminated UTF-16 string and returns its 16-bit code-unit count
/// preserving the original 32-bit wrapped byte-distance arithmetic right shift
/// by 1 (original VA 0x425BC0, RVA 0x25BC0, source-531).
std::uint32_t utf16_terminated_length(const std::uint16_t* text);
std::uint32_t utf16_terminated_length(const char16_t* text);

/// Constructs a canonical WideStringView from a NUL-terminated UTF-16 string
/// using `utf16_terminated_length` (VA 0x425BC0, source-531).
WideStringView wide_string_view_from_terminated(const char16_t* text);

/// Copies 10 32-bit words from `source` to `destination` in ascending order
/// (preserving forward partial-overlap propagation) and returns `destination`
/// (original VA 0x434320, RVA 0x34320, source-734).
Record40* record40_copy_assign(Record40* destination, const Record40* source);

/// Forward-copies a half-open range `[first, last)` of opaque 40-byte records
/// as 10 ascending 32-bit words per record, skipping stores when the current
/// destination address is null while advancing by 40, and returning the
/// advanced destination pointer (original VA 0x42BA60, RVA 0x2BA60, source-1302).
void* record40_range_copy(const void* first, const void* last, void* destination);

/// Forward-copies a half-open range `[first, last)` of opaque 520-byte records
/// as 130 ascending 32-bit words per record (no null-destination check),
/// returning the advanced destination pointer (original VA 0x416A20, RVA 0x16A20,
/// source-766).
void* copy_record520_range(const void* first, const void* last, void* destination);

/// Forward-constructs a half-open range `[first, last)` of opaque 520-byte
/// records as 130 ascending 32-bit words per record, skipping source loads and
/// destination stores when the current destination address is null while
/// advancing by 520, and returning the advanced destination pointer (original
/// VA 0x416A60, RVA 0x16A60, source-772).
void* construct_record520_range(const void* first, const void* last, void* destination);

/// Forward-copies a half-open range `[first, last)` of opaque 513-byte records
/// as 128 ascending 32-bit words followed by 1 trailing byte, skipping source
/// loads and destination stores when the current destination address is null
/// while advancing by 513, and returning the advanced destination pointer
/// (original VA 0x416AA0, RVA 0x16AA0, source-771).
void* copy_record513_range(const void* first, const void* last, void* destination);

/// Forward-copies a half-open range `[first, last)` of opaque 36-byte records
/// in ordered 16-byte, 16-byte, and 4-byte snapshots, skipping source loads and
/// destination stores when the current destination address is null while
/// advancing by 36, and returning the advanced destination pointer (original
/// VA 0x422580, RVA 0x22580, source-566).
void* copy_record36_range(const void* first, const void* last, void* destination);

/// Computes a 32-byte record reference from `view.metadata->base_index`,
/// `index`, and `view.owner->records_base` using wrapping 32-bit `(base_index +
/// index) << 5` byte scaling, reads all inputs before writing `output`
/// (`table_address = 0x00ba2150`, `record`, `owner`), and returns `output`
/// (original VA 0x41DFB0, RVA 0x1DFB0, source-578).
RecordReference32* record32_index_reference(const RecordIndex32& view,
                                            RecordReference32* output,
                                            std::uint32_t index);

/// Zero-initializes all 16 32-bit words of `block` in ascending order and
/// returns `block` (original VA 0x41E770, RVA 0x1E770, source-918).
Block64* zero_initialize_block64(Block64* block);

/// Opaque 16-byte record storage (4 ascending 32-bit words; VA 0x4B3DF0,
/// source-419).
struct Record16 {
    std::uint32_t words[4]{};
};
static_assert(sizeof(Record16) == kRecord16Stride, "Record16 size mismatch");

/// Embedded 20-byte record layout initialized by `initialize_four_record20`
/// (VA 0x439220, source-604). The first word (`preserved`) and final three
/// bytes (`preserved11`) are deliberately left untouched.
struct CoreRecord20 {
    std::uint32_t preserved = 0;  // +0x00 (untouched)
    std::uint32_t field04 = 0;    // +0x04
    std::uint32_t field08 = 0;    // +0x08
    std::uint32_t field0c = 0;    // +0x0c
    std::uint8_t flag10 = 0;      // +0x10
    std::uint8_t preserved11[3]{}; // +0x11..+0x13 (untouched)
};
static_assert(sizeof(CoreRecord20) == kCoreRecord20Stride,
              "CoreRecord20 size mismatch");
static_assert(offsetof(CoreRecord20, flag10) == 0x10u,
              "CoreRecord20 flag10 offset mismatch");

/// Embedded 80-byte block of four 20-byte records (VA 0x439220, source-604).
struct FourRecord20 {
    CoreRecord20 records[4]{};
};
static_assert(sizeof(FourRecord20) == 80u, "FourRecord20 size mismatch");

/// 52-byte record layout default-initialized by `initialize_record52`
/// (VA 0x568200, source-770).
struct Record52 {
    float value00 = 0.0f;         // +0x00 (-1.0f)
    std::uint32_t words04[6]{};   // +0x04..+0x1b (0)
    std::uint32_t word1c = 0;     // +0x1c (UINT32_MAX)
    std::uint32_t word20 = 0;     // +0x20 (0)
    float values24[4]{};          // +0x24..+0x33 (1.0f)
};
static_assert(sizeof(Record52) == kRecord52Stride, "Record52 size mismatch");
static_assert(offsetof(Record52, words04) == 0x04u, "Record52 words04 offset mismatch");
static_assert(offsetof(Record52, word1c) == 0x1cu, "Record52 word1c offset mismatch");
static_assert(offsetof(Record52, word20) == 0x20u, "Record52 word20 offset mismatch");
static_assert(offsetof(Record52, values24) == 0x24u, "Record52 values24 offset mismatch");

/// Opaque 88-byte record storage (22 ascending 32-bit words; VA 0x542120,
/// source-735).
struct Record88 {
    std::uint32_t words[22]{};
};
static_assert(sizeof(Record88) == kRecord88Stride, "Record88 size mismatch");

/// Explicit hooks for `fast_vector_ensure_one_spare` (VA 0x561740, source-1685).
struct FastU32VectorHooks {
    void (*reallocate)(VectorHeader32* vector,
                       std::uint32_t new_capacity,
                       void* user_data) = nullptr;
    void (*length_error)(const char* message, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Fixed-stride pool state using canonical `VectorHeader32` headers for
/// `free_slots` (+0x08) and `blocks` (+0x14) (VA 0x442BD0, source-1980).
struct FixedStridePool {
    std::uint32_t block_count = 0;        // +0x00, slots per block allocation
    std::uint32_t unknown_04 = 0;         // +0x04, untouched
    VectorHeader32 free_slots{};          // +0x08, LIFO free-slot addresses
    VectorHeader32 blocks{};              // +0x14, allocated block base addresses
    std::uint32_t active_requests = 0;    // +0x20
    std::uint32_t direct_allocations = 0; // +0x24
    std::uint32_t last_stride = 0;        // +0x28
};
static_assert(sizeof(FixedStridePool) == 0x2cu, "FixedStridePool size mismatch");
static_assert(offsetof(FixedStridePool, free_slots) == 0x08u,
              "FixedStridePool free_slots offset mismatch");
static_assert(offsetof(FixedStridePool, blocks) == 0x14u,
              "FixedStridePool blocks offset mismatch");
static_assert(offsetof(FixedStridePool, active_requests) == 0x20u,
              "FixedStridePool active_requests offset mismatch");
static_assert(offsetof(FixedStridePool, direct_allocations) == 0x24u,
              "FixedStridePool direct_allocations offset mismatch");
static_assert(offsetof(FixedStridePool, last_stride) == 0x28u,
              "FixedStridePool last_stride offset mismatch");

/// Explicit hooks for `fixed_stride_pool_allocate` (VA 0x442BD0, source-1980),
/// replacing direct 32-bit pointer casts and CRT globals for 64-bit portability.
struct FixedStridePoolHooks {
    std::uint32_t (*operator_new)(std::uint32_t size, void* user_data) = nullptr;
    std::uint32_t (*array_new)(std::uint32_t size, void* user_data) = nullptr;
    void (*append_slot)(VectorHeader32* vector,
                        const std::uint32_t* value,
                        void* user_data) = nullptr;
    void (*reallocate_slots)(VectorHeader32* vector,
                             std::uint32_t capacity,
                             void* user_data) = nullptr;
    std::uint32_t (*read_u32)(std::uint32_t address, void* user_data) = nullptr;
    void (*length_error)(const char* message, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Six 32-bit statistics words populated by `allocator_statistics_snapshot`
/// (VA 0x4B53C0, source-1983).
struct AllocatorStatistics {
    std::uint32_t traversed_and_initial_bytes = 0;
    std::uint32_t unflagged_block_count = 0;
    std::uint32_t total_minus_traversed = 0;
    std::uint32_t recorded_size = 0;
    std::uint32_t total_minus_unflagged = 0;
    std::uint32_t unflagged_and_initial_bytes = 0;
};
static_assert(sizeof(AllocatorStatistics) == 24u,
              "AllocatorStatistics size mismatch");

/// Explicit environment and memory-read/lock hooks for
/// `allocator_statistics_snapshot` (VA 0x4B53C0, source-1983).
struct AllocatorSnapshotEnvironment {
    std::uint32_t* end_marker = nullptr;    // original 0xc00b78
    std::uint32_t* initial_bytes = nullptr; // original 0xc00b6c
    std::uint32_t* total_bytes = nullptr;   // original 0xc00d04
    std::uint32_t* recorded_size = nullptr; // original 0xc00d08
    std::uint32_t* region_start = nullptr;  // original 0xc00d0c
    std::uint32_t* region_size = nullptr;   // original 0xc00d10
    void* lock = nullptr;                   // original 0xbfcbd0
    void (*enter)(void* lock, void* user_data) = nullptr;
    void (*leave)(void* lock, void* user_data) = nullptr;
    std::uint32_t (*read_u32)(std::uint32_t address, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Record holding three owned heap blocks at original 32-bit offsets +0x00,
/// +0x0c, and +0x18 (VA 0x55ED40, source-2225).
struct ThreePointerRecord {
    std::uint8_t* owned_00 = nullptr; // +0x00, released third with delete[]
    std::uint8_t gap_04[8]{};         // +0x04..+0x0b, untouched
    std::uint8_t* owned_0c = nullptr; // +0x0c, released second with delete[]
    std::uint8_t gap_10[8]{};         // +0x10..+0x17, untouched
    std::uint8_t* owned_18 = nullptr; // +0x18, released first with delete[]
    std::uint8_t tail_1c[4]{};        // +0x1c, untouched
};
static_assert(sizeof(void*) != 4u || offsetof(ThreePointerRecord, owned_00) == 0x00u,
              "ThreePointerRecord owned_00 32-bit offset mismatch");
static_assert(sizeof(void*) != 4u || offsetof(ThreePointerRecord, owned_0c) == 0x0cu,
              "ThreePointerRecord owned_0c 32-bit offset mismatch");
static_assert(sizeof(void*) != 4u || offsetof(ThreePointerRecord, owned_18) == 0x18u,
              "ThreePointerRecord owned_18 32-bit offset mismatch");

/// Explicit disposal hooks for `dispose_three_pointer_record` (VA 0x55ED40,
/// source-2225). `array_delete` is cached once on entry (matching IAT slot
/// 0x92d4a0); `scalar_delete` is loaded at the final call (matching IAT slot
/// 0x92d4b0).
struct ThreePointerDisposeHooks {
    void (*array_delete)(void* ptr, void* user_data) = nullptr;
    void (*scalar_delete)(void* ptr, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Four-slot 32-bit pointer token stack with parallel words and count at +0x20
/// (VA 0x548B30, source-608).
struct RecordPointerStack {
    std::uint32_t records[4]{};  // +0x00
    std::uint32_t parallel[4]{}; // +0x10
    std::uint32_t count = 0;     // +0x20
};
static_assert(offsetof(RecordPointerStack, count) == 0x20u,
              "RecordPointerStack count offset mismatch");

/// Owner holding recycled 32-bit pointer tokens at +0x158 and count at +0x168
/// (VA 0x548B30, source-608).
struct RecordPointerOwner {
    std::uint8_t unknown[0x158]{};     // +0x000..+0x157
    std::uint32_t recycled[4]{};       // +0x158..+0x167
    std::uint32_t recycle_count = 0;   // +0x168
    std::uint32_t unknown_16c = 0;     // +0x16c
    std::uint32_t active_stack_address = 0; // +0x170
};
static_assert(offsetof(RecordPointerOwner, recycled) == 0x158u,
              "RecordPointerOwner recycled offset mismatch");
static_assert(offsetof(RecordPointerOwner, recycle_count) == 0x168u,
              "RecordPointerOwner recycle_count offset mismatch");

/// Single-word stateful PRNG (VA 0x478850, source-638).
struct RiffRandom {
    std::uint32_t state = 0;
};
static_assert(sizeof(RiffRandom) == 4u, "RiffRandom size mismatch");

/// Partial object layout checked by `object_flags_channel_enabled` (VA
/// 0x443110, source-674).
struct ObjectFlags {
    std::uint8_t unknown00[0x4c]{};
    std::uint32_t channel_mask = 0; // +0x4c
    std::uint8_t unknown50[0x124]{};
    std::uint8_t flags = 0;         // +0x174
};
static_assert(offsetof(ObjectFlags, channel_mask) == 0x4cu,
              "ObjectFlags channel_mask offset mismatch");
static_assert(offsetof(ObjectFlags, flags) == 0x174u,
              "ObjectFlags flags offset mismatch");

/// Forward-copies a half-open range `[begin, end)` of opaque 16-byte records as
/// 4 ascending 32-bit words per record, skipping stores when the current
/// destination address is null while advancing by 16, and returning the
/// advanced destination pointer (original VA 0x4B3DF0, RVA 0xB3DF0, source-419).
void* record16_range_copy(const void* begin, const void* end, void* destination);

/// Initializes four embedded 20-byte records by setting `flag10 = 1` and
/// clearing `field0c`, `field04`, and `field08` while preserving `preserved`
/// and `preserved11[0..2]`, returning `block` (original VA 0x439220, RVA
/// 0x39220, source-604).
FourRecord20* initialize_four_record20(FourRecord20* block);

/// Default-initializes all 13 dwords of `record` (`-1.0f`, six `0u`,
/// `UINT32_MAX`, `0u`, four `1.0f`) and returns `record` (original VA 0x568200,
/// RVA 0x168200, source-770).
Record52* initialize_record52(Record52* record);

/// Copies 22 ascending 32-bit words from `source` to `destination` (preserving
/// forward partial-overlap propagation) and returns `destination` (original VA
/// 0x542120, RVA 0x142120, source-735).
Record88* record88_copy_construct(Record88* destination, const Record88* source);

/// Computes geometric 1.5x growth capacity for a 32-bit element vector header
/// using wrapping 32-bit address subtraction, signed SAR by 2, and overflow
/// fallback to `requested` (original VA 0x50DFE0, RVA 0x10DFE0, source-574).
std::uint32_t u32_vector_growth_capacity(const VectorHeader32& vector,
                                         std::uint32_t requested);

/// Ensures at least one spare 4-byte slot in `vectorfast<T>` (`VectorHeader32`)
/// using original SAR2 arithmetic, saturating 1.5x geometric growth, and
/// explicit reallocate/length-error hooks (original VA 0x561740, RVA 0x161740,
/// source-1685). `unused_argument` models the unread stack slot popped by RET 4.
void fast_vector_ensure_one_spare(VectorHeader32* vector,
                                  std::uint32_t unused_argument,
                                  const FastU32VectorHooks& hooks);

/// Allocates one raw storage slot from `pool` (or direct `operator_new` when
/// `requested_size != stride` or when the free list is empty with
/// `active_requests != 1`), refilling descending slot addresses on the initial
/// empty-list request (original VA 0x442BD0, RVA 0x42BD0, source-1980).
std::uint32_t fixed_stride_pool_allocate(FixedStridePool* pool,
                                         std::uint32_t requested_size,
                                         std::uint32_t stride,
                                         const FixedStridePoolHooks& hooks);

/// Clears `result`, acquires `env.lock`, walks 8-byte-aligned allocator blocks
/// up to `region_start + region_size`, `end_marker`, sentinel header `7`, or
/// address wrap below `*env.region_start`, populates all six statistics words,
/// releases `env.lock`, and returns `result` (original VA 0x4B53C0, RVA
/// 0xB53C0, source-1983).
AllocatorStatistics* allocator_statistics_snapshot(
    AllocatorStatistics* result,
    const AllocatorSnapshotEnvironment& env);

/// Disposes `owned_18`, `owned_0c`, and `owned_00` in that order through the
/// cached `hooks.array_delete` (even when null, clearing each field immediately
/// after its call), then calls `hooks.scalar_delete` on `record` and returns
/// `record` (original VA 0x55ED40, RVA 0x15ED40, source-2225).
ThreePointerRecord* dispose_three_pointer_record(
    ThreePointerRecord* record,
    std::uint32_t unused_argument,
    const ThreePointerDisposeHooks& hooks);

/// Decrements `stack->count`, reads the 32-bit token at `stack + count * 4`,
/// stores it into `owner + 0x158 + owner->recycle_count * 4` (preserving
/// store/count overlap), and increments `owner->recycle_count` (original VA
/// 0x548B30, RVA 0x148B30, source-608).
void recycle_record_pointer_stack(RecordPointerOwner* owner,
                                  RecordPointerStack* stack);

/// Advances `rng->state` via `rotl32(state * 39u + 0x27a39e8fu, 13)` and
/// returns `lower + ((state & 0x7fffffffu) % (upper - lower + 1u))` using
/// wrapping 32-bit unsigned width (original VA 0x478850, RVA 0x78850,
/// source-638). Callers must ensure `upper - lower + 1u != 0u`.
std::uint32_t random_range_inclusive(RiffRandom* rng,
                                     std::uint32_t lower,
                                     std::uint32_t upper);

/// Returns true iff `object.flags` has bits 0, 1, and 2 set (`(flags & 7) == 7`)
/// and bit `(channel & 31)` of `object.channel_mask` is non-zero (original VA
/// 0x443110, RVA 0x43110, source-674).
bool object_flags_channel_enabled(const ObjectFlags& object,
                                  std::uint32_t channel);

} // namespace rr::recovered::core
