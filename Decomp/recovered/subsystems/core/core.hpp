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
//   - pool32-table-initialize         (VA 0x41CD30, RVA 0x1CD30, pool32_table_initialize.S)
//   - pool-string-allocate            (VA 0x426A30, RVA 0x26A30, pool_string_allocate.S)
//   - pool-block-commit               (VA 0x426AF0, RVA 0x26AF0, pool_block_commit.S)
//   - pool-slot-release               (VA 0x426BE0, RVA 0x26BE0, pool_slot_release.S)
//   - arena-initialize-once           (VA 0x452D30, RVA 0x52D30, arena_initialize_once.S)
//   - pool32-chain-set-bitmap         (VA 0x453580, RVA 0x53580, pool32_chain_set_bitmap.S)
//   - arena-build-initial-block       (VA 0x4B4380, RVA 0xB4380, arena_build_initial_block.S)
//   - u16-vector-append-one           (VA 0x41C290, RVA 0x1C290, u16_vector_append_one.S)
//   - u16-vector-resize               (VA 0x41C300, RVA 0x1C300, u16_vector_range_insert_41c300.S)
//   - u16-vector-ensure-spare         (VA 0x41C470, RVA 0x1C470, u16_vector_ensure_spare.S)
//   - u16-vector-reallocate           (VA 0x41C560, RVA 0x1C560, u16_vector_reallocate.S)
//   - u32-vector-reallocate           (VA 0x426800, RVA 0x26800, u32_vector_reallocate.S)
//   - u32-allocate                    (VA 0x426880, RVA 0x26880, u32_allocate.S)
//   - u32-vector-copy-assign          (VA 0x43E240, RVA 0x3E240, u32_vector_copy_assign.S)
//   - u32-vector-initialize-capacity  (VA 0x43E630, RVA 0x3E630, u32_vector_initialize_capacity.S)
//   - u32-range-memmove-end           (VA 0x43E770, RVA 0x3E770, u32_range_memmove_end.S)
//   - u32-vector-range-cleanup        (VA 0x43E800, RVA 0x3E800, u32_vector_range_cleanup.S)
//   - u32-vector-cleanup-element      (VA 0x43E850, RVA 0x3E850, u32_vector_cleanup_element.S)
//   - record6-capacity-growth         (VA 0x5A9680, RVA 0x1A9680, source-1056)
//   - pointer-range-has-state-six-or-seven (VA 0x53C7C0, RVA 0x13C7C0, source-764)
//   - stream-append-u16-be            (VA 0x5CC7A0, RVA 0x1CC7A0, source-713)
//   - record40-vector-reallocate      (VA 0x429850, RVA 0x29850, record40_vector_reallocate.S)
//   - record56-float44-less           (VA 0x426EE0, RVA 0x26EE0, record56_float44_less.S)
//   - nested-primary-record-count     (VA 0x490E50, RVA 0x90E50, nested_primary_record_count.S)
//   - nested-record-count             (VA 0x490E60, RVA 0x90E60, nested_record_count.S)
//   - nested-resource44-count         (VA 0x512C80, RVA 0x112C80, nested_resource44_count.S)
//   - handle-record-flag10-present    (VA 0x499E40, RVA 0x99E40, handle_record_flag10_present.S)
//   - object-field78-present          (VA 0x438530, RVA 0x38530, object_field78_present.S)
//   - random-sign-float               (VA 0x478810, RVA 0x78810, random_sign_float.S)
//   - abs-float                       (VA 0x426CF0, RVA 0x26CF0, abs_float.S)
//   - float-cos-precise-bridge        (VA 0x41F4A0, RVA 0x1F4A0, source-1873, float_cos_precise_bridge.S)
//   - float-sin-precise-bridge        (VA 0x41F4D0, RVA 0x1F4D0, source-1874, float_sin_precise_bridge.S)
//   - float-pow-precise-bridge        (VA 0x4F2590, RVA 0xF2590, source-1876, float_pow_precise_bridge.S)
//   - sqrt-float-bridge               (VA 0x426D60, RVA 0x26D60, sqrt_float_bridge.S)
//   - random-unit-float               (VA 0x4787B0, RVA 0x787B0, random_unit_float.S)
//   - random-range-float              (VA 0x478890, RVA 0x78890, random_range_float.S)
//   - shared-noop-ret                 (VA 0x413F10, RVA 0x13F10, shared_noop_ret.S)
//   - shared-noop-pop4                (VA 0x4141C0, RVA 0x141C0, shared_noop_pop4.S)
//   - shared-zero-return              (VA 0x4142F0, RVA 0x142F0, shared_zero_return.S)
//   - shared-return-ecx               (VA 0x4167E0, RVA 0x167E0, shared_return_ecx.S)
//   - narrow-format-variadic          (VA 0x452CA0, RVA 0x52CA0, source-1889, narrow_format_variadic.S)
//
// Completes the byte-*, utf16-*, record6-*, record16-*, four-*, record32-*,
// record36-*, record40-*, record52-*, block64-*, record88-*, record513-*,
// record520-*, u32-*, fast-*, fixed-*, allocator-*, three-*, record-*,
// random-*, float-*, object-*, pointer-*, and stream-* batch clusters, plus
// narrow-format-variadic (source-1889) and all
// Decomp/native/{arena,pool,pool32,u16,u32,nested,handle,object,abs,float,sqrt,random,shared}_*.S
// routines.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstdarg>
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
inline constexpr std::uint32_t kU16VectorMaxSize = 0x7fffffffu;
inline constexpr std::uint32_t kU32VectorMaxSize = 0x3fffffffu;
inline constexpr std::uint32_t kRecord6VectorMaxSize = 0x2aaaaaaau;
inline constexpr std::uint32_t kRecord40VectorMaxSize = 0x06666666u;
inline constexpr std::size_t kRecord56Stride = 56u;
inline constexpr std::uint32_t kPointerRangeStateOffset = 0xd4u;
inline constexpr std::uint32_t kPointerRangeStateStride = 100u;
inline constexpr const char* kVectorTooLongErrorMessage = "vector<T> too long";
inline constexpr const char* kFastVectorLengthErrorMessage = "vectorfast<T> too long";
inline constexpr const char* kFixedStridePoolLengthErrorMessage = "vector<T> too long";
inline constexpr std::uint32_t kGlobalArenaSize = 0x20000000u;
inline constexpr std::uint32_t kGlobalArenaUsableSize = 0x1fffffe0u;
inline constexpr std::uint32_t kGlobalArenaInitialHeaderFlag = 1u;
inline constexpr std::uint32_t kGlobalArenaFencepostHeader = 0x20u;
inline constexpr std::uint32_t kGlobalArenaListHeadCount = 32u;
inline constexpr std::uint32_t kGlobalArenaDefaultListHeadsVa = 0x00c00b7cu;
inline constexpr std::uint32_t kVirtualAllocCommitReserve = 0x3000u;
inline constexpr std::uint32_t kVirtualAllocPageReadWrite = 4u;
inline constexpr std::size_t kPool32TableEntryCount = 0x160u;
inline constexpr std::size_t kPool32NodeStride = 32u;
inline constexpr std::size_t kStringPoolArenaSize = 0x20000u;
inline constexpr std::uint32_t kStringPoolInitialHeader0 = 0x80000001u;
inline constexpr std::uint32_t kStringPoolInitialHeader8 = 0x4000bfffu;
inline constexpr std::uint32_t kStringPoolAllocatedBit = 0x80000000u;
inline constexpr std::uint32_t kStringPoolTerminalBit = 0x40000000u;
inline constexpr std::uint32_t kStringPoolForwardSpanMask = 0x00007fffu;
inline constexpr std::uint32_t kStringPoolBackwardSpanMask = 0x3fff8000u;
/// Exact .rdata divisor at VA 0xA0684C (0x477FFF00 = 65535.0f) used by
/// `random_unit_float` (VA 0x4787B0) and `random_range_float` (VA 0x478890).
inline constexpr float kRandomFloatDenominator = 65535.0f;
/// Exact .rdata offset at VA 0xA063EC (0x00000000 = +0.0f) used by
/// `random_unit_float` (VA 0x4787B0).
inline constexpr float kRandomFloatOffset = 0.0f;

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

