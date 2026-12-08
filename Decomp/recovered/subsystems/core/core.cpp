#include "core.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

namespace rr::recovered::core {

namespace {

inline std::uint32_t load_le32(const std::uint8_t* ptr) {
    return static_cast<std::uint32_t>(ptr[0]) |
           (static_cast<std::uint32_t>(ptr[1]) << 8u) |
           (static_cast<std::uint32_t>(ptr[2]) << 16u) |
           (static_cast<std::uint32_t>(ptr[3]) << 24u);
}

inline void store_le32(std::uint8_t* ptr, std::uint32_t value) {
    ptr[0] = static_cast<std::uint8_t>(value);
    ptr[1] = static_cast<std::uint8_t>(value >> 8u);
    ptr[2] = static_cast<std::uint8_t>(value >> 16u);
    ptr[3] = static_cast<std::uint8_t>(value >> 24u);
}

inline std::uint32_t advance_random_state(RiffRandom* rng) {
    const std::uint32_t mixed = rng->state * 39u + 0x27a39e8fu;
    rng->state = (mixed << 13u) | (mixed >> 19u);
    return rng->state;
}

inline std::uint32_t arithmetic_shift_right_2_u32(std::uint32_t value) {
    return (value >> 2u) | ((value & 0x80000000u) ? 0xc0000000u : 0u);
}

inline std::uint32_t u16_span_count(const std::uint16_t* first,
                                    const std::uint16_t* last) {
    const std::uint32_t byte_diff = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(last) -
        reinterpret_cast<std::uintptr_t>(first));
    return (byte_diff >> 1u) | (byte_diff & 0x80000000u);
}

inline std::uint32_t u32_span_count(const std::uint32_t* first,
                                    const std::uint32_t* last) {
    const std::uint32_t byte_diff = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(last) -
        reinterpret_cast<std::uintptr_t>(first));
    return arithmetic_shift_right_2_u32(byte_diff);
}

inline void* invoke_u32_memmove(void* dst,
                                const void* src,
                                std::size_t bytes,
                                const U32VectorHooks& hooks) {
    if (hooks.move_bytes != nullptr) {
        return hooks.move_bytes(dst, src, bytes, hooks.user_data);
    }
    if (bytes != 0u) {
        return std::memmove(dst, src, bytes);
    }
    return dst;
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

void* record16_range_copy(const void* begin, const void* end, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);

    while (src != finish) {
        if (dst != 0u) {
            copy_words_forward(reinterpret_cast<const std::uint8_t*>(src),
                               reinterpret_cast<std::uint8_t*>(dst),
                               4u);
        }
        src += kRecord16Stride;
        dst += kRecord16Stride;
    }
    return reinterpret_cast<void*>(dst);
}

FourRecord20* initialize_four_record20(FourRecord20* block) {
    for (std::size_t i = 0; i != 4u; ++i) {
        block->records[i].flag10 = 1u;
        block->records[i].field0c = 0u;
        block->records[i].field04 = 0u;
        block->records[i].field08 = 0u;
    }
    return block;
}

Record52* initialize_record52(Record52* record) {
    record->value00 = -1.0f;
    for (std::size_t i = 0; i < 6u; ++i) {
        record->words04[i] = 0u;
    }
    record->word1c = 0xffffffffu;
    record->word20 = 0u;
    for (std::size_t i = 0; i < 4u; ++i) {
        record->values24[i] = 1.0f;
    }
    return record;
}

Record88* record88_copy_construct(Record88* destination, const Record88* source) {
    const auto* src = reinterpret_cast<const std::uint8_t*>(source);
    auto* dst = reinterpret_cast<std::uint8_t*>(destination);
    copy_words_forward(src, dst, 22u);
    return destination;
}

std::uint32_t u32_vector_growth_capacity(const VectorHeader32& vector,
                                         std::uint32_t requested) {
    const std::uint32_t byte_distance = vector.capacity_end - vector.begin;
    const std::uint32_t capacity = arithmetic_shift_right_2_u32(byte_distance);
    const std::uint32_t half = capacity >> 1u;
    const std::uint32_t grown =
        (kU32VectorMaxSize - half < capacity) ? 0u : (capacity + half);
    return grown < requested ? requested : grown;
}

void fast_vector_ensure_one_spare(VectorHeader32* vector,
                                  std::uint32_t unused_argument,
                                  const FastU32VectorHooks& hooks) {
    (void)unused_argument;

    const std::uint32_t spare =
        arithmetic_shift_right_2_u32(vector->capacity_end - vector->end);
    if (spare >= 1u) {
        return;
    }

    const std::uint32_t size =
        arithmetic_shift_right_2_u32(vector->end - vector->begin);
    if (kU32VectorMaxSize - size < 1u) {
        if (hooks.length_error != nullptr) {
            hooks.length_error(kFastVectorLengthErrorMessage, hooks.user_data);
        }
    }

    const std::uint32_t capacity =
        arithmetic_shift_right_2_u32(vector->capacity_end - vector->begin);
    const std::uint32_t required = size + 1u;
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown =
        (kU32VectorMaxSize - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate != nullptr) {
        hooks.reallocate(vector, grown, hooks.user_data);
    }
}

std::uint32_t fixed_stride_pool_allocate(FixedStridePool* pool,
                                         std::uint32_t requested_size,
                                         std::uint32_t stride,
                                         const FixedStridePoolHooks& hooks) {
    if (requested_size != stride) {
        const std::uint32_t result =
            hooks.operator_new != nullptr
                ? hooks.operator_new(requested_size, hooks.user_data)
                : 0u;
        ++pool->direct_allocations;
        return result;
    }

    ++pool->active_requests;
    pool->last_stride = stride;

    if (pool->free_slots.begin == pool->free_slots.end) {
        if (pool->active_requests != 1u) {
            const std::uint32_t result =
                hooks.operator_new != nullptr
                    ? hooks.operator_new(requested_size, hooks.user_data)
                    : 0u;
            ++pool->direct_allocations;
            --pool->active_requests;
            return result;
        }

        const std::uint32_t base =
            hooks.array_new != nullptr
                ? hooks.array_new(pool->block_count * stride, hooks.user_data)
                : 0u;
        if (hooks.append_slot != nullptr) {
            hooks.append_slot(&pool->blocks, &base, hooks.user_data);
        }

        const std::uint32_t required =
            arithmetic_shift_right_2_u32(pool->free_slots.end - pool->free_slots.begin) +
            pool->block_count;
        const std::uint32_t capacity =
            arithmetic_shift_right_2_u32(pool->free_slots.capacity_end - pool->free_slots.begin);
        if (capacity < required) {
            if (required > kU32VectorMaxSize && hooks.length_error != nullptr) {
                hooks.length_error(kFixedStridePoolLengthErrorMessage, hooks.user_data);
            }
            if (hooks.reallocate_slots != nullptr) {
                hooks.reallocate_slots(&pool->free_slots, required, hooks.user_data);
            }
        }

        std::uint32_t slot = base + (pool->block_count - 1u) * stride;
        if (slot >= base) {
            do {
                if (hooks.append_slot != nullptr) {
                    hooks.append_slot(&pool->free_slots, &slot, hooks.user_data);
                }
                slot -= stride;
            } while (slot >= base);
        }
    }

    const std::uint32_t result =
        hooks.read_u32 != nullptr
            ? hooks.read_u32(pool->free_slots.end - 4u, hooks.user_data)
            : 0u;
    pool->free_slots.end -= 4u;
    return result;
}

