#include "core.hpp"

#include <cstring>

namespace rr::recovered::core {

namespace {

inline std::uint32_t load_le32(const std::uint8_t* ptr) {
    return static_cast<std::uint32_t>(ptr[0]) |
           (static_cast<std::uint32_t>(ptr[1]) << 8u) |
           (static_cast<std::uint32_t>(ptr[2]) << 16u) |
           (static_cast<std::uint32_t>(ptr[3]) << 24u);
}

inline void copy_words_forward(const std::uint8_t* src,
                               std::uint8_t* dst,
                               std::size_t word_count) {
    // Stage each 4-byte word before storing so unaligned pointers and partial
    // forward overlaps match x86 word-move / REP MOVSD semantics without UB.
    for (std::size_t i = 0; i < word_count; ++i) {
        const std::size_t offset = i * 4u;
        const std::uint8_t b0 = src[offset + 0u];
        const std::uint8_t b1 = src[offset + 1u];
        const std::uint8_t b2 = src[offset + 2u];
        const std::uint8_t b3 = src[offset + 3u];
        dst[offset + 0u] = b0;
        dst[offset + 1u] = b1;
        dst[offset + 2u] = b2;
        dst[offset + 3u] = b3;
    }
}

template <typename CodeUnit>
void byte_widen_terminated_impl(CodeUnit* destination,
                                const std::uint8_t* source,
                                std::uint32_t destination_bytes) {
    std::uint32_t remaining = destination_bytes >> 1u;
    if (*source != 0u) {
        do {
            if (remaining <= 1u) {
                break;
            }
            const CodeUnit value = static_cast<CodeUnit>(*source);
            --remaining;
            ++source;
            *destination = value;
            ++destination;
            // Read *source after the store so overlapping source/destination
            // buffers observe the written bytes just like VA 0x425C40.
        } while (*source != 0u);
    }
    *destination = static_cast<CodeUnit>(0u);
}

template <typename CodeUnit>
std::uint32_t utf16_terminated_length_impl(const CodeUnit* text) {
    const CodeUnit* cursor = text;
    while (*cursor != static_cast<CodeUnit>(0u)) {
        ++cursor;
    }
    const std::uint32_t byte_distance = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(cursor) -
        reinterpret_cast<std::uintptr_t>(text));
    return (byte_distance >> 1u) | (byte_distance & 0x80000000u);
}

} // namespace

int byte_range_compare(const void* left, const void* right, std::uint32_t count) {
    const auto* a = static_cast<const std::uint8_t*>(left);
    const auto* b = static_cast<const std::uint8_t*>(right);

    while (count >= 4u) {
        if (load_le32(a) != load_le32(b)) {
            for (std::size_t i = 0; i < 4u; ++i) {
                if (a[i] != b[i]) {
                    return a[i] < b[i] ? -1 : 1;
                }
            }
        }
        a += 4u;
        b += 4u;
        count -= 4u;
    }

    while (count != 0u) {
        if (*a != *b) {
            return *a < *b ? -1 : 1;
        }
        ++a;
        ++b;
        --count;
    }
    return 0;
}

std::uint8_t** byte_range_transform_callback(std::uint8_t** result,
                                             const std::uint8_t* begin,
                                             const std::uint8_t* end,
                                             std::uint8_t* destination,
                                             const ByteTransformHooks& hooks) {
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(end);
    const std::uintptr_t count = (first <= last) ? (last - first) : 0u;

    if (count != 0u && hooks.transform != nullptr) {
        for (std::uintptr_t i = 0; i != count; ++i) {
            const unsigned byte = *begin;
            const int signed_byte =
                (byte < 128u) ? static_cast<int>(byte) : static_cast<int>(byte) - 256;
            const int transformed = hooks.transform(signed_byte, hooks.user_data);
            *destination = static_cast<std::uint8_t>(transformed);
            ++begin;
            ++destination;
        }
    }

    *result = destination;
    return result;
}

void byte_widen_terminated(std::uint16_t* destination,
                           const std::uint8_t* source,
                           std::uint32_t destination_bytes) {
    byte_widen_terminated_impl(destination, source, destination_bytes);
}

void byte_widen_terminated(char16_t* destination,
                           const std::uint8_t* source,
                           std::uint32_t destination_bytes) {
    byte_widen_terminated_impl(destination, source, destination_bytes);
}

std::uint32_t utf16_terminated_length(const std::uint16_t* text) {
    return utf16_terminated_length_impl(text);
}