/// Intrusive free-list sentinel pair `(fd, bk)` initialized for each of the 32
/// bins in `arena_build_initial_block` (original 0xc00b84..0xc00c83).
struct ArenaListHeadPair {
    std::uint32_t fd = 0; // +0x08 from bin sentinel address
    std::uint32_t bk = 0; // +0x0c from bin sentinel address
};
static_assert(sizeof(ArenaListHeadPair) == 8u, "ArenaListHeadPair size mismatch");

/// Explicit state replacing the global 512 MiB arena globals read/written by
/// `arena_initialize_once` (VA 0x452D30), `arena_build_initial_block`
/// (VA 0x4B4380), and `allocator_statistics_snapshot` (VA 0x4B53C0).
struct GlobalArenaState {
    std::uint32_t arena_base = 0;      // original 0xbfcbec
    std::uint32_t arena_size = 0;      // original 0xbfcc08
    std::uint32_t free_size = 0;       // original 0xc00b6c (initial_bytes)
    std::uint32_t raw_base = 0;        // original 0xc00b70
    std::uint32_t aligned_base = 0;    // original 0xc00b78 (end_marker)
    std::uint32_t list_heads_va = kGlobalArenaDefaultListHeadsVa; // original 0xc00b7c
    ArenaListHeadPair list_heads[kGlobalArenaListHeadCount]{};    // original 0xc00b84..0xc00c83
    std::uint32_t size_a = 0;          // original 0xc00d04 (total_bytes)
    std::uint32_t size_b = 0;          // original 0xc00d08 (recorded_size)
    std::uint32_t base_copy = 0;       // original 0xc00d0c (region_start)
    std::uint32_t size_c = 0;          // original 0xc00d10 (region_size)
    std::uint32_t free_block = 0;      // original 0xc00d18
    void* lock_a = nullptr;            // original 0xbfcbd0
    void* lock_b = nullptr;            // original 0xbfcbf0
};

/// Explicit OS/memory hooks for `arena_initialize_once` (VA 0x452D30) and
/// `arena_build_initial_block` (VA 0x4B4380). When `build_initial_block` is
/// null, `arena_initialize_once` invokes `arena_build_initial_block` directly.
struct GlobalArenaHooks {
    void (*initialize_critical_section)(void* lock, void* user_data) = nullptr;
    std::uint32_t (*virtual_alloc)(std::uint32_t address,
                                   std::uint32_t size,
                                   std::uint32_t allocation_type,
                                   std::uint32_t protect,
                                   void* user_data) = nullptr;
    void (*write_u32)(std::uint32_t address,
                      std::uint32_t value,
                      void* user_data) = nullptr;
    void (*build_initial_block)(GlobalArenaState* state,
                                const GlobalArenaHooks& hooks) = nullptr;
    void* user_data = nullptr;
};

/// One 12-byte entry cleared by `pool32_table_initialize` (VA 0x41CD30).
struct Pool32TableEntry {
    std::uint32_t words[3]{};
};
static_assert(sizeof(Pool32TableEntry) == 12u, "Pool32TableEntry size mismatch");

/// 352-entry (`0x160`) 12-byte table followed immediately by the 1-byte
/// initialized flag at offset `0x1080` (original 0xbfbab0..0xbfcb30; VA 0x41CD30).
struct Pool32Table {
    Pool32TableEntry entries[kPool32TableEntryCount]{};
    std::uint8_t flag = 0;
};
static_assert(offsetof(Pool32Table, flag) == 0x1080u,
              "Pool32Table flag offset mismatch");