AllocatorStatistics* allocator_statistics_snapshot(
    AllocatorStatistics* result,
    const AllocatorSnapshotEnvironment& env) {
    result->traversed_and_initial_bytes = 0u;
    result->unflagged_block_count = 0u;
    result->total_minus_traversed = 0u;
    result->recorded_size = 0u;
    result->total_minus_unflagged = 0u;
    result->unflagged_and_initial_bytes = 0u;

    if (env.enter != nullptr) {
        env.enter(env.lock, env.user_data);
    }

    if (*env.end_marker != 0u) {
        const std::uint32_t start = *env.region_start;
        const std::uint32_t aligned = start + ((0u - start) & 7u);
        std::uint32_t unflagged_bytes = *env.initial_bytes + 0x20u;
        std::uint32_t traversed_bytes = unflagged_bytes;
        std::uint32_t count = 1u;

        if (aligned >= start) {
            const std::uint32_t end = start + *env.region_size;
            std::uint32_t cursor = aligned;
            while (cursor < end && cursor != *env.end_marker) {
                const std::uint32_t header =
                    env.read_u32 != nullptr
                        ? env.read_u32(cursor + 4u, env.user_data)
                        : 7u;
                if (header == 7u) {
                    break;
                }
                const std::uint32_t bytes = header & ~3u;
                traversed_bytes += bytes;
                if ((header & 2u) == 0u) {
                    unflagged_bytes += bytes;
                    ++count;
                }
                cursor += bytes;
                if (cursor < *env.region_start) {
                    break;
                }
            }
        }

        const std::uint32_t total = *env.total_bytes;
        result->traversed_and_initial_bytes = traversed_bytes;
        result->unflagged_block_count = count;
        result->total_minus_traversed = total - traversed_bytes;
        result->recorded_size = *env.recorded_size;
        result->total_minus_unflagged = total - unflagged_bytes;
        result->unflagged_and_initial_bytes = unflagged_bytes;
    }

    if (env.leave != nullptr) {
        env.leave(env.lock, env.user_data);
    }
    return result;
}

ThreePointerRecord* dispose_three_pointer_record(
    ThreePointerRecord* record,
    std::uint32_t unused_argument,
    const ThreePointerDisposeHooks& hooks) {
    (void)unused_argument;

    // Cache array_delete once on entry to preserve the original single load of
    // IAT slot 0x92d4a0, while reading scalar_delete at the final call (0x92d4b0).
    void (*const array_delete)(void*, void*) = hooks.array_delete;

    if (array_delete != nullptr) {
        array_delete(record->owned_18, hooks.user_data);
    }
    record->owned_18 = nullptr;

    if (array_delete != nullptr) {
        array_delete(record->owned_0c, hooks.user_data);
    }
    record->owned_0c = nullptr;

    if (array_delete != nullptr) {
        array_delete(record->owned_00, hooks.user_data);
    }
    record->owned_00 = nullptr;

    if (hooks.scalar_delete != nullptr) {
        hooks.scalar_delete(record, hooks.user_data);
    }
    return record;
}

void recycle_record_pointer_stack(RecordPointerOwner* owner,
                                  RecordPointerStack* stack) {
    --stack->count;
    const std::uint32_t source_index = stack->count;
    const std::uint32_t destination_index = owner->recycle_count;
    const std::uint32_t record = load_le32(
        reinterpret_cast<const std::uint8_t*>(stack) +
        static_cast<std::size_t>(source_index) * 4u);
    store_le32(
        reinterpret_cast<std::uint8_t*>(owner) + 0x158u +
        static_cast<std::size_t>(destination_index) * 4u,
        record);
    // Reload after the store because destination_index == 4 overwrites recycle_count.
    ++owner->recycle_count;
}

std::uint32_t random_range_inclusive(RiffRandom* rng,
                                     std::uint32_t lower,
                                     std::uint32_t upper) {
    const std::uint32_t next_state = advance_random_state(rng);
    const std::uint32_t width = upper - lower + 1u;
    return lower + ((next_state & 0x7fffffffu) % width);
}

bool object_flags_channel_enabled(const ObjectFlags& object,
                                  std::uint32_t channel) {
    if ((object.flags & 7u) != 7u) {
        return false;
    }
    return (object.channel_mask & (std::uint32_t{1u} << (channel & 31u))) != 0u;
}

void arena_build_initial_block(GlobalArenaState* state,
                               const GlobalArenaHooks& hooks) {
    const std::uint32_t base = state->arena_base;
    state->size_a = kGlobalArenaSize;
    state->size_b = kGlobalArenaSize;
    state->raw_base = base;
    state->base_copy = base;
    state->size_c = kGlobalArenaSize;

    for (std::uint32_t i = 0u; i < kGlobalArenaListHeadCount; ++i) {
        const std::uint32_t sentinel = state->list_heads_va + i * 8u;
        state->list_heads[i].bk = sentinel;
        state->list_heads[i].fd = sentinel;
    }

    std::uint32_t pad = base & 7u;
    if (pad != 0u) {
        pad = (0u - pad) & 7u;
    }

    const std::uint32_t aligned = base + pad;
    const std::uint32_t free_size = kGlobalArenaUsableSize - pad;
    state->aligned_base = aligned;
    state->free_size = free_size;

    if (hooks.write_u32 != nullptr) {
        hooks.write_u32(aligned + 4u,
                        free_size | kGlobalArenaInitialHeaderFlag,
                        hooks.user_data);
    }

    state->free_block = aligned;

    if (hooks.write_u32 != nullptr) {
        hooks.write_u32(aligned + free_size + 4u,
                        kGlobalArenaFencepostHeader,
                        hooks.user_data);
    }
}

