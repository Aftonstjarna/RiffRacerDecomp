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

inline void store_le32(std::uint8_t* ptr, std::uint32_t value) {
    ptr[0] = static_cast<std::uint8_t>(value);
    ptr[1] = static_cast<std::uint8_t>(value >> 8u);
    ptr[2] = static_cast<std::uint8_t>(value >> 16u);
    ptr[3] = static_cast<std::uint8_t>(value >> 24u);
}

inline std::uint32_t arithmetic_shift_right_2_u32(std::uint32_t value) {
    return (value >> 2u) | ((value & 0x80000000u) ? 0xc0000000u : 0u);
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
    const std::uint32_t mixed = rng->state * 39u + 0x27a39e8fu;
    rng->state = (mixed << 13u) | (mixed >> 19u);
    const std::uint32_t width = upper - lower + 1u;
    return lower + ((rng->state & 0x7fffffffu) % width);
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

} // namespace rr::recovered::core