/// 32-byte intrusive pool node walked by `pool32_chain_set_bitmap`
/// (VA 0x453580). Preserves exact 32-byte stride on both 32-bit and 64-bit
/// targets (and exact `+0x0c` `next` offset on 32-bit).
struct Pool32Node {
    std::uint32_t words00[3]{}; // +0x00..+0x0b
    Pool32Node* next = nullptr; // +0x0c (32-bit) / +0x10 (64-bit)
    std::uint8_t tail[sizeof(void*) == 4u ? 16u : 8u]{};
};
static_assert(sizeof(Pool32Node) == kPool32NodeStride,
              "Pool32Node size must be 32 bytes");
static_assert(sizeof(void*) != 4u || offsetof(Pool32Node, next) == 0x0cu,
              "Pool32Node next 32-bit offset mismatch");

/// Explicit bitmap environment for `pool32_chain_set_bitmap` (VA 0x453580),
/// replacing globals at `0xbfcc0c` (`pool_base`), `0xc007b0` (`bitmap`), and
/// `0xc007b4` (`bit_count`).
struct Pool32BitmapState {
    const void* pool_base = nullptr; // original 0xbfcc0c
    std::uint32_t* bitmap = nullptr; // original 0xc007b0
    std::uint32_t bit_count = 0;     // original 0xc007b4
};

/// Explicit state for the 128 KiB string-pool arena (original global pointer
/// at `0xbfcb38`; VAs 0x426A30, 0x426AF0, 0x426BE0).
struct StringPoolArena {
    std::uint8_t* base = nullptr;
    std::size_t size = kStringPoolArenaSize;
};