void arena_initialize_once(GlobalArenaState* state,
                           const GlobalArenaHooks& hooks) {
    if (state->arena_base != 0u) {
        return;
    }

    if (hooks.initialize_critical_section != nullptr) {
        hooks.initialize_critical_section(state->lock_a, hooks.user_data);
        hooks.initialize_critical_section(state->lock_b, hooks.user_data);
    }

    const std::uint32_t allocated =
        hooks.virtual_alloc != nullptr
            ? hooks.virtual_alloc(0u,
                                  kGlobalArenaSize,
                                  kVirtualAllocCommitReserve,
                                  kVirtualAllocPageReadWrite,
                                  hooks.user_data)
            : 0u;
    state->arena_base = allocated;
    state->arena_size = kGlobalArenaSize;

    if (hooks.build_initial_block != nullptr) {
        hooks.build_initial_block(state, hooks);
    } else {
        arena_build_initial_block(state, hooks);
    }
}

void pool32_table_initialize(Pool32Table* table, std::uint32_t unused_argument) {
    (void)unused_argument;

    table->flag = 0u;
    for (std::size_t i = 0u; i < kPool32TableEntryCount; ++i) {
        table->entries[i].words[2] = 0u;
        table->entries[i].words[1] = 0u;
        table->entries[i].words[0] = 0u;
    }
}

void pool32_chain_set_bitmap(const Pool32Node* head,
                             const Pool32BitmapState& state) {
    if (head == nullptr) {
        return;
    }

    const std::uintptr_t base_addr =
        reinterpret_cast<std::uintptr_t>(state.pool_base);
    const Pool32Node* node = head;
    do {
        const std::uintptr_t node_addr = reinterpret_cast<std::uintptr_t>(node);
        const std::uint32_t byte_delta =
            static_cast<std::uint32_t>(node_addr - base_addr);
        const std::uint32_t bit_index = (byte_delta >> 5u) * 2u;
        if (bit_index < state.bit_count && state.bitmap != nullptr) {
            const std::uint32_t word_index = bit_index >> 5u;
            const std::uint32_t bit_offset = bit_index - (word_index << 5u);
            const std::uint32_t mask = std::uint32_t{1u} << bit_offset;
            state.bitmap[word_index] &= ~mask;
            state.bitmap[word_index] |= mask;
        }
        node = node->next;
    } while (node != nullptr);
}

void pool_block_commit(std::uint32_t* offset_slot,
                       StringPoolArena& arena,
                       std::uint8_t* block,
                       const char* source,
                       std::uint32_t aligned_bytes) {
    const std::uint32_t old_header = load_le32(block);
    const bool was_terminal = ((old_header >> 30u) & 1u) != 0u;
    const std::size_t length = std::strlen(source);

    const std::uint32_t old_block_bytes =
        (old_header & kStringPoolForwardSpanMask) << 3u;
    const std::uint32_t prev_span_bits =
        old_header & kStringPoolBackwardSpanMask;
    const std::uint32_t alloc_units =
        (aligned_bytes >> 3u) & kStringPoolForwardSpanMask;
    store_le32(block, kStringPoolAllocatedBit | prev_span_bits | alloc_units);

    std::memcpy(block + 4u, source, length + 1u);
    *offset_slot = static_cast<std::uint32_t>(block - arena.base);

    if (aligned_bytes == old_block_bytes) {
        if (was_terminal) {
            store_le32(block, load_le32(block) | kStringPoolTerminalBit);
        }
        return;
    }

    const std::uint32_t remainder_bytes = old_block_bytes - aligned_bytes;
    std::uint8_t* const remainder_block = block + aligned_bytes;
    std::uint32_t remainder_header =
        ((remainder_bytes >> 3u) & kStringPoolForwardSpanMask) |
        ((aligned_bytes & 0x3fff8u) << 12u);
    store_le32(remainder_block, remainder_header);

    if (was_terminal) {
        remainder_header |= kStringPoolTerminalBit;
        store_le32(remainder_block, remainder_header);
        return;
    }

    std::uint8_t* const next_block = remainder_block + remainder_bytes;
    const std::uint32_t next_header = load_le32(next_block);
    const std::uint32_t updated_next =
        (next_header & ~kStringPoolBackwardSpanMask) |
        ((remainder_bytes << 12u) & kStringPoolBackwardSpanMask);
    store_le32(next_block, updated_next);
}

void pool_string_allocate(std::uint32_t* offset_slot,
                          const char* source,
                          StringPoolArena* arena,
                          const StringPoolHooks& hooks) {
    if (arena->base == nullptr) {
        std::uint8_t* const raw =
            hooks.allocate_arena != nullptr
                ? static_cast<std::uint8_t*>(
                      hooks.allocate_arena(kStringPoolArenaSize, hooks.user_data))
                : nullptr;
        arena->base = raw;
        arena->size = kStringPoolArenaSize;
        if (raw == nullptr) {
            return;
        }
        if (hooks.zero_arena != nullptr) {
            hooks.zero_arena(raw, kStringPoolArenaSize, hooks.user_data);
        } else {
            std::memset(raw, 0, kStringPoolArenaSize);
        }
        store_le32(raw, kStringPoolInitialHeader0);
        store_le32(raw + 8u, kStringPoolInitialHeader8);
    }

    if (source[0] == '\0') {
        *offset_slot = 0u;
        return;
    }

    const std::uint32_t length =
        static_cast<std::uint32_t>(std::strlen(source));
    std::uint32_t aligned_bytes = length + 5u;
    const std::uint32_t rem = aligned_bytes & 7u;
    if (rem != 0u) {
        aligned_bytes += 8u - rem;
    }

    std::uint8_t* cursor = arena->base;
    for (;;) {
        const std::uint32_t header = load_le32(cursor);
        const std::uint32_t block_bytes =
            (header & kStringPoolForwardSpanMask) << 3u;
        if ((header & kStringPoolAllocatedBit) == 0u &&
            block_bytes >= aligned_bytes) {
            if (hooks.commit_block != nullptr) {
                hooks.commit_block(offset_slot,
                                   arena,
                                   cursor,
                                   source,
                                   aligned_bytes,
                                   hooks.user_data);
            } else {
                pool_block_commit(offset_slot,
                                  *arena,
                                  cursor,
                                  source,
                                  aligned_bytes);
            }
            return;
        }
        if ((header & kStringPoolTerminalBit) != 0u) {
            return;
        }
        cursor += block_bytes;
    }
}

