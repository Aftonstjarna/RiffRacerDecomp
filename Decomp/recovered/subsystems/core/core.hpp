#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer first-party low-level
// byte/UTF-16 buffer utilities and fixed-stride opaque record copy, assign,
// index-reference, and initialization routines:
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
//   - byte-range-transform-callback   (VA 0x5C2740, RVA 0x1C2740, source-510)
//
// Completes the byte-*, utf16-*, record40-*, record520-*, record513-*,
// record36-*, record32-*, and block64-* batch clusters.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::core {

inline constexpr std::uint32_t kRecord32ReferenceTableVa = 0x00ba2150u;
inline constexpr std::size_t kRecord32Stride = 32u;
inline constexpr std::size_t kRecord36Stride = 36u;
inline constexpr std::size_t kRecord40Stride = 40u;
inline constexpr std::size_t kBlock64Size = 64u;
inline constexpr std::size_t kRecord513Stride = 513u;
inline constexpr std::size_t kRecord520Stride = 520u;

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

} // namespace rr::recovered::core