/// Explicit allocation/zeroing/commit hooks for `pool_string_allocate`
/// (VA 0x426A30). When `zero_arena` is null, `std::memset` zeros the newly
/// allocated 128 KiB buffer; when `commit_block` is null, `pool_block_commit`
/// is invoked directly.
struct StringPoolHooks {
    void* (*allocate_arena)(std::size_t size, void* user_data) = nullptr;
    void (*zero_arena)(void* ptr, std::size_t size, void* user_data) = nullptr;
    void (*commit_block)(std::uint32_t* offset_slot,
                         StringPoolArena* arena,
                         std::uint8_t* block,
                         const char* source,
                         std::uint32_t aligned_bytes,
                         void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Initializes the 512 MiB global arena metadata (`size_a`, `size_b`, `size_c`
/// = `0x20000000`, `raw_base` = `base_copy` = `arena_base`), 32 self-linked
/// intrusive list-head pairs, 8-byte-aligned initial free block
/// (`aligned_base`, `free_size = 0x1fffffe0 - pad`, `free_block`), top header
/// (`free_size | 1`), and trailing fencepost (`0x20`) at
/// `aligned_base + free_size + 4` (original VA 0x4B4380, RVA 0xB4380,
/// `Decomp/native/arena_build_initial_block.S`).
void arena_build_initial_block(GlobalArenaState* state,
                               const GlobalArenaHooks& hooks);

/// One-time bootstrap for the global 512 MiB arena: returns immediately when
/// `state->arena_base != 0`, otherwise initializes `lock_a` and `lock_b`,
/// allocates `0x20000000` bytes with `MEM_COMMIT|MEM_RESERVE` (`0x3000`) and
/// `PAGE_READWRITE` (`4`), records `arena_base` and `arena_size`, and invokes
/// `arena_build_initial_block` (or `hooks.build_initial_block`) (original VA
/// 0x452D30, RVA 0x52D30, `Decomp/native/arena_initialize_once.S`).
void arena_initialize_once(GlobalArenaState* state,
                           const GlobalArenaHooks& hooks);

/// Clears `table->flag` to 0 and then zeroes all `0x160` (352) 12-byte table
/// entries in descending word order (`words[2]`, `words[1]`, `words[0]`) per
/// entry (original VA 0x41CD30, RVA 0x1CD30,
/// `Decomp/native/pool32_table_initialize.S`). `unused_argument` models the
/// unread stack slot popped by `RET 4`.
void pool32_table_initialize(Pool32Table* table,
                             std::uint32_t unused_argument = 0u);

/// Walks the singly-linked `Pool32Node` chain starting at `head` (stopping on
/// null), computes `bit_index = ((uint32_t(node - pool_base) >> 5) * 2)` per
/// node, and when `bit_index < state.bit_count` sets that bit in
/// `state.bitmap` (original VA 0x453580, RVA 0x53580,
/// `Decomp/native/pool32_chain_set_bitmap.S`).
void pool32_chain_set_bitmap(const Pool32Node* head,
                             const Pool32BitmapState& state);

/// Commits NUL-terminated `source` into free block `block` within `arena`
/// using `aligned_bytes` (multiple of 8), sets bit 31 and the forward span on
/// `block` while preserving its backward span, copies `source` + NUL to
/// `block + 4`, writes `uint32_t(block - arena.base)` into `*offset_slot`, and
/// either propagates the terminal bit on exact-size commits or splits a free
/// remainder block (updating the terminal bit or the following block's
/// backward-span bits) (original VA 0x426AF0, RVA 0x26AF0,
/// `Decomp/native/pool_block_commit.S`).
void pool_block_commit(std::uint32_t* offset_slot,
                       StringPoolArena& arena,
                       std::uint8_t* block,
                       const char* source,
                       std::uint32_t aligned_bytes);

/// Lazily allocates and initializes the 128 KiB string-pool arena
/// (`header[0] = 0x80000001`, `header[+8] = 0x4000bfff`), clears `*offset_slot`
/// to 0 for an empty string (after lazy init), rounds `strlen(source) + 5` up
/// to a multiple of 8, first-fit scans arena headers until a free block of at
/// least `aligned_bytes` is found (leaving `*offset_slot` unchanged if the
/// terminal block is reached with no fit), and commits via `pool_block_commit`
/// (or `hooks.commit_block`) (original VA 0x426A30, RVA 0x26A30,
/// `Decomp/native/pool_string_allocate.S`).
void pool_string_allocate(std::uint32_t* offset_slot,
                          const char* source,
                          StringPoolArena* arena,
                          const StringPoolHooks& hooks);

/// Releases `*offset_slot` from `arena`: returns immediately when `*offset_slot
/// == 0`, otherwise clears bit 31, coalesces an adjacent free successor block
/// (note: original VA 0x426c12 reads `block + block_bytes` without checking
/// the terminal bit; this portable recovery skips that read only when the
/// block is terminal and `offset + block_bytes + 4 > arena.size` to avoid
/// out-of-bounds UB), coalesces an adjacent free predecessor block (unless the
/// predecessor is `arena.base`), updates the following block's backward-span
/// bits when non-terminal, and clears `*offset_slot = 0` (original VA 0x426BE0,
/// RVA 0x26BE0, `Decomp/native/pool_slot_release.S`).
void pool_slot_release(std::uint32_t* offset_slot, StringPoolArena& arena);

/// Portable native-pointer 16-bit element vector header matching the 3-pointer
/// begin/end/capacity_end layout of `VectorHeader32` (VAs 0x41C290, 0x41C300,
/// 0x41C470, 0x41C560).
struct U16Vector {
    std::uint16_t* begin = nullptr;        // +0x00
    std::uint16_t* end = nullptr;          // +0x04 (32-bit)
    std::uint16_t* capacity_end = nullptr; // +0x08 (32-bit)
};
static_assert(sizeof(void*) != 4u || sizeof(U16Vector) == sizeof(VectorHeader32),
              "U16Vector 32-bit size mismatch");

/// Portable native-pointer 32-bit element vector header matching the 3-pointer
/// begin/end/capacity_end layout of `VectorHeader32` (VAs 0x426800, 0x43E240,
/// 0x43E630, 0x43E800, 0x43E850).
struct U32Vector {
    std::uint32_t* begin = nullptr;        // +0x00
    std::uint32_t* end = nullptr;          // +0x04 (32-bit)
    std::uint32_t* capacity_end = nullptr; // +0x08 (32-bit)
};
static_assert(sizeof(void*) != 4u || sizeof(U32Vector) == sizeof(VectorHeader32),
              "U32Vector 32-bit size mismatch");

/// Explicit allocation, copy, error, and internal-call hooks for `U16Vector`
/// lifecycle routines (VAs 0x41C290..0x41C5DA). When hooks are null, standard
/// `::operator new(..., std::nothrow)`, `::operator delete`, `std::memmove`,
/// and direct sibling routines are used.
struct U16VectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void* (*move_bytes)(void* dst,
                        const void* src,
                        std::size_t bytes,
                        void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    bool (*reallocate_override)(U16Vector* vector,
                                std::uint32_t new_capacity,
                                void* user_data) = nullptr;
    bool (*ensure_spare_override)(U16Vector* vector,
                                  std::uint32_t count,
                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit allocation, copy, error, and internal-call hooks for `u32_allocate`
/// and `U32Vector` lifecycle routines (VAs 0x426800..0x4268B2,
/// 0x43E240..0x43E880). When hooks are null, standard `::operator new(...,
/// std::nothrow)`, `::operator delete`, `std::memmove`, and direct sibling
/// routines are used.
struct U32VectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void* (*move_bytes)(void* dst,
                        const void* src,
                        std::size_t bytes,
                        void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    bool (*initialize_capacity_override)(U32Vector* vector,
                                         std::uint32_t count,
                                         void* user_data) = nullptr;
    std::uint32_t* (*copy_elements_override)(const std::uint32_t* first,
                                             const std::uint32_t* last,
                                             std::uint32_t* destination,
                                             void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Reallocates `vector` storage to `new_capacity` 16-bit elements: checks
/// `new_capacity <= 0x7fffffff` and `operator new(new_capacity * 2)` when
/// non-zero (invoking `on_bad_alloc` and returning false on overflow/OOM),
/// transfers `(end - begin) & ~1` bytes via `memmove`, frees the previous
/// non-null buffer, and publishes the updated `begin`, `end`, and
/// `capacity_end` (original VA 0x41C560, RVA 0x1C560,
/// `Decomp/native/u16_vector_reallocate.S`).
bool u16_vector_reallocate(U16Vector& vector,
                           std::uint32_t new_capacity,
                           const U16VectorHooks& hooks = {});

/// Ensures at least `count` spare 16-bit elements in `vector`: returns true
/// immediately when `spare >= count`, enforces `0x7fffffff - size >= count`
/// (reporting `"vector<T> too long"` via `on_length_error` and returning false
/// on overflow), computes saturating 1.5x growth capacity (`max(grown,
/// size + count)`), and delegates to `u16_vector_reallocate` (or
/// `hooks.reallocate_override`) (original VA 0x41C470, RVA 0x1C470,
/// `Decomp/native/u16_vector_ensure_spare.S`).
bool u16_vector_ensure_spare(U16Vector& vector,
                             std::uint32_t count,
                             const U16VectorHooks& hooks = {});

/// Appends one `uint16_t` referenced by `value` to `vector`, preserving an
/// aliased element index inside `[begin, end)` across growth via
/// `u16_vector_ensure_spare(vector, 1)` (or `hooks.ensure_spare_override`),
/// skipping the element store when `vector.end == nullptr`, and advancing
/// `vector.end` by one element (original VA 0x41C290, RVA 0x1C290,
/// `Decomp/native/u16_vector_append_one.S`).
bool u16_vector_append_one(U16Vector& vector,
                           const std::uint16_t* value,
                           const U16VectorHooks& hooks = {});

/// Resizes `vector` to `target_size` 16-bit elements: shrinks `vector.end`
/// when `size > target_size`, no-ops when `size == target_size`, and otherwise
/// ensures `target_size - size` spare elements (rebasing `fill_value` if
/// aliased inside `[begin, end)` before growth), fills the newly appended
/// slots by reading `*fill_value` on each iteration, and advances `vector.end`
/// (original VA 0x41C300, RVA 0x1C300,
/// `Decomp/native/u16_vector_range_insert_41c300.S`).
bool u16_vector_resize(U16Vector& vector,
                       std::uint32_t target_size,
                       const std::uint16_t* fill_value,
                       const U16VectorHooks& hooks = {});

/// Allocates raw storage for `count` 32-bit words: returns `nullptr` when
/// `count == 0`, reports `on_bad_alloc` and returns `nullptr` when
/// `count > 0x3fffffff` or `allocate(count * 4)` returns null, and returns the
/// allocated `uint32_t*` otherwise (original VA 0x426880, RVA 0x26880,
/// `Decomp/native/u32_allocate.S`).
std::uint32_t* u32_allocate(std::uint32_t count,
                            const U32VectorHooks& hooks = {});

/// Reallocates `vector` storage to `new_capacity` 32-bit elements: checks
/// `new_capacity <= 0x3fffffff` and `operator new(new_capacity * 4)` when
/// non-zero (invoking `on_bad_alloc` and returning false on overflow/OOM),
/// transfers `(end - begin) & ~3` bytes via `memmove`, frees the previous
/// non-null buffer, and publishes `begin`, `end`, and `capacity_end` (original
/// VA 0x426800, RVA 0x26800, `Decomp/native/u32_vector_reallocate.S`).
bool u32_vector_reallocate(U32Vector& vector,
                           std::uint32_t new_capacity,
                           const U32VectorHooks& hooks = {});

/// Zeroes `vector.begin`, `vector.end`, and `vector.capacity_end`, returns
/// false when `count == 0`, enforces `count <= 0x3fffffff` (reporting
/// `"vector<T> too long"` via `on_length_error` and returning false), allocates
/// `count * 4` bytes (reporting `on_bad_alloc` and returning false on null),
/// publishes `begin = end = ptr` and `capacity_end = ptr + count`, and returns
/// true (original VA 0x43E630, RVA 0x3E630,
/// `Decomp/native/u32_vector_initialize_capacity.S`).
bool u32_vector_initialize_capacity(U32Vector& vector,
                                    std::uint32_t count,
                                    const U32VectorHooks& hooks = {});

/// Moves the 32-bit element range `[first, last)` (`(last - first) & ~3`
/// bytes) into `destination` via `memmove` (or `hooks.move_bytes`) and returns
/// `memmove_result + byte_count` (original VA 0x43E770, RVA 0x3E770,
/// `Decomp/native/u32_range_memmove_end.S`).
std::uint32_t* u32_range_memmove_end(const std::uint32_t* first,
                                     const std::uint32_t* last,
                                     std::uint32_t* destination,
                                     const U32VectorHooks& hooks = {});

/// Copy-assigns `source` into `destination` preserving all five original
/// branches: self-assignment no-op, empty-source logical clear retaining
/// allocation, single `memmove` when `src_size <= dst_size`, split two-piece
/// `memmove` when `dst_size < src_size <= dst_capacity`, and old-buffer delete
/// followed by `u32_vector_initialize_capacity` + `u32_range_memmove_end` when
/// `src_size > dst_capacity`, returning `destination` (original VA 0x43E240,
/// RVA 0x3E240, `Decomp/native/u32_vector_copy_assign.S`).
U32Vector* u32_vector_copy_assign(U32Vector* destination,
                                  const U32Vector* source,
                                  const U32VectorHooks& hooks = {});

/// Releases `vector->begin` via `deallocate` (or `::operator delete`) and
/// zeroes `begin`, `end`, and `capacity_end` when `vector->begin != nullptr`;
/// leaves all three fields untouched when `vector->begin == nullptr` (original
/// VA 0x43E850, RVA 0x3E850, `Decomp/native/u32_vector_cleanup_element.S`).
void u32_vector_cleanup_element(U32Vector* vector,
                                const U32VectorHooks& hooks = {});

/// Iterates over `[first, last)` of `U32Vector` elements, releasing each
/// non-null `begin` pointer and zeroing that element's three header pointers
/// while leaving null-`begin` elements untouched (`unused_arg2` and
/// `unused_arg3` model the two unread caller-supplied stack words) (original
/// VA 0x43E800, RVA 0x3E800, `Decomp/native/u32_vector_range_cleanup.S`).
void u32_vector_range_cleanup(U32Vector* first,
                              U32Vector* last,
                              const U32VectorHooks& hooks = {},
                              std::uint32_t unused_arg2 = 0u,
                              std::uint32_t unused_arg3 = 0u);

/// Explicit 32-bit address-space read hook for
/// `pointer_range_has_state_six_or_seven` (VA 0x53C7C0, source-764).
struct PointerRangeStateHooks {
    std::uint32_t (*read_u32)(std::uint32_t address, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Partial big-endian output byte stream layout matching original 32-bit
/// offsets `buffer` (+0x08) and `cursor` (+0x14) (VA 0x5CC7A0, source-713).
struct BigEndianByteStream {
    std::uint32_t unknown00 = 0;
    std::uint32_t unknown04 = 0;
    std::uint8_t* buffer = nullptr; // +0x08 (32-bit)
    std::uint32_t unknown0c = 0;
    std::uint32_t unknown10 = 0;
    std::uint32_t cursor = 0;       // +0x14 (32-bit)
    std::uint32_t unknown18 = 0;
};
static_assert(sizeof(void*) != 4u || offsetof(BigEndianByteStream, buffer) == 0x08u,
              "BigEndianByteStream buffer 32-bit offset mismatch");
static_assert(sizeof(void*) != 4u || offsetof(BigEndianByteStream, cursor) == 0x14u,
              "BigEndianByteStream cursor 32-bit offset mismatch");

/// Portable native-pointer 40-byte record vector header matching the 3-pointer
/// begin/end/capacity_end layout of `VectorHeader32` (VA 0x429850,
/// `Decomp/native/record40_vector_reallocate.S`).
struct Record40Vector {
    Record40* begin = nullptr;        // +0x00
    Record40* end = nullptr;          // +0x04 (32-bit)
    Record40* capacity_end = nullptr; // +0x08 (32-bit)
};
static_assert(sizeof(void*) != 4u || sizeof(Record40Vector) == sizeof(VectorHeader32),
              "Record40Vector 32-bit size mismatch");

/// Explicit allocation, deallocation, bad-alloc, and range-copy hooks for
/// `record40_vector_reallocate` (VA 0x429850). When null, standard
/// `::operator new(..., std::nothrow)`, `::operator delete`, and
/// `record40_range_copy` are used.
struct Record40VectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void* (*copy_range_override)(const void* first,
                                 const void* last,
                                 void* destination,
                                 void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// 56-byte record layout compared by `record56_float44_less` via its float
/// field at byte offset +0x2C (44) (VA 0x426EE0,
/// `Decomp/native/record56_float44_less.S`).
struct Record56 {
    std::uint8_t unknown00[0x2cu]{};
    float key44 = 0.0f; // +0x2c
    std::uint8_t unknown30[0x08u]{};
};
static_assert(sizeof(Record56) == kRecord56Stride, "Record56 size mismatch");
static_assert(offsetof(Record56, key44) == 0x2cu,
              "Record56 key44 offset mismatch");

/// Primary nested descriptor referenced at `owner + 0x20` by
/// `nested_primary_record_count` (VA 0x490E50,
/// `Decomp/native/nested_primary_record_count.S`).
struct NestedPrimaryDescriptor {
    std::uint32_t unknown00 = 0; // +0x00
    std::uint32_t unknown04 = 0; // +0x04
    std::uint32_t count08 = 0;   // +0x08
};
static_assert(offsetof(NestedPrimaryDescriptor, count08) == 0x08u,
              "NestedPrimaryDescriptor count08 offset mismatch");

/// Secondary nested descriptor referenced at `owner + 0x44` by
/// `nested_record_count` (VA 0x490E60, field `+0x14`) and
/// `nested_resource44_count` (VA 0x512C80, field `+0x1c`).
struct NestedRecordDescriptor {
    std::uint32_t unknown00[5]{}; // +0x00..+0x13
    std::uint32_t count14 = 0;    // +0x14
    std::uint32_t unknown18 = 0;  // +0x18
    std::uint32_t count1c = 0;    // +0x1c
};
static_assert(offsetof(NestedRecordDescriptor, count14) == 0x14u,
              "NestedRecordDescriptor count14 offset mismatch");
static_assert(offsetof(NestedRecordDescriptor, count1c) == 0x1cu,
              "NestedRecordDescriptor count1c offset mismatch");

/// Portable owner layout pairing the nullable descriptor pointers at original
/// 32-bit offsets `+0x20` (`primary_descriptor`) and `+0x44`
/// (`record_descriptor`) (VAs 0x490E50, 0x490E60, 0x512C80).
struct NestedRecordOwner {
    std::uint8_t unknown00[0x20u]{};
    const NestedPrimaryDescriptor* primary_descriptor = nullptr; // +0x20 (32-bit)
    std::uint8_t unknown24[0x20u]{};
    const NestedRecordDescriptor* record_descriptor = nullptr;   // +0x44 (32-bit)
};
static_assert(sizeof(void*) != 4u ||
                  offsetof(NestedRecordOwner, primary_descriptor) == 0x20u,
              "NestedRecordOwner primary_descriptor 32-bit offset mismatch");
static_assert(sizeof(void*) != 4u ||
                  offsetof(NestedRecordOwner, record_descriptor) == 0x44u,
              "NestedRecordOwner record_descriptor 32-bit offset mismatch");

/// Record with boolean flag byte at offset +0x10 checked by
/// `handle_record_flag10_present` (VA 0x499E40,
/// `Decomp/native/handle_record_flag10_present.S`).
struct FlaggedRecord10 {
    std::uint8_t unknown00[0x10u]{};
    std::uint8_t flag10 = 0; // +0x10
};
static_assert(offsetof(FlaggedRecord10, flag10) == 0x10u,
              "FlaggedRecord10 flag10 offset mismatch");

/// Handle whose leading pointer references a nullable `FlaggedRecord10`
/// (VA 0x499E40, `Decomp/native/handle_record_flag10_present.S`).
struct RecordFlag10Handle {
    const FlaggedRecord10* record = nullptr; // +0x00
};

/// Partial object layout exposing the 32-bit field at offset +0x78 checked by
/// `object_field78_present` (VA 0x438530,
/// `Decomp/native/object_field78_present.S`).
struct ObjectField78 {
    std::uint8_t unknown00[0x78u]{};
    std::uint32_t field78 = 0; // +0x78
};
static_assert(offsetof(ObjectField78, field78) == 0x78u,
              "ObjectField78 field78 offset mismatch");

/// Computes geometric 1.5x growth capacity for a 6-byte element vector header
/// using wrapping 32-bit address subtraction, signed division by 6 truncated
/// toward zero, and unsigned overflow guard at `0x2aaaaaaa` (original VA
/// 0x5A9680, RVA 0x1A9680, source-1056, `Decomp/native/record6_capacity_growth.S`).
std::uint32_t record6_capacity_growth(const VectorHeader32& vector,
                                      std::uint32_t requested);

/// Scans a 32-bit address-space pointer range `[range.begin, range.end)` (empty
/// when the wrapped byte distance is signed-negative or `< 4`) via
/// `hooks.read_u32` and returns true iff any entry's 32-bit state word at
/// `object + uint32_t(index) * 100 + 0xd4` equals `6` or `7` (original VA
/// 0x53C7C0, RVA 0x13C7C0, source-764). `unused_argument` models the ignored
/// first stdcall stack slot.
bool pointer_range_has_state_six_or_seven(std::uint32_t unused_argument,
                                          std::int32_t index,
                                          const VectorHeader32& range,
                                          const PointerRangeStateHooks& hooks);

/// Native-pointer convenience overload of `pointer_range_has_state_six_or_seven`
/// scanning `[begin, end)` where each non-null byte pointer has a 32-bit state
/// word at `uint32_t(index) * 100 + 0xd4` (VA 0x53C7C0, source-764).
bool pointer_range_has_state_six_or_seven(std::uint32_t unused_argument,
                                          std::int32_t index,
                                          const std::uint8_t* const* begin,
                                          const std::uint8_t* const* end);

/// Appends the low 16 bits of `value` in big-endian order (high byte first,
/// then low byte) into `stream->buffer` at `stream->cursor`, incrementing
/// `stream->cursor` after each store and reloading both `buffer` and `cursor`
/// between writes to preserve self-aliasing semantics (original VA 0x5CC7A0,
/// RVA 0x1CC7A0, source-713).
void stream_append_u16_be(BigEndianByteStream* stream, std::uint32_t value);

/// Reallocates `vector` storage to `new_capacity` 40-byte records: checks
/// `new_capacity <= 0x06666666` and `allocate(new_capacity * 40)` when
/// non-zero (invoking `on_bad_alloc` and returning false on overflow/OOM),
/// copies `[begin, end)` via `record40_range_copy` (or
/// `hooks.copy_range_override`), reloads the element count, frees the previous
/// non-null buffer, and publishes `begin`, `end`, and `capacity_end` (original
/// VA 0x429850, RVA 0x29850, `Decomp/native/record40_vector_reallocate.S`).
bool record40_vector_reallocate(Record40Vector& vector,
                                std::uint32_t new_capacity,
                                const Record40VectorHooks& hooks = {});

/// Compares `lhs->key44` against `rhs->key44` using IEEE-754 strict less-than
/// (`comiss rhs->key44, lhs->key44; seta al`), returning false whenever either
/// operand is NaN or equal (original VA 0x426EE0, RVA 0x26EE0,
/// `Decomp/native/record56_float44_less.S`).
bool record56_float44_less(const Record56* lhs, const Record56* rhs);

/// Returns `owner.primary_descriptor->count08` when `primary_descriptor` is
/// non-null, or `0` otherwise (original VA 0x490E50, RVA 0x90E50,
/// `Decomp/native/nested_primary_record_count.S`).
std::uint32_t nested_primary_record_count(const NestedRecordOwner& owner);

/// Returns `owner.record_descriptor->count14` when `record_descriptor` is
/// non-null, or `0` otherwise (original VA 0x490E60, RVA 0x90E60,
/// `Decomp/native/nested_record_count.S`).
std::uint32_t nested_record_count(const NestedRecordOwner& owner);

/// Returns `owner.record_descriptor->count1c` when `record_descriptor` is
/// non-null, or `0` otherwise (original VA 0x512C80, RVA 0x112C80,
/// `Decomp/native/nested_resource44_count.S`).
std::uint32_t nested_resource44_count(const NestedRecordOwner& owner);

/// Returns true iff `handle.record != nullptr` and `handle.record->flag10 != 0`
/// (original VA 0x499E40, RVA 0x99E40,
/// `Decomp/native/handle_record_flag10_present.S`).
bool handle_record_flag10_present(const RecordFlag10Handle& handle);

/// Returns true iff `object.field78 != 0` (original VA 0x438530, RVA 0x38530,
/// `Decomp/native/object_field78_present.S`).
bool object_field78_present(const ObjectField78& object);

/// Advances `rng->state` via `rotl32(state * 39u + 0x27a39e8fu, 13)` and
/// returns `-1.0f` when `(state & 0x8000u) != 0` or `+1.0f` otherwise
/// (original VA 0x478810, RVA 0x78810, `Decomp/native/random_sign_float.S`).
float random_sign_float(RiffRandom* rng);

/// Computes single-precision absolute value matching the original
/// `cvtps2pd -> andpd(0x7fffffffffffffff) -> cvtpd2ps` sequence (clearing the
/// sign bit including `-0.0f` and `-inf`, and quietening signaling NaNs)
/// (original VA 0x426CF0, RVA 0x26CF0, `Decomp/native/abs_float.S`).
float abs_float(float value);

/// Explicit callback hook for single-argument double-precision math bridges
/// (`float_cos_precise_bridge`, `float_sin_precise_bridge`,
/// `sqrt_float_bridge`). When `invoke` is null, the bridge falls back to the
/// corresponding `<cmath>` double routine (`std::cos`, `std::sin`, `std::sqrt`).
struct FloatUnaryMathHooks {
    double (*invoke)(double value, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit callback hook for two-argument double-precision math bridges
/// (`float_pow_precise_bridge`). When `invoke` is null, the bridge falls back
/// to `std::pow`.
struct FloatBinaryMathHooks {
    double (*invoke)(double base, double exponent, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Promotes `angle` to `double`, invokes `hooks.invoke` (or `std::cos` when
/// null, modelling `_libm_sse2_cos_precise` via thunk `0x8F8F22` / IAT
/// `0x92D42C`), and narrows the result back to `float` (original VA 0x41F4A0,
/// RVA 0x1F4A0, source-1873, `Decomp/native/float_cos_precise_bridge.S`).
float float_cos_precise_bridge(float angle,
                               const FloatUnaryMathHooks& hooks = {});

/// Promotes `value` to `double`, invokes `hooks.invoke` (or `std::sin` when
/// null, modelling `_libm_sse2_sin_precise` via thunk `0x8F8F34` / IAT
/// `0x92D420`), and narrows the result back to `float` (original VA 0x41F4D0,
/// RVA 0x1F4D0, source-1874, `Decomp/native/float_sin_precise_bridge.S`).
float float_sin_precise_bridge(float value,
                               const FloatUnaryMathHooks& hooks = {});

/// Promotes `base` and `exponent` to `double`, invokes `hooks.invoke` (or
/// `std::pow` when null, modelling `_libm_sse2_pow_precise` via thunk
/// `0x8F8F2E` / IAT `0x92D424`), and narrows the result back to `float`
/// (original VA 0x4F2590, RVA 0xF2590, source-1876,
/// `Decomp/native/float_pow_precise_bridge.S`).
float float_pow_precise_bridge(float base,
                               float exponent,
                               const FloatBinaryMathHooks& hooks = {});

/// Promotes `value` to `double`, invokes `hooks.invoke` (or `std::sqrt` when
/// null, modelling `_libm_sse2_sqrt_precise` via thunk `0x8F8D60`), and
/// narrows the result back to `float` (original VA 0x426D60, RVA 0x26D60,
/// `Decomp/native/sqrt_float_bridge.S`).
float sqrt_float_bridge(float value,
                        const FloatUnaryMathHooks& hooks = {});

/// Advances `rng->state` via `rotl32(state * 39u + 0x27a39e8fu, 13)`, extracts
/// the low 16 bits (`state & 0xffffu`), converts to `float` via `double`,
/// divides by `65535.0f` (`0xA0684C`), and adds `0.0f` (`0xA063EC`) to yield a
/// value in `[0.0f, 1.0f]` (original VA 0x4787B0, RVA 0x787B0,
/// `Decomp/native/random_unit_float.S`).
float random_unit_float(RiffRandom* rng);

/// Advances `rng->state` via `rotl32(state * 39u + 0x27a39e8fu, 13)`, extracts
/// the low 16 bits (`state & 0xffffu`), computes
/// `(float(low16) / 65535.0f) * (upper - lower) + lower` in IEEE-754
/// single-precision order (matching `0xA0684C` and `divss`/`subss`/`mulss`/
/// `addss`) (original VA 0x478890, RVA 0x78890,
/// `Decomp/native/random_range_float.S`).
float random_range_float(RiffRandom* rng, float lower, float upper);

/// Shared empty no-op leaf (`ret`; 100 direct call sites plus callback table
/// `0xBAF470`) (original VA 0x413F10, RVA 0x13F10,
/// `Decomp/native/shared_noop_ret.S`).
void shared_noop_ret();

/// Shared single-argument no-op leaf (`ret 4`) discarding one unread 32-bit
/// stack argument without accessing memory (original VA 0x4141C0, RVA 0x141C0,
/// `Decomp/native/shared_noop_pop4.S`).
void shared_noop_pop4(std::uint32_t unused_argument = 0u);

/// Shared zero-returning leaf (`xor eax, eax; ret`; CRT and vtable reuse)
/// (original VA 0x4142F0, RVA 0x142F0, `Decomp/native/shared_zero_return.S`).
std::uint32_t shared_zero_return();

/// Shared thiscall identity leaf (`mov eax, ecx; ret`; 86 direct call sites)
/// returning the incoming pointer unchanged without dereferencing it (original
/// VA 0x4167E0, RVA 0x167E0, `Decomp/native/shared_return_ecx.S`).
void* shared_return_ecx(void* self);
const void* shared_return_ecx(const void* self);

/// Explicit CRT formatting hooks for `narrow_format_vlist` /
/// `narrow_format_variadic_with_hooks` (VA 0x452CA0, source-1889,
/// `Decomp/native/narrow_format_variadic.S`). When null, standard
/// `std::vsnprintf` reproduces `_vsnprintf_s(..., SIZE_MAX, ...)` truncation
/// (`-1`) and `_vscprintf` untruncated length measurement.
struct NarrowFormatHooks {
    int (*vsnprintf_s)(char* destination,
                       std::size_t size,
                       std::size_t count,
                       const char* format,
                       std::va_list arguments,
                       void* user_data) = nullptr; // IAT 0x92d3bc
    int (*vscprintf)(const char* format,
                     std::va_list arguments,
                     void* user_data) = nullptr; // IAT 0x92d3a8
    void* user_data = nullptr;
};

/// Formats into `destination[0..size)` via `_vsnprintf_s(destination, size,
/// static_cast<std::size_t>(-1), format, args)` when `size != 0`, and falls
/// back to `_vscprintf(format, args)` from the start of the argument list when
/// `size == 0` or `_vsnprintf_s` returns exactly `-1` (original VA 0x452CA0,
/// RVA 0x52CA0, source-1889, `Decomp/native/narrow_format_variadic.S`).
int narrow_format_vlist(char* destination,
                        std::size_t size,
                        const char* format,
                        std::va_list arguments,
                        const NarrowFormatHooks& hooks = {});

/// Variadic entry point for `narrow_format_vlist` with explicit hooks
/// (VA 0x452CA0, source-1889).
int narrow_format_variadic_with_hooks(const NarrowFormatHooks& hooks,
                                      char* destination,
                                      std::size_t size,
                                      const char* format,
                                      ...);

/// Default cdecl-compatible variadic entry point matching Game.exe VA 0x452CA0
/// (source-1889, `Decomp/native/narrow_format_variadic.S`).
int narrow_format_variadic(char* destination,
                           std::size_t size,
                           const char* format,
                           ...);

} // namespace rr::recovered::core