void pool_slot_release(std::uint32_t* offset_slot, StringPoolArena& arena) {
    const std::uint32_t offset = *offset_slot;
    if (offset == 0u) {
        return;
    }

    std::uint8_t* block = arena.base + offset;
    std::uint32_t header = load_le32(block) & ~kStringPoolAllocatedBit;
    store_le32(block, header);
    std::uint32_t block_bytes = (header & kStringPoolForwardSpanMask) << 3u;

    const bool check_successor =
        ((header & kStringPoolTerminalBit) == 0u) ||
        (static_cast<std::size_t>(offset) +
             static_cast<std::size_t>(block_bytes) + 4u <=
         arena.size);
    if (check_successor) {
        const std::uint32_t next_header = load_le32(block + block_bytes);
        if ((next_header & kStringPoolAllocatedBit) == 0u) {
            block_bytes += (next_header & kStringPoolForwardSpanMask) << 3u;
            header = (header & ~kStringPoolForwardSpanMask) |
                     ((block_bytes >> 3u) & kStringPoolForwardSpanMask);
            store_le32(block, header);
            if ((next_header & kStringPoolTerminalBit) != 0u) {
                header |= kStringPoolTerminalBit;
                store_le32(block, header);
            }
        }
    }

    const std::uint32_t current_header = load_le32(block);
    const std::uint32_t prev_span_bytes = (current_header >> 12u) & 0x3fff8u;
    const bool is_terminal = ((current_header >> 30u) & 1u) != 0u;
    std::uint8_t* const prev_block = block - prev_span_bytes;
    if (prev_block != arena.base) {
        const std::uint32_t prev_header = load_le32(prev_block);
        if ((prev_header & kStringPoolAllocatedBit) == 0u) {
            block_bytes += (prev_header & kStringPoolForwardSpanMask) << 3u;
            std::uint32_t updated_prev =
                (prev_header & ~kStringPoolForwardSpanMask) |
                ((block_bytes >> 3u) & kStringPoolForwardSpanMask);
            store_le32(prev_block, updated_prev);
            if (is_terminal) {
                updated_prev |= kStringPoolTerminalBit;
                store_le32(prev_block, updated_prev);
            }
            block = prev_block;
        }
    }

    if (!is_terminal) {
        std::uint8_t* const following_block = block + block_bytes;
        const std::uint32_t following_header = load_le32(following_block);
        const std::uint32_t updated_following =
            (following_header & ~kStringPoolBackwardSpanMask) |
            ((block_bytes << 12u) & kStringPoolBackwardSpanMask);
        store_le32(following_block, updated_following);
    }

    *offset_slot = 0u;
}

// Original VA 0x41C560, RVA 0x1C560, Decomp/native/u16_vector_reallocate.S.
bool u16_vector_reallocate(U16Vector& vector,
                           std::uint32_t new_capacity,
                           const U16VectorHooks& hooks) {
    std::uint16_t* replacement = nullptr;
    if (new_capacity != 0u) {
        if (new_capacity > kU16VectorMaxSize) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t byte_size = static_cast<std::size_t>(new_capacity) * 2u;
        void* const raw = hooks.allocate != nullptr
                              ? hooks.allocate(byte_size, hooks.user_data)
                              : ::operator new(byte_size, std::nothrow);
        if (raw == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        replacement = static_cast<std::uint16_t*>(raw);
    }

    const std::size_t copy_bytes = static_cast<std::size_t>(
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(vector.begin)) &
        ~std::uintptr_t{1u});
    if (hooks.move_bytes != nullptr) {
        // The original invokes memmove unconditionally, even for zero bytes.
        (void)hooks.move_bytes(replacement, vector.begin, copy_bytes, hooks.user_data);
    } else if (copy_bytes != 0u) {
        std::memmove(replacement, vector.begin, copy_bytes);
    }

    // Reload begin and end after memmove, matching original VA 0x41C59F..0x41C5AF.
    std::uint16_t* const old_begin = vector.begin;
    const std::uintptr_t preserved_bytes =
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(old_begin)) &
        ~std::uintptr_t{1u};
    if (old_begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint16_t*>(
        base + static_cast<std::uintptr_t>(new_capacity) * 2u);
    vector.end = reinterpret_cast<std::uint16_t*>(base + preserved_bytes);
    return true;
}

// Original VA 0x41C470, RVA 0x1C470, Decomp/native/u16_vector_ensure_spare.S.
bool u16_vector_ensure_spare(U16Vector& vector,
                             std::uint32_t count,
                             const U16VectorHooks& hooks) {
    const std::uint32_t spare = u16_span_count(vector.end, vector.capacity_end);
    if (spare >= count) {
        return true;
    }

    const std::uint32_t size = u16_span_count(vector.begin, vector.end);
    if (kU16VectorMaxSize - size < count) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kVectorTooLongErrorMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t required = static_cast<std::uint32_t>(size + count);
    const std::uint32_t capacity = u16_span_count(vector.begin, vector.capacity_end);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown =
        (kU16VectorMaxSize - half < capacity)
            ? 0u
            : static_cast<std::uint32_t>(capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate_override != nullptr) {
        return hooks.reallocate_override(&vector, grown, hooks.user_data);
    }
    return u16_vector_reallocate(vector, grown, hooks);
}