std::uint32_t utf16_terminated_length(const char16_t* text) {
    return utf16_terminated_length_impl(text);
}

WideStringView wide_string_view_from_terminated(const char16_t* text) {
    WideStringView view{};
    view.data = text;
    view.length = static_cast<std::size_t>(utf16_terminated_length(text));
    return view;
}

Record40* record40_copy_assign(Record40* destination, const Record40* source) {
    const auto* src = reinterpret_cast<const std::uint8_t*>(source);
    auto* dst = reinterpret_cast<std::uint8_t*>(destination);
    copy_words_forward(src, dst, 10u);
    return destination;
}

void* record40_range_copy(const void* first, const void* last, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);

    while (src != end) {
        if (dst != 0u) {
            copy_words_forward(reinterpret_cast<const std::uint8_t*>(src),
                               reinterpret_cast<std::uint8_t*>(dst),
                               10u);
        }
        src += kRecord40Stride;
        dst += kRecord40Stride;
    }
    return reinterpret_cast<void*>(dst);
}

void* copy_record520_range(const void* first, const void* last, void* destination) {
    const auto* src = static_cast<const std::uint8_t*>(first);
    const auto* end = static_cast<const std::uint8_t*>(last);
    auto* dst = static_cast<std::uint8_t*>(destination);

    while (src != end) {
        copy_words_forward(src, dst, 130u);
        src += kRecord520Stride;
        dst += kRecord520Stride;
    }
    return dst;
}

void* construct_record520_range(const void* first, const void* last, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);

    while (src != end) {
        if (dst != 0u) {
            copy_words_forward(reinterpret_cast<const std::uint8_t*>(src),
                               reinterpret_cast<std::uint8_t*>(dst),
                               130u);
        }
        src += kRecord520Stride;
        dst += kRecord520Stride;
    }
    return reinterpret_cast<void*>(dst);
}

void* copy_record513_range(const void* first, const void* last, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);

    while (src != end) {
        if (dst != 0u) {
            const auto* s = reinterpret_cast<const std::uint8_t*>(src);
            auto* d = reinterpret_cast<std::uint8_t*>(dst);
            // Matches original REP MOVSD (128 dwords) followed by MOVSB (1 byte).
            copy_words_forward(s, d, 128u);
            d[512u] = s[512u];
        }
        src += kRecord513Stride;
        dst += kRecord513Stride;
    }
    return reinterpret_cast<void*>(dst);
}

void* copy_record36_range(const void* first, const void* last, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);

    while (src != end) {
        if (dst != 0u) {
            const auto* s = reinterpret_cast<const std::uint8_t*>(src);
            auto* d = reinterpret_cast<std::uint8_t*>(dst);
            // Matches original ordered 16-byte / 16-byte / 4-byte load-before-store
            // sequence so partial forward overlaps behave identically without UB.
            std::uint8_t low[16];
            std::memcpy(low, s, 16u);
            std::memcpy(d, low, 16u);

            std::uint8_t high[16];
            std::memcpy(high, s + 16u, 16u);
            std::memcpy(d + 16u, high, 16u);

            std::uint8_t tail[4];
            std::memcpy(tail, s + 32u, 4u);
            std::memcpy(d + 32u, tail, 4u);
        }
        src += kRecord36Stride;
        dst += kRecord36Stride;
    }
    return reinterpret_cast<void*>(dst);
}

RecordReference32* record32_index_reference(const RecordIndex32& view,
                                            RecordReference32* output,
                                            std::uint32_t index) {
    RecordIndex32Owner* const owner = view.owner;
    const RecordIndex32Metadata* const metadata = view.metadata;
    const std::uint32_t base_index = metadata->base_index;
    std::uint8_t* const records_base = owner->records_base;
    const std::uint32_t byte_offset =
        static_cast<std::uint32_t>(base_index + index) << 5u;
    std::uint8_t* const record = reinterpret_cast<std::uint8_t*>(
        reinterpret_cast<std::uintptr_t>(records_base) + byte_offset);

    // All input reads complete before writing output fields.
    output->table_address = kRecord32ReferenceTableVa;
    output->record = record;
    output->owner = owner;
    return output;
}

Block64* zero_initialize_block64(Block64* block) {
    for (std::size_t i = 0; i < 16u; ++i) {
        block->words[i] = 0u;
    }
    return block;
}

} // namespace rr::recovered::core