// Original VA 0x41C290, RVA 0x1C290, Decomp/native/u16_vector_append_one.S.
bool u16_vector_append_one(U16Vector& vector,
                           const std::uint16_t* value,
                           const U16VectorHooks& hooks) {
    const std::uintptr_t val_addr = reinterpret_cast<std::uintptr_t>(value);
    const std::uintptr_t begin_addr = reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t end_addr = reinterpret_cast<std::uintptr_t>(vector.end);
    const bool aliased = (val_addr < end_addr) && (begin_addr <= val_addr);
    const std::uintptr_t alias_offset_bytes =
        (val_addr - begin_addr) & ~std::uintptr_t{1u};

    if (vector.end == vector.capacity_end) {
        const bool ok =
            hooks.ensure_spare_override != nullptr
                ? hooks.ensure_spare_override(&vector, 1u, hooks.user_data)
                : u16_vector_ensure_spare(vector, 1u, hooks);
        if (!ok) {
            return false;
        }
    }

    if (vector.end != nullptr) {
        const std::uint16_t* const src =
            aliased ? reinterpret_cast<const std::uint16_t*>(
                          reinterpret_cast<std::uintptr_t>(vector.begin) +
                          alias_offset_bytes)
                    : value;
        *vector.end = *src;
    }
    // Preserve advancing even a null end pointer without UB pointer arithmetic.
    vector.end = reinterpret_cast<std::uint16_t*>(
        reinterpret_cast<std::uintptr_t>(vector.end) + sizeof(std::uint16_t));
    return true;
}

// Original VA 0x41C300, RVA 0x1C300, Decomp/native/u16_vector_range_insert_41c300.S.
bool u16_vector_resize(U16Vector& vector,
                       std::uint32_t target_size,
                       const std::uint16_t* fill_value,
                       const U16VectorHooks& hooks) {
    const std::uint32_t current_size = u16_span_count(vector.begin, vector.end);
    if (current_size > target_size) {
        const std::ptrdiff_t delta =
            static_cast<std::ptrdiff_t>(static_cast<std::int32_t>(target_size - current_size));
        vector.end = reinterpret_cast<std::uint16_t*>(
            reinterpret_cast<std::uintptr_t>(vector.end) +
            static_cast<std::uintptr_t>(delta) * sizeof(std::uint16_t));
        return true;
    }
    if (current_size == target_size) {
        return true;
    }

    const std::uintptr_t saved_begin_addr =
        reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t val_addr = reinterpret_cast<std::uintptr_t>(fill_value);
    const std::uintptr_t end_addr = reinterpret_cast<std::uintptr_t>(vector.end);
    const bool aliased = (val_addr < end_addr) && (saved_begin_addr <= val_addr);
    const std::uint32_t needed = static_cast<std::uint32_t>(target_size - current_size);

    const bool ok =
        hooks.ensure_spare_override != nullptr
            ? hooks.ensure_spare_override(&vector, needed, hooks.user_data)
            : u16_vector_ensure_spare(vector, needed, hooks);
    if (!ok) {
        return false;
    }

    const std::uint16_t* const fill_ptr =
        aliased ? reinterpret_cast<const std::uint16_t*>(
                      reinterpret_cast<std::uintptr_t>(vector.begin) +
                      ((val_addr - saved_begin_addr) & ~std::uintptr_t{1u}))
                : fill_value;

    std::uint16_t* dst = vector.end;
    const std::uint32_t size_after = u16_span_count(vector.begin, dst);
    std::uint32_t fill_count = static_cast<std::uint32_t>(target_size - size_after);
    while (fill_count != 0u) {
        *dst = *fill_ptr;
        ++dst;
        --fill_count;
    }

    std::uint16_t* const end_before_commit = vector.end;
    const std::uint32_t size_before_commit =
        u16_span_count(vector.begin, end_before_commit);
    const std::uint32_t advance_count =
        static_cast<std::uint32_t>(target_size - size_before_commit);
    vector.end = reinterpret_cast<std::uint16_t*>(
        reinterpret_cast<std::uintptr_t>(end_before_commit) +
        static_cast<std::uintptr_t>(advance_count) * sizeof(std::uint16_t));
    return true;
}

// Original VA 0x426880, RVA 0x26880, Decomp/native/u32_allocate.S.
std::uint32_t* u32_allocate(std::uint32_t count, const U32VectorHooks& hooks) {
    if (count == 0u) {
        return nullptr;
    }
    if (count > kU32VectorMaxSize) {
        if (hooks.on_bad_alloc != nullptr) {
            hooks.on_bad_alloc(hooks.user_data);
        }
        return nullptr;
    }
    const std::size_t byte_size = static_cast<std::size_t>(count) * 4u;
    void* const raw = hooks.allocate != nullptr
                          ? hooks.allocate(byte_size, hooks.user_data)
                          : ::operator new(byte_size, std::nothrow);
    if (raw == nullptr) {
        if (hooks.on_bad_alloc != nullptr) {
            hooks.on_bad_alloc(hooks.user_data);
        }
        return nullptr;
    }
    return static_cast<std::uint32_t*>(raw);
}

// Original VA 0x426800, RVA 0x26800, Decomp/native/u32_vector_reallocate.S.
bool u32_vector_reallocate(U32Vector& vector,
                           std::uint32_t new_capacity,
                           const U32VectorHooks& hooks) {
    std::uint32_t* replacement = nullptr;
    if (new_capacity != 0u) {
        if (new_capacity > kU32VectorMaxSize) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t byte_size = static_cast<std::size_t>(new_capacity) * 4u;
        void* const raw = hooks.allocate != nullptr
                              ? hooks.allocate(byte_size, hooks.user_data)
                              : ::operator new(byte_size, std::nothrow);
        if (raw == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        replacement = static_cast<std::uint32_t*>(raw);
    }

    const std::size_t copy_bytes = static_cast<std::size_t>(
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(vector.begin)) &
        ~std::uintptr_t{3u});
    (void)invoke_u32_memmove(replacement, vector.begin, copy_bytes, hooks);

    // Reload begin and end after memmove, matching original VA 0x426846..0x426856.
    std::uint32_t* const old_begin = vector.begin;
    const std::uintptr_t preserved_bytes =
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(old_begin)) &
        ~std::uintptr_t{3u};
    if (old_begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint32_t*>(
        base + static_cast<std::uintptr_t>(new_capacity) * 4u);
    vector.end = reinterpret_cast<std::uint32_t*>(base + preserved_bytes);
    return true;
}

// Original VA 0x43E630, RVA 0x3E630, Decomp/native/u32_vector_initialize_capacity.S.
bool u32_vector_initialize_capacity(U32Vector& vector,
                                    std::uint32_t count,
                                    const U32VectorHooks& hooks) {
    vector.begin = nullptr;
    vector.end = nullptr;
    vector.capacity_end = nullptr;
    if (count == 0u) {
        return false;
    }
    if (count > kU32VectorMaxSize) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kVectorTooLongErrorMessage, hooks.user_data);
        }
        return false;
    }

    const std::size_t byte_size = static_cast<std::size_t>(count) * 4u;
    void* const raw = hooks.allocate != nullptr
                          ? hooks.allocate(byte_size, hooks.user_data)
                          : ::operator new(byte_size, std::nothrow);
    if (raw == nullptr) {
        if (hooks.on_bad_alloc != nullptr) {
            hooks.on_bad_alloc(hooks.user_data);
        }
        return false;
    }

    auto* const ptr = static_cast<std::uint32_t*>(raw);
    vector.begin = ptr;
    vector.end = ptr;
    vector.capacity_end = reinterpret_cast<std::uint32_t*>(
        reinterpret_cast<std::uintptr_t>(ptr) + byte_size);
    return true;
}

// Original VA 0x43E770, RVA 0x3E770, Decomp/native/u32_range_memmove_end.S.
std::uint32_t* u32_range_memmove_end(const std::uint32_t* first,
                                     const std::uint32_t* last,
                                     std::uint32_t* destination,
                                     const U32VectorHooks& hooks) {
    const std::size_t byte_count = static_cast<std::size_t>(
        (reinterpret_cast<std::uintptr_t>(last) -
         reinterpret_cast<std::uintptr_t>(first)) &
        ~std::uintptr_t{3u});
    void* const moved_base = invoke_u32_memmove(destination, first, byte_count, hooks);
    return reinterpret_cast<std::uint32_t*>(
        reinterpret_cast<std::uintptr_t>(moved_base) + byte_count);
}

// Original VA 0x43E240, RVA 0x3E240, Decomp/native/u32_vector_copy_assign.S.
U32Vector* u32_vector_copy_assign(U32Vector* destination,
                                  const U32Vector* source,
                                  const U32VectorHooks& hooks) {
    if (destination == source) {
        return destination;
    }

    const std::uint32_t* const src_begin = source->begin;
    const std::uint32_t* const src_end = source->end;
    if (src_begin == src_end) {
        destination->end = destination->begin;
        return destination;
    }

    const std::uint32_t src_count = u32_span_count(src_begin, src_end);
    const std::uint32_t dst_count = u32_span_count(destination->begin, destination->end);
    if (src_count <= dst_count) {
        const std::size_t copy_bytes = static_cast<std::size_t>(
            (reinterpret_cast<std::uintptr_t>(src_end) -
             reinterpret_cast<std::uintptr_t>(src_begin)) &
            ~std::uintptr_t{3u});
        (void)invoke_u32_memmove(destination->begin, src_begin, copy_bytes, hooks);
        const std::uint32_t refreshed_src_count =
            u32_span_count(source->begin, source->end);
        destination->end = reinterpret_cast<std::uint32_t*>(
            reinterpret_cast<std::uintptr_t>(destination->begin) +
            static_cast<std::uintptr_t>(refreshed_src_count) * 4u);
        return destination;
    }

    const std::uint32_t dst_capacity =
        u32_span_count(destination->begin, destination->capacity_end);
    if (src_count <= dst_capacity) {
        const auto* const mid = reinterpret_cast<const std::uint32_t*>(
            reinterpret_cast<std::uintptr_t>(src_begin) +
            static_cast<std::uintptr_t>(dst_count) * 4u);
        const std::size_t head_bytes = static_cast<std::size_t>(
            (reinterpret_cast<std::uintptr_t>(mid) -
             reinterpret_cast<std::uintptr_t>(src_begin)) &
            ~std::uintptr_t{3u});
        (void)invoke_u32_memmove(destination->begin, src_begin, head_bytes, hooks);

        const std::size_t tail_bytes = static_cast<std::size_t>(
            (reinterpret_cast<std::uintptr_t>(source->end) -
             reinterpret_cast<std::uintptr_t>(mid)) &
            ~std::uintptr_t{3u});
        void* const tail_base =
            invoke_u32_memmove(destination->end, mid, tail_bytes, hooks);
        destination->end = reinterpret_cast<std::uint32_t*>(
            reinterpret_cast<std::uintptr_t>(tail_base) + tail_bytes);
        return destination;
    }

    if (destination->begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(destination->begin, hooks.user_data);
        } else {
            ::operator delete(destination->begin);
        }
    }

    const std::uint32_t alloc_count = u32_span_count(source->begin, source->end);
    const bool allocated =
        hooks.initialize_capacity_override != nullptr
            ? hooks.initialize_capacity_override(destination, alloc_count, hooks.user_data)
            : u32_vector_initialize_capacity(*destination, alloc_count, hooks);
    if (allocated) {
        destination->end =
            hooks.copy_elements_override != nullptr
                ? hooks.copy_elements_override(
                      source->begin, source->end, destination->begin, hooks.user_data)
                : u32_range_memmove_end(
                      source->begin, source->end, destination->begin, hooks);
    }
    return destination;
}

// Original VA 0x43E850, RVA 0x3E850, Decomp/native/u32_vector_cleanup_element.S.
void u32_vector_cleanup_element(U32Vector* vector, const U32VectorHooks& hooks) {
    if (vector->begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(vector->begin, hooks.user_data);
        } else {
            ::operator delete(vector->begin);
        }
        vector->begin = nullptr;
        vector->end = nullptr;
        vector->capacity_end = nullptr;
    }
}

// Original VA 0x43E800, RVA 0x3E800, Decomp/native/u32_vector_range_cleanup.S.
void u32_vector_range_cleanup(U32Vector* first,
                              U32Vector* last,
                              const U32VectorHooks& hooks,
                              std::uint32_t unused_arg2,
                              std::uint32_t unused_arg3) {
    (void)unused_arg2;
    (void)unused_arg3;
    for (U32Vector* cursor = first; cursor != last; ++cursor) {
        if (cursor->begin != nullptr) {
            if (hooks.deallocate != nullptr) {
                hooks.deallocate(cursor->begin, hooks.user_data);
            } else {
                ::operator delete(cursor->begin);
            }
            cursor->begin = nullptr;
            cursor->end = nullptr;
            cursor->capacity_end = nullptr;
        }
    }
}

// Original VA 0x5A9680, RVA 0x1A9680, source-1056, record6_capacity_growth.S.
std::uint32_t record6_capacity_growth(const VectorHeader32& vector,
                                      std::uint32_t requested) {
    const std::uint32_t difference = vector.capacity_end - vector.begin;
    const std::uint32_t capacity =
        (difference & 0x80000000u) != 0u
            ? static_cast<std::uint32_t>(0u - ((0u - difference) / 6u))
            : difference / 6u;
    const std::uint32_t half = capacity >> 1u;
    const std::uint32_t grown =
        (kRecord6VectorMaxSize - half < capacity)
            ? 0u
            : static_cast<std::uint32_t>(capacity + half);
    return grown < requested ? requested : grown;
}

// Original VA 0x53C7C0, RVA 0x13C7C0, source-764.
bool pointer_range_has_state_six_or_seven(std::uint32_t unused_argument,
                                          std::int32_t index,
                                          const VectorHeader32& range,
                                          const PointerRangeStateHooks& hooks) {
    (void)unused_argument;
    const std::uint32_t distance = range.end - range.begin;
    if ((distance & 0x80000000u) != 0u || distance < 4u ||
        hooks.read_u32 == nullptr) {
        return false;
    }
    const std::uint32_t count = distance >> 2u;
    const std::uint32_t offset =
        static_cast<std::uint32_t>(index) * kPointerRangeStateStride +
        kPointerRangeStateOffset;
    std::uint32_t cursor = range.begin;
    for (std::uint32_t i = 0u; i < count; ++i, cursor += 4u) {
        const std::uint32_t object = hooks.read_u32(cursor, hooks.user_data);
        const std::uint32_t state = hooks.read_u32(
            static_cast<std::uint32_t>(object + offset), hooks.user_data);
        if (state == 6u || state == 7u) {
            return true;
        }
    }
    return false;
}

// Native-pointer convenience overload for VA 0x53C7C0, source-764.
bool pointer_range_has_state_six_or_seven(std::uint32_t unused_argument,
                                          std::int32_t index,
                                          const std::uint8_t* const* begin,
                                          const std::uint8_t* const* end) {
    (void)unused_argument;
    if (begin == nullptr || end == nullptr || end <= begin) {
        return false;
    }
    const std::ptrdiff_t count = end - begin;
    const std::ptrdiff_t offset = static_cast<std::ptrdiff_t>(
        static_cast<std::int32_t>(
            static_cast<std::uint32_t>(index) * kPointerRangeStateStride +
            kPointerRangeStateOffset));
    for (std::ptrdiff_t i = 0; i < count; ++i) {
        const std::uint8_t* const object = begin[i];
        const std::uint32_t state = load_le32(object + offset);
        if (state == 6u || state == 7u) {
            return true;
        }
    }
    return false;
}

// Original VA 0x5CC7A0, RVA 0x1CC7A0, source-713.
void stream_append_u16_be(BigEndianByteStream* stream, std::uint32_t value) {
    stream->buffer[stream->cursor] =
        static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    ++stream->cursor;
    // Reload both fields after the first write because buffer may alias stream.
    stream->buffer[stream->cursor] = static_cast<std::uint8_t>(value & 0xffu);
    ++stream->cursor;
}

// Original VA 0x429850, RVA 0x29850, Decomp/native/record40_vector_reallocate.S.
bool record40_vector_reallocate(Record40Vector& vector,
                                std::uint32_t new_capacity,
                                const Record40VectorHooks& hooks) {
    Record40* replacement = nullptr;
    if (new_capacity != 0u) {
        if (new_capacity > kRecord40VectorMaxSize) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t byte_size =
            static_cast<std::size_t>(new_capacity) * kRecord40Stride;
        void* const raw = hooks.allocate != nullptr
                              ? hooks.allocate(byte_size, hooks.user_data)
                              : ::operator new(byte_size, std::nothrow);
        if (raw == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        replacement = static_cast<Record40*>(raw);
    }

    if (hooks.copy_range_override != nullptr) {
        (void)hooks.copy_range_override(
            vector.begin, vector.end, replacement, hooks.user_data);
    } else {
        (void)record40_range_copy(vector.begin, vector.end, replacement);
    }

    // Reload begin and end after range copy, matching original VA 0x4298A0..0x4298C2.
    Record40* const old_begin = vector.begin;
    const std::ptrdiff_t byte_diff =
        reinterpret_cast<const std::uint8_t*>(vector.end) -
        reinterpret_cast<const std::uint8_t*>(old_begin);
    const std::ptrdiff_t element_count =
        byte_diff / static_cast<std::ptrdiff_t>(kRecord40Stride);

    if (old_begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<Record40*>(
        base + static_cast<std::uintptr_t>(new_capacity) * kRecord40Stride);
    vector.end = reinterpret_cast<Record40*>(
        base + static_cast<std::uintptr_t>(element_count) * kRecord40Stride);
    return true;
}

// Original VA 0x426EE0, RVA 0x26EE0, Decomp/native/record56_float44_less.S.
bool record56_float44_less(const Record56* lhs, const Record56* rhs) {
    return rhs->key44 > lhs->key44;
}

// Original VA 0x490E50, RVA 0x90E50, Decomp/native/nested_primary_record_count.S.
std::uint32_t nested_primary_record_count(const NestedRecordOwner& owner) {
    if (owner.primary_descriptor == nullptr) {
        return 0u;
    }
    return owner.primary_descriptor->count08;
}

// Original VA 0x490E60, RVA 0x90E60, Decomp/native/nested_record_count.S.
std::uint32_t nested_record_count(const NestedRecordOwner& owner) {
    if (owner.record_descriptor == nullptr) {
        return 0u;
    }
    return owner.record_descriptor->count14;
}

// Original VA 0x512C80, RVA 0x112C80, Decomp/native/nested_resource44_count.S.
std::uint32_t nested_resource44_count(const NestedRecordOwner& owner) {
    if (owner.record_descriptor == nullptr) {
        return 0u;
    }
    return owner.record_descriptor->count1c;
}

// Original VA 0x499E40, RVA 0x99E40, Decomp/native/handle_record_flag10_present.S.
bool handle_record_flag10_present(const RecordFlag10Handle& handle) {
    return handle.record != nullptr && handle.record->flag10 != 0u;
}

// Original VA 0x438530, RVA 0x38530, Decomp/native/object_field78_present.S.
bool object_field78_present(const ObjectField78& object) {
    return object.field78 != 0u;
}

// Original VA 0x478810, RVA 0x78810, Decomp/native/random_sign_float.S.
float random_sign_float(RiffRandom* rng) {
    const std::uint32_t next_state = advance_random_state(rng);
    return (next_state & 0x8000u) != 0u ? -1.0f : 1.0f;
}

// Original VA 0x426CF0, RVA 0x26CF0, Decomp/native/abs_float.S.
float abs_float(float value) {
    double widened = static_cast<double>(value);
    std::uint64_t bits = 0u;
    std::memcpy(&bits, &widened, sizeof(bits));
    bits &= 0x7fffffffffffffffULL;
    std::memcpy(&widened, &bits, sizeof(widened));
    return static_cast<float>(widened);
}

// Original VA 0x41F4A0, RVA 0x1F4A0, source-1873,
// Decomp/native/float_cos_precise_bridge.S.
float float_cos_precise_bridge(float angle, const FloatUnaryMathHooks& hooks) {
    const double widened = static_cast<double>(angle);
    const double result = hooks.invoke != nullptr
                              ? hooks.invoke(widened, hooks.user_data)
                              : std::cos(widened);
    return static_cast<float>(result);
}

// Original VA 0x41F4D0, RVA 0x1F4D0, source-1874,
// Decomp/native/float_sin_precise_bridge.S.
float float_sin_precise_bridge(float value, const FloatUnaryMathHooks& hooks) {
    const double widened = static_cast<double>(value);
    const double result = hooks.invoke != nullptr
                              ? hooks.invoke(widened, hooks.user_data)
                              : std::sin(widened);
    return static_cast<float>(result);
}

// Original VA 0x4F2590, RVA 0xF2590, source-1876,
// Decomp/native/float_pow_precise_bridge.S.
float float_pow_precise_bridge(float base,
                               float exponent,
                               const FloatBinaryMathHooks& hooks) {
    const double widened_base = static_cast<double>(base);
    const double widened_exponent = static_cast<double>(exponent);
    const double result =
        hooks.invoke != nullptr
            ? hooks.invoke(widened_base, widened_exponent, hooks.user_data)
            : std::pow(widened_base, widened_exponent);
    return static_cast<float>(result);
}

// Original VA 0x426D60, RVA 0x26D60, Decomp/native/sqrt_float_bridge.S.
float sqrt_float_bridge(float value, const FloatUnaryMathHooks& hooks) {
    const double widened = static_cast<double>(value);
    const double result = hooks.invoke != nullptr
                              ? hooks.invoke(widened, hooks.user_data)
                              : std::sqrt(widened);
    return static_cast<float>(result);
}

// Original VA 0x4787B0, RVA 0x787B0, Decomp/native/random_unit_float.S.
float random_unit_float(RiffRandom* rng) {
    const std::uint32_t next_state = advance_random_state(rng);
    const std::uint32_t low16 = next_state & 0xffffu;
    // low16 is always in 0..65535 (bit 31 is 0), so the 0xA071B0 correction
    // adds +0.0 before narrowing to binary32 and dividing by 65535.0f (0xA0684C).
    const double as_double = static_cast<double>(static_cast<std::int32_t>(low16)) + 0.0;
    const float fraction = static_cast<float>(as_double) / kRandomFloatDenominator;
    return fraction + kRandomFloatOffset;
}

// Original VA 0x478890, RVA 0x78890, Decomp/native/random_range_float.S.
float random_range_float(RiffRandom* rng, float lower, float upper) {
    const std::uint32_t next_state = advance_random_state(rng);
    const std::uint32_t low16 = next_state & 0xffffu;
    const double as_double = static_cast<double>(static_cast<std::int32_t>(low16)) + 0.0;
    const float fraction = static_cast<float>(as_double) / kRandomFloatDenominator;
    const float span = upper - lower;
    return fraction * span + lower;
}

// Original VA 0x413F10, RVA 0x13F10, Decomp/native/shared_noop_ret.S.
void shared_noop_ret() {}

// Original VA 0x4141C0, RVA 0x141C0, Decomp/native/shared_noop_pop4.S.
void shared_noop_pop4(std::uint32_t unused_argument) {
    (void)unused_argument;
}

// Original VA 0x4142F0, RVA 0x142F0, Decomp/native/shared_zero_return.S.
std::uint32_t shared_zero_return() {
    return 0u;
}

// Original VA 0x4167E0, RVA 0x167E0, Decomp/native/shared_return_ecx.S.
void* shared_return_ecx(void* self) {
    return self;
}

const void* shared_return_ecx(const void* self) {
    return self;
}

// Original VA 0x452CA0, RVA 0x52CA0, source-1889, Decomp/native/narrow_format_variadic.S.
int narrow_format_vlist(char* destination,
                        std::size_t size,
                        const char* format,
                        std::va_list arguments,
                        const NarrowFormatHooks& hooks) {
    int result = -1;
    if (size != 0u) {
        std::va_list write_args;
        va_copy(write_args, arguments);
        if (hooks.vsnprintf_s != nullptr) {
            result = hooks.vsnprintf_s(destination,
                                       size,
                                       static_cast<std::size_t>(-1),
                                       format,
                                       write_args,
                                       hooks.user_data);
        } else if (destination != nullptr) {
            const int written = std::vsnprintf(destination, size, format, write_args);
            if (written >= 0 && static_cast<std::size_t>(written) < size) {
                result = written;
            } else {
                result = -1;
            }
        }
        va_end(write_args);
    }
    if (result == -1) {
        std::va_list length_args;
        va_copy(length_args, arguments);
        if (hooks.vscprintf != nullptr) {
            result = hooks.vscprintf(format, length_args, hooks.user_data);
        } else {
            result = std::vsnprintf(nullptr, 0u, format, length_args);
        }
        va_end(length_args);
    }
    return result;
}

int narrow_format_variadic_with_hooks(const NarrowFormatHooks& hooks,
                                      char* destination,
                                      std::size_t size,
                                      const char* format,
                                      ...) {
    std::va_list arguments;
    va_start(arguments, format);
    const int result = narrow_format_vlist(destination, size, format, arguments, hooks);
    va_end(arguments);
    return result;
}

int narrow_format_variadic(char* destination,
                           std::size_t size,
                           const char* format,
                           ...) {
    std::va_list arguments;
    va_start(arguments, format);
    const int result = narrow_format_vlist(destination, size, format, arguments, {});
    va_end(arguments);
    return result;
}

} // namespace rr::recovered::core
