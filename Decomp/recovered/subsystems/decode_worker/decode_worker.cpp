#include "decode_worker.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace rr::recovered::decode_worker {
namespace {

std::int32_t signed_word(std::uint32_t bits) {
    if (bits <= 0x7fffffffu) {
        return static_cast<std::int32_t>(bits);
    }
    return -1 - static_cast<std::int32_t>(~bits);
}

std::int32_t add32(std::int32_t a, std::int32_t b) {
    return signed_word(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

std::int32_t sub32(std::int32_t a, std::int32_t b) {
    return signed_word(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
}

StreamReadFn resolve_stream_read(const AudioDecoder* decoder,
                                 const AudioStreamReadHooks& hooks) {
    if (hooks.resolve_read != nullptr) {
        return hooks.resolve_read(decoder->backend_table_address, hooks.user_data);
    }
    return hooks.read;
}

StereoChannelCallbackFn resolve_stereo_callback(const AudioDecoder* decoder,
                                                const AudioStereoBridgeHooks& hooks) {
    if (hooks.resolve_callback != nullptr) {
        return hooks.resolve_callback(decoder->stereo_callback_address, hooks.user_data);
    }
    return hooks.callback;
}

void* alloc_cache_block(std::size_t bytes, const AudioBufferCacheHooks& hooks) {
    if (hooks.allocate_block != nullptr) {
        return hooks.allocate_block(bytes, hooks.user_data);
    }
    return std::malloc(bytes);
}

void free_cache_block(void* block, const AudioBufferCacheHooks& hooks) {
    if (hooks.free_block != nullptr) {
        hooks.free_block(block, hooks.user_data);
        return;
    }
    std::free(block);
}

void write_u32_le(std::uint8_t* dst, std::uint32_t value) {
    dst[0] = static_cast<std::uint8_t>(value & 0xffu);
    dst[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    dst[2] = static_cast<std::uint8_t>((value >> 16u) & 0xffu);
    dst[3] = static_cast<std::uint8_t>((value >> 24u) & 0xffu);
}

std::uint32_t read_u32_le(const std::uint8_t* src) {
    return static_cast<std::uint32_t>(src[0]) |
           (static_cast<std::uint32_t>(src[1]) << 8u) |
           (static_cast<std::uint32_t>(src[2]) << 16u) |
           (static_cast<std::uint32_t>(src[3]) << 24u);
}

void write_f64(std::uint8_t* dst, double value) {
    std::memcpy(dst, &value, sizeof(value));
}

double read_f64(const std::uint8_t* src) {
    double value = 0.0;
    std::memcpy(&value, src, sizeof(value));
    return value;
}

double toggle_f64_sign_bit(double value) {
    std::uint64_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    bits ^= 0x8000000000000000ull;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::size_t saturating_mul4_u32(std::uint32_t count) {
    if (count > 0x3fffffffu) {
        return 0xffffffffu;
    }
    return static_cast<std::size_t>(count) * 4u;
}

char* copy_cstr_bounded(char* dst, const char* src, std::size_t max_bytes) {
    std::size_t i = 0u;
    for (; i < max_bytes && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
    for (; i < max_bytes; ++i) {
        dst[i] = '\0';
    }
    return dst;
}

constexpr std::int32_t kDefaultSampleRates[kAudioSampleRateCount] = {
    8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000,
};

constexpr std::uint32_t kDefaultEncodingTable[kAudioEncodingCount] = {
    0x00d0u, 0x0001u, 0x0080u, 0x0020u, 0x0010u, 0x0040u,
    0x0008u, 0x0004u, 0x0002u, 0x0200u, 0x0400u, 0x0100u,
};

struct RequestResourceGuard {
    DecodeRequestResource** slot = nullptr;
    void (*destroy_resource)(DecodeRequestResource* resource,
                             std::uint32_t delete_flag,
                             void* user_data) = nullptr;
    void* user_data = nullptr;

    void release() noexcept {
        if (slot == nullptr || *slot == nullptr) {
            return;
        }
        DecodeRequestResource* const res = *slot;
        res->ref_count -= 1u;
        if (res->ref_count == 0u && destroy_resource != nullptr) {
            destroy_resource(res, 1u, user_data);
        }
        *slot = nullptr;
    }

    ~RequestResourceGuard() noexcept {
        release();
    }
};

void* alloc_audio_block(std::size_t bytes, const AudioAllocatorHooks& hooks) {
    if (hooks.allocate_block != nullptr) {
        return hooks.allocate_block(bytes, hooks.user_data);
    }
    return std::malloc(bytes);
}

void* realloc_audio_block(void* block, std::size_t bytes, const AudioAllocatorHooks& hooks) {
    if (hooks.reallocate_block != nullptr) {
        return hooks.reallocate_block(block, bytes, hooks.user_data);
    }
    return std::realloc(block, bytes);
}

void free_audio_block(void* block, const AudioAllocatorHooks& hooks) {
    if (hooks.free_block != nullptr) {
        hooks.free_block(block, hooks.user_data);
        return;
    }
    std::free(block);
}

} // namespace

DecodeWorkerThread* scalar_deleting_destructor(DecodeWorkerThread* worker,
                                               std::uint32_t flags,
                                               const WorkerThreadHooks& hooks) {
    if (hooks.cleanup != nullptr) {
        hooks.cleanup(worker, hooks.user_data);
    }
    if ((flags & 1u) != 0u && hooks.delete_object != nullptr) {
        hooks.delete_object(worker, hooks.user_data);
    }
    return worker;
}

DecodeWorkerThread* construct_decode_worker(DecodeWorkerThread* worker,
                                            const WorkerConstructHooks& hooks) {
    if (worker == nullptr) {
        return nullptr;
    }

    worker->thread_id = 0u;
    worker->priority = 1u;
    worker->thread_handle = 0u;
    worker->vtable_address = kDecodeWorkerActiveVtable;
    worker->unknown_10 = 0u;
    worker->stop = 0u;
    worker->text.capacity = 15u;
    worker->text.length = 0u;
    worker->text.buffer[0] = 0u;
    worker->unknown_38 = 0u;
    worker->unknown_3c = 0u;
    worker->unknown_40 = 0u;
    worker->unknown_44 = 0u;
    worker->unknown_48 = 0u;
    worker->unknown_4c[0] = 0u;
    worker->unknown_4c[0x100] = 0u;

    worker->request_event =
        hooks.create_event != nullptr
            ? hooks.create_event(nullptr, 0, 0, nullptr, hooks.user_data)
            : 0u;
    worker->idle_event =
        hooks.create_event != nullptr
            ? hooks.create_event(nullptr, 1, 1, nullptr, hooks.user_data)
            : 0u;
    worker->thread_handle =
        hooks.begin_thread != nullptr
            ? hooks.begin_thread(nullptr,
                                 0u,
                                 kDecodeWorkerEntryAddress,
                                 worker,
                                 0u,
                                 &worker->thread_id,
                                 hooks.user_data)
            : 0u;

    // Preserve the original -1 check, including priority calls for NULL handles.
    if (worker->thread_handle != 0xffffffffu) {
        int os_priority = 0;
        if (worker->priority == 0u) {
            os_priority = -1;
        } else if (worker->priority == 2u) {
            os_priority = 1;
        }
        if (hooks.set_thread_priority != nullptr) {
            hooks.set_thread_priority(worker->thread_handle, os_priority, hooks.user_data);
        }
    }
    return worker;
}

void cleanup_decode_worker(DecodeWorkerThread* worker,
                           const WorkerCleanupHooks& hooks) {
    if (worker == nullptr) {
        return;
    }

    worker->vtable_address = kDecodeWorkerActiveVtable;
    if (hooks.wait_for_object != nullptr) {
        hooks.wait_for_object(worker->idle_event, 0xffffffffu, hooks.user_data);
    }
    worker->stop = 1u;
    if (hooks.reset_event != nullptr) {
        hooks.reset_event(worker->idle_event, hooks.user_data);
    }
    if (hooks.set_event != nullptr) {
        hooks.set_event(worker->request_event, hooks.user_data);
    }
    if (hooks.wait_for_object != nullptr) {
        hooks.wait_for_object(worker->thread_handle, 0xffffffffu, hooks.user_data);
    }

    if (worker->text.capacity >= 16u && hooks.delete_text_buffer != nullptr) {
        std::uint32_t heap_address = 0u;
        std::memcpy(&heap_address, worker->text.buffer, sizeof(heap_address));
        hooks.delete_text_buffer(
            reinterpret_cast<void*>(static_cast<std::uintptr_t>(heap_address)),
            hooks.user_data);
    }
    worker->text.capacity = 15u;
    worker->text.length = 0u;
    worker->text.buffer[0] = 0u;
    worker->vtable_address = kDecodeWorkerBaseVtable;
    if (hooks.close_handle != nullptr) {
        hooks.close_handle(worker->thread_handle, hooks.user_data);
    }
}

AudioDecoder* create_audio_decoder(void* context,
                                   std::uint32_t ready_flag,
                                   const DecoderFactoryHooks& hooks) {
    if (ready_flag == 0u || hooks.allocate == nullptr) {
        return nullptr;
    }

    AudioDecoder* const decoder = hooks.allocate(sizeof(AudioDecoder), hooks.user_data);
    if (decoder == nullptr) {
        return nullptr;
    }

    if (hooks.construct != nullptr) {
        hooks.construct(decoder, context, hooks.user_data);
    }

    const int init_result = hooks.initialize != nullptr ? hooks.initialize(decoder, hooks.user_data) : 0;
    if (init_result == 1) {
        decoder->created = kDecodeWorkerCreatedFlag;
        return decoder;
    }

    if (hooks.destroy != nullptr) {
        hooks.destroy(decoder, hooks.user_data);
    }
    if (hooks.deallocate != nullptr) {
        hooks.deallocate(decoder, hooks.user_data);
    }
    return nullptr;
}

int reset_format_state(AudioDecoder* decoder, const DecoderResetHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }

    const std::uint8_t quiet_flags = static_cast<std::uint8_t>(decoder->format_state.flags & 0xffu);
    if ((quiet_flags & 0x20u) == 0u && decoder->format_state.format_id >= 3 &&
        hooks.report_note != nullptr) {
        hooks.report_note(kDisablingFormatsNote, hooks.user_data);
    }

    if (hooks.clear_table != nullptr) {
        hooks.clear_table(decoder->format_state.format_table,
                          0,
                          sizeof(decoder->format_state.format_table),
                          hooks.user_data);
    } else {
        std::memset(decoder->format_state.format_table,
                    0,
                    sizeof(decoder->format_state.format_table));
    }
    return 0;
}

std::int32_t get_name_buffers(AudioDecoder* decoder,
                              void** primary,
                              void** metadata_out,
                              const NameBufferHooks& hooks) {
    if (primary != nullptr) {
        *primary = nullptr;
    }
    if (metadata_out != nullptr) {
        *metadata_out = nullptr;
    }
    if (decoder == nullptr) {
        return -1;
    }

    if ((decoder->metadata_state & 0x00000003u) == 0u) {
        return 0;
    }

    if (hooks.decode_metadata_names != nullptr) {
        hooks.decode_metadata_names(decoder, hooks.user_data);
    }

    if (primary != nullptr && (decoder->stream_flags & 0x00000002u) != 0u) {
        *primary = static_cast<void*>(decoder->name_storage);
    }
    if (metadata_out != nullptr) {
        *metadata_out = static_cast<void*>(decoder->metadata_structure);
    }

    decoder->metadata_state = (decoder->metadata_state & 0xFFFFFFFEu) | 0x00000002u;
    return 0;
}

std::int32_t update_name_state(AudioDecoder* decoder,
                               std::uint32_t* out_primary,
                               std::uint32_t* out_secondary,
                               const NameStateUpdateHooks& hooks) {
    if (out_secondary != nullptr) {
        *out_secondary = 0u;
    }
    if (decoder == nullptr) {
        return -1;
    }
    if (decoder->state_6ce4 < decoder->state_6d00) {
        return kNameStateInsufficientBufferStatus;
    }

    decoder->state_6ce0 = 0u;
    decoder->state_6f6c = 0u;
    while (decoder->state_6d04 == 0u) {
        if (hooks.step_state == nullptr) {
            return -1;
        }
        const std::int32_t status = hooks.step_state(decoder, hooks.user_data);
        if (status < 0) {
            return status;
        }
    }

    if (decoder->state_0004 != 0u) {
        decoder->state_0004 = 0u;
        return kNameStateInterruptedStatus;
    }

    if (hooks.prepare_output != nullptr) {
        hooks.prepare_output(decoder, hooks.user_data);
    }

    // Reload state_6cd8 after prepare_output (0x55c280) before finalizing.
    const std::uint32_t next_primary = decoder->state_6cd8;
    decoder->state_6d08 = 0u;
    decoder->state_6d04 = 0u;
    decoder->state_6cdc = next_primary;

    if (hooks.finalize_state != nullptr) {
        hooks.finalize_state(decoder, hooks.user_data);
    }

    if (out_primary != nullptr) {
        *out_primary = decoder->state_6cdc;
    }
    if (out_secondary != nullptr) {
        *out_secondary = decoder->state_6ce0;
    }
    return 0;
}

std::int32_t audio_unavailable_callback(AudioDecoder* decoder) {
    if (decoder == nullptr) {
        return -1;
    }
    decoder->last_error = kAudioUnavailableStatus;
    return -1;
}

std::uint32_t audio_memory_seek_callback(AudioMemoryState* state,
                                         std::int32_t displacement,
                                         std::int32_t origin) {
    if (state == nullptr) {
        return 0u;
    }
    const std::uint32_t offset = static_cast<std::uint32_t>(displacement);
    switch (origin) {
    case 0:
        state->position = offset;
        break;
    case 1:
        state->position += offset;
        break;
    case 2:
        state->position = state->length + offset;
        break;
    default:
        break;
    }
    return state->position;
}

std::uint32_t audio_memory_read_callback(AudioMemoryState* state,
                                         void* destination,
                                         std::uint32_t requested,
                                         const AudioMemoryReadHooks& hooks) {
    if (state == nullptr) {
        return 0u;
    }
    const std::uint32_t remaining = state->length - state->position;
    const std::uint32_t count = requested > remaining ? remaining : requested;
    const std::uint8_t* const source = reinterpret_cast<const std::uint8_t*>(
        reinterpret_cast<std::uintptr_t>(state->data) + state->position);

    if (hooks.copy_bytes != nullptr) {
        hooks.copy_bytes(destination, source, count, hooks.user_data);
    } else if (count > 0u) {
        std::memcpy(destination, source, count);
    }

    // Read position after copying: destination may alias the state itself.
    state->position += count;
    return count;
}

void audio_backend_reset(AudioDecoder* decoder) {
    if (decoder == nullptr) {
        return;
    }
    decoder->backend_table_address = kAudioBackendResetTableAddress;
    decoder->stream_flags = 0u;
    decoder->buffer.head = 0u;
    decoder->buffer.tail = 0u;
    decoder->buffer.buffered_bytes = 0u;
    decoder->buffer.position = 0u;
    decoder->buffer.checkpoint = 0u;
    decoder->buffer.committed_base = 0u;
    decoder->state_6d40 = -1;
}

std::uint32_t audio_stream_commit_position(AudioDecoder* decoder,
                                           const AudioStreamCommitHooks& hooks) {
    if (decoder == nullptr) {
        return 0u;
    }
    if (hooks.commit_consumed != nullptr) {
        hooks.commit_consumed(&decoder->buffer, hooks.user_data);
    }
    const std::uint32_t position = decoder->buffer.committed_base + decoder->buffer.position;
    decoder->cached_position = position;
    return position;
}

std::uint32_t audio_stream_query_position(AudioDecoder* decoder) {
    if (decoder == nullptr) {
        return 0u;
    }
    const std::uint8_t flags = static_cast<std::uint8_t>(decoder->stream_flags & 0xffu);
    if ((flags & 0x08u) != 0u) {
        decoder->cached_position = decoder->buffer.committed_base + decoder->buffer.position;
    }
    return decoder->cached_position;
}

std::int32_t audio_stream_read_exact(AudioDecoder* decoder,
                                     void* destination,
                                     std::uint32_t count,
                                     const AudioStreamReadHooks& hooks) {
    if (decoder == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    const StreamReadFn read_fn = resolve_stream_read(decoder, hooks);
    if (read_fn == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    const std::int32_t result = read_fn(decoder, destination, count, hooks.user_data);
    return static_cast<std::uint32_t>(result) == count ? result : kStreamReadExactMismatchStatus;
}

std::int32_t audio_stream_shift_byte(AudioDecoder* decoder,
                                     std::uint32_t* accumulator,
                                     const AudioStreamReadHooks& hooks) {
    if (decoder == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    const StreamReadFn read_fn = resolve_stream_read(decoder, hooks);
    if (read_fn == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    std::uint8_t byte = 0u;
    const std::int32_t count = read_fn(decoder, &byte, 1u, hooks.user_data);
    if (count == kStreamReadExactMismatchStatus) {
        return kStreamReadExactMismatchStatus;
    }
    if (count != 1) {
        return 0;
    }
    if (accumulator == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    *accumulator = (*accumulator << 8u) | static_cast<std::uint32_t>(byte);
    return 1;
}

std::int32_t audio_stream_append_buffer(AudioDecoder* decoder,
                                        const void* source,
                                        std::int32_t count,
                                        const AudioStreamAppendHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    const std::int32_t status =
        hooks.append != nullptr
            ? hooks.append(&decoder->buffer, source, count, hooks.user_data)
            : -1;
    if (status == 0) {
        return 0;
    }

    const std::uint8_t quiet_flags = static_cast<std::uint8_t>(decoder->format_state.flags & 0xffu);
    if ((quiet_flags & 0x20u) == 0u && hooks.report_diagnostic != nullptr) {
        hooks.report_diagnostic(kStreamAppendDiagnosticFormat,
                                kStreamAppendDiagnosticLine,
                                -1,
                                hooks.user_data);
    }
    return -1;
}

void initialize_metadata_state(AudioMetadataState* state) {
    if (state == nullptr) {
        return;
    }
    state->field_14 = 0u;
    state->field_18 = 0u;
    state->field_1c = 0u;
    state->field_08 = 0u;
    state->field_0c = 0u;
    state->field_10 = 0u;
    state->field_03 = 0u;
    state->field_00 = 0u;
    state->field_02 = 0u;
}

void clear_decoder_metadata(AudioDecoder* decoder) {
    if (decoder == nullptr) {
        return;
    }
    decoder->metadata_structure[0] = 0u;
    std::memset(&decoder->metadata_structure[4], 0, 14u * sizeof(std::uint32_t));
}

std::uint32_t audio_stereo_callback_bridge(std::uint32_t first_input,
                                           std::uint32_t second_input,
                                           AudioDecoder* decoder,
                                           const AudioStereoBridgeHooks& hooks) {
    if (decoder == nullptr) {
        return 0u;
    }
    const StereoChannelCallbackFn first_cb = resolve_stereo_callback(decoder, hooks);
    if (first_cb == nullptr) {
        return 0u;
    }
    const std::uint32_t first = first_cb(first_input, 0u, decoder, 0u, hooks.user_data);

    // Intentionally reload: the first callback may mutate stereo_callback_address.
    const StereoChannelCallbackFn second_cb = resolve_stereo_callback(decoder, hooks);
    if (second_cb == nullptr) {
        return first;
    }
    const std::uint32_t second = second_cb(second_input, 1u, decoder, 1u, hooks.user_data);
    return first + second;
}

std::int32_t audio_resample_output_count(const AudioDecoder* decoder,
                                         std::int32_t input_count) {
    if (decoder == nullptr) {
        return 0;
    }
    const std::int32_t limit = decoder->resample_chunk_input_limit;
    if (input_count <= 0) {
        return 0;
    }
    const std::uint32_t step = static_cast<std::uint32_t>(decoder->resample_step_q15);
    std::uint32_t phase = kResampleInitialPhaseQ15;
    std::uint32_t total = 0u;
    do {
        const std::int32_t chunk = input_count > limit ? limit : input_count;
        input_count = signed_word(static_cast<std::uint32_t>(input_count) -
                                  static_cast<std::uint32_t>(chunk));
        phase += step * static_cast<std::uint32_t>(chunk);
        const std::int32_t emitted = signed_word(phase) / kResampleQ15Scale;
        total += static_cast<std::uint32_t>(emitted);
        phase -= static_cast<std::uint32_t>(emitted) *
                 static_cast<std::uint32_t>(kResampleQ15Scale);
    } while (input_count > 0);
    return signed_word(total);
}

std::int32_t audio_buffer_adjust_position(AudioDecoder* decoder, std::int32_t amount) {
    if (decoder == nullptr) {
        return -1;
    }
    AudioBuffer32& buf = decoder->buffer;
    if (amount >= 0) {
        if (amount > signed_word(buf.position)) {
            return -1;
        }
        buf.position -= static_cast<std::uint32_t>(amount);
        return (buf.position & 0x80000000u) != 0u ? -1 : 0;
    }
    if (amount == std::numeric_limits<std::int32_t>::min()) {
        return -1;
    }
    const std::uint32_t advance = static_cast<std::uint32_t>(-amount);
    const std::uint32_t available = buf.buffered_bytes - buf.position;
    if (signed_word(available) < static_cast<std::int32_t>(advance)) {
        buf.position = buf.checkpoint;
        return -1;
    }
    buf.position += advance;
    if ((buf.position & 0x80000000u) != 0u) {
        return -1;
    }
    return ((buf.committed_base + buf.position) & 0x80000000u) != 0u ? -1 : 0;
}

std::int32_t audio_buffer_advance_position(AudioDecoder* decoder, std::int32_t amount) {
    if (amount < 0) {
        return -1; // Original rejects negative amounts without dereferencing state.
    }
    if (decoder == nullptr) {
        return -1;
    }
    AudioBuffer32& buf = decoder->buffer;
    const std::uint32_t available = buf.buffered_bytes - buf.position;
    if (signed_word(available) < amount) {
        buf.position = buf.checkpoint;
        return kStreamReadExactMismatchStatus;
    }
    buf.position += static_cast<std::uint32_t>(amount);
    if ((buf.position & 0x80000000u) != 0u) {
        return signed_word(buf.position);
    }
    return signed_word(buf.committed_base + buf.position);
}

std::int32_t audio_buffer_read_range(AudioChunkBuffer* buffer,
                                     void* destination,
                                     std::int32_t count,
                                     const AudioBufferCopyHooks& hooks) {
    if (buffer == nullptr) {
        return kStreamReadExactMismatchStatus;
    }
    AudioChunk* chunk = buffer->first;
    std::int32_t base = 0;
    const std::int32_t initial_cursor = buffer->cursor;
    if (sub32(buffer->length, initial_cursor) < count) {
        buffer->cursor = buffer->saved_cursor;
        return kStreamReadExactMismatchStatus;
    }
    while (chunk != nullptr) {
        const std::int32_t end = add32(base, chunk->length);
        if (end > initial_cursor) {
            break;
        }
        base = end;
        chunk = chunk->next;
    }
    std::int32_t copied = 0;
    while (copied < count && chunk != nullptr) {
        const std::int32_t offset = sub32(buffer->cursor, base);
        std::int32_t amount = sub32(count, copied);
        const std::int32_t available = sub32(chunk->length, offset);
        if (amount > available) {
            amount = available;
        }
        void* const dst = static_cast<std::uint8_t*>(destination) + copied;
        const void* const src = chunk->data + offset;
        const std::size_t copy_len = static_cast<std::size_t>(amount);
        if (hooks.copy_bytes != nullptr) {
            hooks.copy_bytes(dst, src, copy_len, hooks.user_data);
        } else if (copy_len > 0u) {
            std::memcpy(dst, src, copy_len);
        }
        copied = add32(copied, amount);
        buffer->cursor = add32(buffer->cursor, amount);
        base = add32(base, chunk->length);
        chunk = chunk->next;
    }
    return copied;
}

std::int32_t audio_buffered_read_exact_callback(BufferedAudioStream* stream,
                                                void* destination,
                                                std::int32_t count,
                                                const BufferedReadExactHooks& hooks) {
    if (stream == nullptr) {
        return -1;
    }
    const std::int32_t result =
        hooks.read_range != nullptr
            ? hooks.read_range(&stream->buffer, destination, count, hooks.user_data)
            : audio_buffer_read_range(&stream->buffer, destination, count, hooks.copy_hooks);
    if (result < 0 || result == count) {
        return result;
    }
    return -1;
}

std::int32_t audio_input_read_dispatch(AudioDecoder* decoder,
                                       void* buffer,
                                       std::int32_t count,
                                       const AudioInputDispatchHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    if ((decoder->stream_flags & kStreamFlagAlternateInput) != 0u) {
        if (hooks.alternate_read == nullptr) {
            return -1;
        }
        return hooks.alternate_read(hooks.alternate_context, buffer, count, hooks.user_data);
    }
    if (hooks.default_read == nullptr) {
        return -1;
    }
    return hooks.default_read(hooks.default_context, buffer, count, hooks.user_data);
}

std::int32_t audio_input_read_loop(AudioDecoder* decoder,
                                   void* buffer,
                                   std::int32_t count,
                                   const AudioInputReadLoopHooks& hooks) {
    std::uint32_t total = 0u;
    while (signed_word(total) < count && count > 0) {
        if (decoder == nullptr) {
            return -1;
        }
        const AudioInputReadFn read_fn =
            hooks.resolve_read != nullptr ? hooks.resolve_read(decoder, hooks.user_data)
                                          : hooks.read;
        if (read_fn == nullptr) {
            return -1;
        }
        void* const destination = reinterpret_cast<void*>(
            reinterpret_cast<std::uintptr_t>(buffer) + total);
        const std::int32_t remaining =
            signed_word(static_cast<std::uint32_t>(count) - total);
        const std::int32_t got = read_fn(decoder, destination, remaining, hooks.user_data);
        if (got < 0) {
            return -1;
        }
        if (got == 0) {
            break;
        }
        // Re-read stream_flags after callback; bit 0x08 suppresses position accounting.
        if ((decoder->stream_flags & kStreamFlagSuppressPositionAccounting) == 0u) {
            decoder->cached_position += static_cast<std::uint32_t>(got);
        }
        total += static_cast<std::uint32_t>(got);
    }
    return signed_word(total);
}

std::uint32_t audio_bitstream_read16(AudioBitstreamState* state) {
    if (state == nullptr || state->cursor == nullptr) {
        return 0u;
    }
    const std::uint8_t* const bytes = state->cursor;
    const std::uint32_t offset = state->bit_offset;
    const std::uint32_t window = (static_cast<std::uint32_t>(bytes[0]) << 16u) |
                                 (static_cast<std::uint32_t>(bytes[1]) << 8u) |
                                 static_cast<std::uint32_t>(bytes[2]);
    const std::uint32_t shifted = window << (offset & 31u);
    const std::uint32_t next = offset + 16u;
    // Explicit SAR-by-3 semantics avoid signed overflow and negative right shifts.
    const std::int32_t advance =
        (next & 0x80000000u) != 0u
            ? -static_cast<std::int32_t>((~next) >> 3u) - 1
            : static_cast<std::int32_t>(next >> 3u);
    state->bit_offset = next & 7u;
    state->cursor = reinterpret_cast<const std::uint8_t*>(
        reinterpret_cast<std::uintptr_t>(bytes) +
        static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(advance)));
    return (shifted & 0x00ffffffu) >> 8u;
}

int audio_frame_header_plausible(std::uint32_t header) {
    if ((header & 0xffe00000u) != 0xffe00000u) {
        return 0; // All eleven sync bits must be set.
    }
    if ((header & 0x00060000u) == 0u) {
        return 0; // Layer value zero is reserved.
    }
    if ((header & 0x0000f000u) == 0x0000f000u) {
        return 0; // Bitrate index fifteen is reserved; zero is accepted.
    }
    if ((header & 0x00000c00u) == 0x00000c00u) {
        return 0; // Sample-rate index three is reserved.
    }
    return 1;
}

int audio_frame_headers_compatible(std::uint32_t first, std::uint32_t second) {
    if (((first ^ second) & 0xfffe0c00u) != 0u) {
        return 0;
    }
    const bool first_mono = (first & 0xc0u) == 0xc0u;
    const bool second_mono = (second & 0xc0u) == 0xc0u;
    return first_mono == second_mono ? 1 : 0;
}

int audio_frame_reuse_buffered(AudioDecoder* decoder,
                               const AudioFrameReuseHooks& hooks) {
    if (decoder == nullptr || decoder->format_state.frame_count == 0u) {
        return 0;
    }
    if (decoder->frame_repeats == 0u) {
        decoder->frame_repeats = decoder->format_state.frame_count - 1u;
        return 0;
    }
    std::uint8_t* const destination = hooks.buffered;
    decoder->state_6d08 = 1u;
    decoder->state_6d04 = 1u;
    --decoder->frame_repeats; // Unsigned decrement matches original across all nonzero values.
    decoder->bitstream_bit_offset = 0u;

    AudioBitstreamState local_bitstream{0u, destination};
    AudioBitstreamState* const bitstream =
        hooks.bitstream != nullptr ? hooks.bitstream : &local_bitstream;
    bitstream->bit_offset = 0u;
    bitstream->cursor = destination;

    if (decoder->frame_mode == 3u) {
        if (hooks.copy_bytes != nullptr) {
            hooks.copy_bytes(destination,
                             decoder->saved_frame_bytes,
                             decoder->frame_copy_size,
                             hooks.user_data);
        } else if (destination != nullptr && decoder->frame_copy_size > 0u) {
            std::memcpy(destination, decoder->saved_frame_bytes, decoder->frame_copy_size);
        }
    }
    if (decoder->frame_read_prefix != 0u) {
        decoder->frame_prefix =
            hooks.read16 != nullptr
                ? hooks.read16(decoder, bitstream, hooks.user_data)
                : audio_bitstream_read16(bitstream);
        decoder->bitstream_bit_offset = bitstream->bit_offset;
    }
    return 1;
}

void audio_unity_arrays_initialize(AudioDecoder* decoder) {
    if (decoder == nullptr) {
        return;
    }
    decoder->unity_word_2448 = 0u;
    for (std::size_t i = 0u; i < 32u; ++i) {
        // Preserve the observed second-array-before-first-array store order.
        decoder->unity_second[i] = 1.0f;
        decoder->unity_first[i] = 1.0f;
    }
}

void audio_index_compact_even(AudioIndex* index) {
    if (index == nullptr || index->count < 2u || index->entries == nullptr) {
        return;
    }
    index->stride += index->stride;
    index->count >>= 1u;
    for (std::uint32_t i = 0u; i < index->count; ++i) {
        index->entries[i] = index->entries[i * 2u];
    }
    index->covered_units = index->count * index->stride;
}

std::int32_t audio_resample_phase_at_count(const AudioDecoder* decoder,
                                           std::int32_t count) {
    std::int32_t phase = static_cast<std::int32_t>(kResampleInitialPhaseQ15);
    if (count <= 0 || decoder == nullptr) {
        return phase;
    }
    const std::uint32_t increment =
        static_cast<std::uint32_t>(decoder->resample_step_q15) *
        static_cast<std::uint32_t>(decoder->resample_chunk_input_limit);
    do {
        // x86 wraps the 32-bit addition before signed, truncation-toward-zero remainder.
        const std::uint32_t sum = static_cast<std::uint32_t>(phase) + increment;
        if ((sum & 0x80000000u) != 0u) {
            phase = -static_cast<std::int32_t>((0u - sum) % 0x8000u);
        } else {
            phase = static_cast<std::int32_t>(sum % 0x8000u);
        }
    } while (--count != 0);
    return phase;
}

void buffer_pack_high_three_bytes(AudioByteBuffer* buffer) {
    if (buffer == nullptr) {
        return;
    }
    std::uint32_t read_offset = 0u;
    std::uint32_t write_offset = 0u;
    // Preserve original unsigned 32-bit next-group addition and comparison.
    while (static_cast<std::uint32_t>(read_offset + 4u) <= buffer->size) {
        buffer->data[write_offset] = buffer->data[read_offset + 1u];
        buffer->data[write_offset + 1u] = buffer->data[read_offset + 2u];
        buffer->data[write_offset + 2u] = buffer->data[read_offset + 3u];
        read_offset += 4u;
        write_offset += 3u;
    }
    buffer->size = write_offset;
}

std::uint32_t audio_flag_selected_product(const AudioDecoder* decoder,
                                          std::uint32_t multiplier) {
    if (decoder == nullptr) {
        return 0u;
    }
    if ((decoder->output_flags & kAudioFlag24BitOutput) != 0u) {
        return static_cast<std::uint32_t>((decoder->output_common_factor * multiplier) << 2u);
    }
    return static_cast<std::uint32_t>(
        decoder->output_common_factor * decoder->output_ordinary_factor * multiplier);
}

std::int32_t audio_decoder_reset_buffers(AudioDecoder* decoder,
                                         const AudioDecoderResetBuffersHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    const std::uint32_t external_size = decoder->external_buffer_size_2434;
    const std::uint32_t internal_addr = hooks.self_address_32 + kAudioDecoderInternalBufferOffset;
    std::uint8_t* const internal_ptr =
        &decoder->decode_buffer_4da8[kAudioDecoderInternalBufferOffset - 0x4da8u];

    decoder->state_6ce0 = 0u;
    decoder->state_6cb0 = 0u;
    decoder->buffered_ptr_6ca8 = internal_addr;
    decoder->buffered_ptr_6cac = internal_addr;
    if (hooks.out_buffered_6ca8 != nullptr) {
        *hooks.out_buffered_6ca8 = internal_ptr;
    }
    if (hooks.out_buffered_6cac != nullptr) {
        *hooks.out_buffered_6cac = internal_ptr;
    }
    decoder->state_4da4 = 0u;

    if (hooks.fill_memory != nullptr) {
        hooks.fill_memory(
            hooks.external_buffer, 0, static_cast<std::size_t>(external_size), hooks.user_data);
        hooks.fill_memory(
            decoder->decode_buffer_4da8, 0, sizeof(decoder->decode_buffer_4da8), hooks.user_data);
    } else {
        if (hooks.external_buffer != nullptr && external_size != 0u) {
            std::memset(hooks.external_buffer, 0, static_cast<std::size_t>(external_size));
        }
        std::memset(decoder->decode_buffer_4da8, 0, sizeof(decoder->decode_buffer_4da8));
    }

    // Original clears 0x22 bytes at +0x254C (two 16-byte XMM stores + 16-bit word),
    // leaving saved_frame_bytes[0x22..0x23] untouched.
    std::memset(decoder->saved_frame_bytes, 0, 0x22u);
    decoder->state_240c = 0u;
    decoder->state_2408 = 0u;

    if (hooks.fill_memory != nullptr) {
        hooks.fill_memory(
            decoder->decode_buffer_0008, 0, sizeof(decoder->decode_buffer_0008), hooks.user_data);
    } else {
        std::memset(decoder->decode_buffer_0008, 0, sizeof(decoder->decode_buffer_0008));
    }
    return 0;
}

std::int32_t audio_decoder_reset_state(AudioDecoder* decoder,
                                       const AudioDecoderResetStateHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    if (hooks.reset_buffers != nullptr) {
        (void)hooks.reset_buffers(decoder, hooks.user_data);
    } else {
        (void)audio_decoder_reset_buffers(decoder, hooks.reset_buffers_hooks);
    }
    if (hooks.reset_stream != nullptr) {
        hooks.reset_stream(decoder, hooks.user_data);
    } else {
        audio_decoder_reset_stream(decoder, hooks.reset_stream_hooks);
    }
    if (hooks.heap_buffer_4d40 != nullptr) {
        if (*hooks.heap_buffer_4d40 != nullptr) {
            if (hooks.free_block != nullptr) {
                hooks.free_block(*hooks.heap_buffer_4d40, hooks.user_data);
            } else {
                std::free(*hooks.heap_buffer_4d40);
            }
            *hooks.heap_buffer_4d40 = nullptr;
            decoder->heap_buffer_addr_4d40 = 0u;
        }
    } else if (decoder->heap_buffer_addr_4d40 != 0u) {
        if (hooks.free_block != nullptr) {
            hooks.free_block(
                reinterpret_cast<void*>(static_cast<std::uintptr_t>(decoder->heap_buffer_addr_4d40)),
                hooks.user_data);
        }
        decoder->heap_buffer_addr_4d40 = 0u;
    }
    decoder->state_6cd0 = 0u;
    decoder->state_6cc4 = 1u;
    decoder->state_6cc8 = 0u;
    return 0;
}

std::int32_t audio_decoder_close_reset(AudioDecoder* decoder,
                                       const AudioDecoderCloseHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    const AudioCloseCallbackFn close_cb =
        hooks.resolve_close_callback != nullptr
            ? hooks.resolve_close_callback(decoder->backend_table_address, hooks.user_data)
            : hooks.close_callback;
    if (close_cb != nullptr) {
        close_cb(decoder, hooks.user_data);
    }
    if (decoder->state_0004 != 0u) {
        decoder->output_flags = 0u;
        decoder->state_6cf8 = 0u;
        decoder->output_common_factor = 0u;
        decoder->state_0004 = 0u;
    }
    if (hooks.reset_state != nullptr) {
        (void)hooks.reset_state(decoder, hooks.user_data);
    } else {
        (void)audio_decoder_reset_state(decoder, hooks.reset_state_hooks);
    }
    return 0;
}

void audio_buffer_dispose_cached(AudioChunkBuffer* buffer,
                                 const AudioBufferCacheHooks& hooks) {
    if (buffer == nullptr) {
        return;
    }
    AudioChunk* node = buffer->cached_head;
    while (node != nullptr) {
        AudioChunk* const next = node->next;
        free_cache_block(const_cast<std::uint8_t*>(node->data), hooks);
        free_cache_block(node, hooks);
        node = next;
    }
    buffer->other[kAudioChunkBufferCachedCountIndex] = 0u;
    buffer->other[kAudioChunkBufferRecycledRawIndex] = 0u;
    buffer->cached_head = nullptr;
}

std::int32_t audio_buffer_rebalance_cache(AudioChunkBuffer* buffer,
                                          const AudioBufferCacheHooks& hooks) {
    if (buffer == nullptr) {
        return -1;
    }
    while (buffer->other[kAudioChunkBufferCachedCountIndex] >
           buffer->other[kAudioChunkBufferCacheLimitIndex]) {
        AudioChunk* const node = buffer->cached_head;
        if (node == nullptr) {
            return -1;
        }
        buffer->cached_head = node->next;
        free_cache_block(const_cast<std::uint8_t*>(node->data), hooks);
        free_cache_block(node, hooks);
        buffer->other[kAudioChunkBufferCachedCountIndex] -= 1u;
    }
    while (buffer->other[kAudioChunkBufferCachedCountIndex] <
           buffer->other[kAudioChunkBufferCacheLimitIndex]) {
        void* const raw_node = alloc_cache_block(sizeof(AudioChunk), hooks);
        if (raw_node == nullptr) {
            return -1;
        }
        AudioChunk* const node = static_cast<AudioChunk*>(raw_node);
        const std::uint32_t chunk_size = buffer->other[kAudioChunkBufferChunkSizeIndex];
        node->capacity = signed_word(chunk_size);
        void* const payload = alloc_cache_block(static_cast<std::size_t>(chunk_size), hooks);
        node->data = static_cast<const std::uint8_t*>(payload);
        if (payload == nullptr) {
            free_cache_block(node, hooks);
            return -1;
        }
        node->length = 0;
        node->next = buffer->cached_head;
        buffer->other[kAudioChunkBufferCachedCountIndex] += 1u;
        buffer->cached_head = node;
    }
    return 0;
}

std::int32_t audio_buffer_reset(AudioChunkBuffer* buffer,
                                const AudioBufferResetHooks& hooks) {
    if (buffer == nullptr) {
        return -1;
    }
    while (buffer->first != nullptr) {
        AudioChunk* const node = buffer->first;
        buffer->first = node->next;
        if (buffer->other[kAudioChunkBufferCachedCountIndex] <
            buffer->other[kAudioChunkBufferCacheLimitIndex]) {
            node->next = buffer->cached_head;
            buffer->other[kAudioChunkBufferCachedCountIndex] += 1u;
            buffer->cached_head = node;
        } else {
            free_cache_block(const_cast<std::uint8_t*>(node->data), hooks.cache_hooks);
            free_cache_block(node, hooks.cache_hooks);
        }
    }
    // Rebalance return value survives the active-field zero stores below.
    const std::int32_t status =
        hooks.rebalance_cache != nullptr
            ? hooks.rebalance_cache(buffer, hooks.user_data)
            : audio_buffer_rebalance_cache(buffer, hooks.cache_hooks);
    buffer->first = nullptr;
    buffer->last = nullptr;
    buffer->length = 0;
    buffer->cursor = 0;
    buffer->saved_cursor = 0;
    buffer->other[kAudioChunkBufferCommittedBaseIndex] = 0u;
    return status;
}

std::int32_t audio_buffered_backend_initialize(AudioDecoder* decoder,
                                               const AudioBufferedBackendInitHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    decoder->buffer.head = 0u;
    decoder->buffer.tail = 0u;
    decoder->buffer.buffered_bytes = 0u;
    decoder->buffer.position = 0u;
    decoder->buffer.checkpoint = 0u;
    decoder->buffer.committed_base = 0u;

    if (hooks.chunk_buffer != nullptr) {
        hooks.chunk_buffer->first = nullptr;
        hooks.chunk_buffer->last = nullptr;
        hooks.chunk_buffer->length = 0;
        hooks.chunk_buffer->cursor = 0;
        hooks.chunk_buffer->saved_cursor = 0;
        hooks.chunk_buffer->other[kAudioChunkBufferCommittedBaseIndex] = 0u;
    }

    if (hooks.rebalance_cache != nullptr) {
        (void)hooks.rebalance_cache(&decoder->buffer, hooks.user_data);
    } else if (hooks.chunk_buffer != nullptr) {
        (void)audio_buffer_rebalance_cache(hooks.chunk_buffer, hooks.cache_hooks);
        decoder->buffer.recycled_count =
            hooks.chunk_buffer->other[kAudioChunkBufferCachedCountIndex];
    }

    decoder->stream_flags |= kStreamFlagSuppressPositionAccounting;
    decoder->state_6d40 = 0;
    decoder->cached_position = 0u;
    return 0;
}

std::int32_t audio_callback_backend_select(AudioDecoder* decoder,
                                           std::uint32_t handle,
                                           const AudioCallbackBackendSelectHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    decoder->state_6d40 = -1;
    write_u32_le(&decoder->unknown_6D48[0], 0xffffffffu);
    write_u32_le(&decoder->unknown_6D48[4], handle);
    decoder->stream_flags = kStreamFlagAlternateInput;
    decoder->backend_table_address = kAudioCallbackBackendTableAddress;

    const AudioBackendInitFn init_cb =
        hooks.resolve_init_backend != nullptr
            ? hooks.resolve_init_backend(decoder->backend_table_address, hooks.user_data)
            : hooks.init_backend;
    if (init_cb == nullptr) {
        return -1;
    }
    const std::int32_t init_result = init_cb(decoder, hooks.user_data);
    return init_result >= 0 ? 0 : -1;
}

int audio_storage_resize(AudioStorage* storage,
                         std::uint32_t new_size,
                         const AudioAllocatorHooks& hooks) {
    if (storage == nullptr) {
        return 0;
    }
    if (new_size == 0u) {
        if (storage->size != 0u && storage->data != nullptr) {
            free_audio_block(storage->data, hooks);
        }
        storage->data = nullptr;
        storage->size = 0u;
        storage->fill = 0u;
        return 1;
    }
    if (storage->size == new_size) {
        return 1;
    }
    void* const resized =
        storage->data != nullptr
            ? realloc_audio_block(storage->data, static_cast<std::size_t>(new_size), hooks)
            : alloc_audio_block(static_cast<std::size_t>(new_size), hooks);
    if (resized == nullptr) {
        return 0;
    }
    storage->size = new_size;
    storage->data = static_cast<std::uint8_t*>(resized);
    return 1;
}

void audio_record32_dispose_buffers(AudioRecord32* record,
                                    const AudioAllocatorHooks& hooks) {
    if (record == nullptr) {
        return;
    }
    // Original frees second (+0x14) before first (+0x08).
    if (record->second.data != nullptr) {
        free_audio_block(record->second.data, hooks);
    }
    record->second.data = nullptr;
    record->second.size = 0u;
    record->second.fill = 0u;
    if (record->first.data != nullptr) {
        free_audio_block(record->first.data, hooks);
    }
    record->first.data = nullptr;
    record->first.size = 0u;
    record->first.fill = 0u;
}

void audio_record32_array_clear(AudioRecord32** records,
                                std::uint32_t* count,
                                const AudioAllocatorHooks& hooks) {
    if (records == nullptr || count == nullptr) {
        return;
    }
    for (std::uint32_t i = 0u; i < *count; ++i) {
        if (*records == nullptr) {
            break;
        }
        audio_record32_dispose_buffers(&(*records)[i], hooks);
    }
    // Original unconditionally passes *records to free before clearing both outputs.
    free_audio_block(*records, hooks);
    *records = nullptr;
    *count = 0u;
}

AudioRecord32* audio_record32_append(AudioRecord32** records,
                                     std::uint32_t* count,
                                     const AudioAllocatorHooks& hooks) {
    if (records == nullptr || count == nullptr) {
        return nullptr;
    }
    const std::uint32_t new_count = *count + 1u;
    const std::size_t bytes = static_cast<std::size_t>(new_count) * sizeof(AudioRecord32);
    void* const raw =
        *records != nullptr
            ? realloc_audio_block(*records, bytes, hooks)
            : alloc_audio_block(bytes, hooks);
    if (raw == nullptr) {
        return nullptr;
    }
    *records = static_cast<AudioRecord32*>(raw);
    *count = new_count;
    AudioRecord32* const elem = &(*records)[new_count - 1u];
    // Preserve exact original initialization order; byte +0x07 (preserved_07) is untouched.
    elem->second.data = nullptr;
    elem->second.size = 0u;
    elem->second.fill = 0u;
    elem->first.data = nullptr;
    elem->first.size = 0u;
    elem->first.fill = 0u;
    std::memset(elem->field_03, 0, sizeof(elem->field_03));
    elem->field_00 = 0u;
    elem->field_02 = 0u;
    return elem;
}

void audio_record32_remove_last(AudioRecord32** records,
                                std::uint32_t* count,
                                const AudioRecord32RemoveHooks& hooks) {
    if (records == nullptr || count == nullptr || *count < 1u) {
        return;
    }
    if (*records != nullptr) {
        AudioRecord32* const last = &(*records)[*count - 1u];
        if (hooks.dispose_record != nullptr) {
            hooks.dispose_record(last, hooks.user_data);
        } else {
            audio_record32_dispose_buffers(last, hooks.allocator_hooks);
        }
    }
    const std::uint32_t current = *count;
    if (current <= 1u) {
        free_audio_block(*records, hooks.allocator_hooks);
        *records = nullptr;
        *count = 0u;
        return;
    }
    const std::uint32_t reduced = current - 1u;
    const std::size_t bytes = static_cast<std::size_t>(reduced) * sizeof(AudioRecord32);
    void* const raw =
        *records != nullptr
            ? realloc_audio_block(*records, bytes, hooks.allocator_hooks)
            : alloc_audio_block(bytes, hooks.allocator_hooks);
    if (raw == nullptr) {
        return;
    }
    *records = static_cast<AudioRecord32*>(raw);
    *count = reduced;
}

void audio_record36_dispose_buffers(AudioRecord36* record,
                                    const AudioAllocatorHooks& hooks) {
    if (record == nullptr) {
        return;
    }
    // Original frees second (+0x10), first (+0x04), then data (+0x20) without clearing data/data_size.
    if (record->second.data != nullptr) {
        free_audio_block(record->second.data, hooks);
    }
    record->second.data = nullptr;
    record->second.size = 0u;
    record->second.fill = 0u;
    if (record->first.data != nullptr) {
        free_audio_block(record->first.data, hooks);
    }
    record->first.data = nullptr;
    record->first.size = 0u;
    record->first.fill = 0u;
    if (record->data != nullptr) {
        free_audio_block(record->data, hooks);
    }
}

void audio_record36_array_clear(AudioRecord36** records,
                                std::uint32_t* count,
                                const AudioAllocatorHooks& hooks) {
    if (records == nullptr || count == nullptr) {
        return;
    }
    for (std::uint32_t i = 0u; i < *count; ++i) {
        if (*records == nullptr) {
            break;
        }
        audio_record36_dispose_buffers(&(*records)[i], hooks);
    }
    // Original unconditionally passes *records to free before clearing both outputs.
    free_audio_block(*records, hooks);
    *records = nullptr;
    *count = 0u;
}

AudioRecord36* audio_record36_append(AudioRecord36** records,
                                     std::uint32_t* count,
                                     const AudioAllocatorHooks& hooks) {
    if (records == nullptr || count == nullptr) {
        return nullptr;
    }
    const std::uint32_t new_count = *count + 1u;
    const std::size_t bytes = static_cast<std::size_t>(new_count) * sizeof(AudioRecord36);
    void* const raw =
        *records != nullptr
            ? realloc_audio_block(*records, bytes, hooks)
            : alloc_audio_block(bytes, hooks);
    if (raw == nullptr) {
        return nullptr;
    }
    *records = static_cast<AudioRecord36*>(raw);
    *count = new_count;
    AudioRecord36* const elem = &(*records)[new_count - 1u];
    // Preserve exact original initialization order; bytes +0x01..+0x03 (preserved_01) are untouched.
    elem->second.data = nullptr;
    elem->second.size = 0u;
    elem->second.fill = 0u;
    elem->first.data = nullptr;
    elem->first.size = 0u;
    elem->first.fill = 0u;
    elem->field_00 = 0u;
    elem->data_size = 0u;
    elem->data = nullptr;
    return elem;
}

void audio_record36_remove_last(AudioRecord36** records,
                                std::uint32_t* count,
                                const AudioRecord36RemoveHooks& hooks) {
    if (records == nullptr || count == nullptr || *count < 1u) {
        return;
    }
    if (*records != nullptr) {
        AudioRecord36* const last = &(*records)[*count - 1u];
        if (hooks.dispose_record != nullptr) {
            hooks.dispose_record(last, hooks.user_data);
        } else {
            audio_record36_dispose_buffers(last, hooks.allocator_hooks);
        }
    }
    const std::uint32_t current = *count;
    if (current <= 1u) {
        free_audio_block(*records, hooks.allocator_hooks);
        *records = nullptr;
        *count = 0u;
        return;
    }
    const std::uint32_t reduced = current - 1u;
    const std::size_t bytes = static_cast<std::size_t>(reduced) * sizeof(AudioRecord36);
    void* const raw =
        *records != nullptr
            ? realloc_audio_block(*records, bytes, hooks.allocator_hooks)
            : alloc_audio_block(bytes, hooks.allocator_hooks);
    if (raw == nullptr) {
        return;
    }
    *records = static_cast<AudioRecord36*>(raw);
    *count = reduced;
}

void audio_decoder_reset_stream(AudioDecoder* decoder,
                                const AudioDecoderResetStreamHooks& hooks) {
    if (decoder == nullptr) {
        return;
    }
    if (hooks.backend_reset != nullptr) {
        hooks.backend_reset(decoder, hooks.user_data);
    } else {
        audio_backend_reset(decoder);
    }

    decoder->state_6d04 = 0u;
    write_f64(&decoder->unknown_4D50[0x4d90u - 0x4d50u], 0.0);
    decoder->state_6d08 = 0u;
    decoder->metadata_state = 0u;
    decoder->state_6d00 = 0u;

    write_u32_le(&decoder->unknown_4CF8[0x4d28u - 0x4cf8u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4CF8[0x4d2cu - 0x4cf8u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4CF8[0x4d30u - 0x4cf8u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4CF8[0x4d38u - 0x4cf8u], 1u);
    decoder->unknown_4CF8[0x4d3cu - 0x4cf8u] = 0u;
    write_u32_le(&decoder->unknown_4CF8[0x4d34u - 0x4cf8u], 0u);

    write_u32_le(&decoder->unknown_6EE0[0x6ee4u - 0x6ee0u], 0u);
    write_u32_le(&decoder->unknown_6CB4[0x6cb4u - 0x6cb4u], 0u);
    write_u32_le(&decoder->unknown_6CB4[0x6cb8u - 0x6cb4u], 0u);
    write_u32_le(&decoder->unknown_4CF8[0x4d24u - 0x4cf8u], 0u);
    write_u32_le(&decoder->unknown_6CB4[0x6cbcu - 0x6cb4u], 0u);

    write_u32_le(&decoder->unknown_4D50[0x4d88u - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_4D50[0x4d8cu - 0x4d50u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4CF8[0x4d1cu - 0x4cf8u], 0u);
    write_u32_le(&decoder->unknown_4D50[0x4d98u - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_4CF8[0x4d20u - 0x4cf8u], 0u);

    write_f64(&decoder->unknown_4D50[0x4d68u - 0x4d50u], kAudioDecoderDefaultOutscale);
    write_u32_le(&decoder->unknown_4D50[0x4d70u - 0x4d50u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4D50[0x4d74u - 0x4d50u], 0xffffffffu);
    write_u32_le(&decoder->unknown_4D50[0x4d78u - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_4D50[0x4d7cu - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_4D50[0x4d80u - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_4D50[0x4d84u - 0x4d50u], 0u);

    const std::uint32_t negated_6ec8 =
        0u - read_u32_le(&decoder->unknown_6EB8[0x6ec8u - 0x6eb8u]);
    write_u32_le(&decoder->unknown_4D50[0x4d9cu - 0x4d50u], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d0cu - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d14u - 0x6d0cu], negated_6ec8);
    write_u32_le(&decoder->unknown_4CB8[0x4ce4u - 0x4cb8u], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d10u - 0x6d0cu], 0xffffffffu);

    write_u32_le(&decoder->unknown_0000[0], 1u);
    decoder->state_0004 = 0u;
    write_u32_le(&decoder->unknown_6D0C[0x6d18u - 0x6d0cu], 0xffffffffu);
    write_u32_le(&decoder->unknown_6D0C[0x6d2cu - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d24u - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d28u - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d30u - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d34u - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d20u - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_6D0C[0x6d1cu - 0x6d0cu], 0u);
    write_u32_le(&decoder->unknown_2438[0], 1u);

    // Clear metadata arrays in original order: pictures (+0x6fa4), comments (+0x6f8c),
    // extras (+0x6f9c), texts (+0x6f94), then clear_decoder_metadata.
    AudioDecoderMetadataArrays local_arrays{};
    AudioDecoderMetadataArrays* const arrays =
        hooks.metadata_arrays != nullptr ? hooks.metadata_arrays : &local_arrays;
    if (hooks.clear_record36_array != nullptr) {
        hooks.clear_record36_array(&arrays->pictures, &arrays->picture_count, hooks.user_data);
    } else if (hooks.metadata_arrays != nullptr) {
        audio_record36_array_clear(&arrays->pictures, &arrays->picture_count, hooks.allocator_hooks);
    }
    if (hooks.clear_record32_array != nullptr) {
        hooks.clear_record32_array(&arrays->comments, &arrays->comment_count, hooks.user_data);
        hooks.clear_record32_array(&arrays->extras, &arrays->extra_count, hooks.user_data);
        hooks.clear_record32_array(&arrays->texts, &arrays->text_count, hooks.user_data);
    } else if (hooks.metadata_arrays != nullptr) {
        audio_record32_array_clear(&arrays->comments, &arrays->comment_count, hooks.allocator_hooks);
        audio_record32_array_clear(&arrays->extras, &arrays->extra_count, hooks.allocator_hooks);
        audio_record32_array_clear(&arrays->texts, &arrays->text_count, hooks.allocator_hooks);
    }

    if (hooks.clear_metadata != nullptr) {
        hooks.clear_metadata(decoder, hooks.user_data);
    } else {
        clear_decoder_metadata(decoder);
    }

    decoder->frame_repeats = 0u;
    decoder->frame_read_prefix = 0u;
    write_u32_le(&decoder->unknown_4D44[0x4d48u - 0x4d44u], 0xffffffffu);
}

std::int32_t audio_buffer_append(AudioChunkBuffer* buffer,
                                 const void* source,
                                 std::int32_t count,
                                 const AudioBufferAppendHooks& hooks) {
    if (buffer == nullptr) {
        return kAudioBufferAppendAllocFailureStatus;
    }
    if (count <= 0) {
        return 0;
    }
    const auto* src = static_cast<const std::uint8_t*>(source);
    std::int32_t remaining = count;

    for (;;) {
        AudioChunk* const tail = buffer->last;
        if (tail != nullptr && tail->length < tail->capacity) {
            const std::int32_t avail = sub32(tail->capacity, tail->length);
            const std::int32_t take = avail > remaining ? remaining : avail;
            auto* const dst =
                const_cast<std::uint8_t*>(tail->data) + static_cast<std::size_t>(tail->length);
            if (hooks.copy_hooks.copy_bytes != nullptr) {
                hooks.copy_hooks.copy_bytes(
                    dst, src, static_cast<std::size_t>(take), hooks.copy_hooks.user_data);
            } else {
                std::memcpy(dst, src, static_cast<std::size_t>(take));
            }
            remaining = sub32(remaining, take);
            tail->length = add32(tail->length, take);
            buffer->length = add32(buffer->length, take);
            src += static_cast<std::size_t>(take);
        }

        if (remaining <= 0) {
            return 0;
        }

        AudioChunk* node = buffer->cached_head;
        if (node != nullptr) {
            buffer->cached_head = node->next;
            node->next = nullptr;
            node->length = 0;
            buffer->other[kAudioChunkBufferCachedCountIndex] -= 1u;
        } else {
            std::uint32_t chunk_cap = buffer->other[kAudioChunkBufferChunkSizeIndex];
            void* const raw_node = alloc_cache_block(sizeof(AudioChunk), hooks.cache_hooks);
            if (raw_node != nullptr) {
                node = static_cast<AudioChunk*>(raw_node);
                const std::uint32_t rem_u = static_cast<std::uint32_t>(remaining);
                if (rem_u > chunk_cap) {
                    chunk_cap = rem_u;
                }
                node->capacity = signed_word(chunk_cap);
                void* const payload =
                    alloc_cache_block(static_cast<std::size_t>(chunk_cap), hooks.cache_hooks);
                node->data = static_cast<const std::uint8_t*>(payload);
                if (payload == nullptr) {
                    free_cache_block(node, hooks.cache_hooks);
                    node = nullptr;
                } else {
                    node->length = 0;
                    node->next = nullptr;
                }
            }
        }

        if (node == nullptr) {
            return kAudioBufferAppendAllocFailureStatus;
        }

        if (buffer->last != nullptr) {
            buffer->last->next = node;
            buffer->last = node;
        } else {
            if (buffer->first == nullptr) {
                buffer->first = node;
            }
            buffer->last = node;
        }
    }
}

void audio_buffer_commit_consumed(AudioChunkBuffer* buffer,
                                  const AudioBufferCacheHooks& hooks) {
    if (buffer == nullptr) {
        return;
    }
    AudioChunk* node = buffer->first;
    while (node != nullptr) {
        const std::int32_t cursor = buffer->cursor;
        if (cursor < node->length) {
            break;
        }
        AudioChunk* const next = node->next;
        if (next == nullptr) {
            buffer->last = nullptr;
        }
        const std::int32_t node_len = node->length;
        buffer->other[kAudioChunkBufferCommittedBaseIndex] += static_cast<std::uint32_t>(node_len);
        buffer->cursor = sub32(cursor, node_len);
        buffer->length = sub32(buffer->length, node_len);
        if (buffer->other[kAudioChunkBufferCachedCountIndex] <
            buffer->other[kAudioChunkBufferCacheLimitIndex]) {
            node->next = buffer->cached_head;
            buffer->other[kAudioChunkBufferCachedCountIndex] += 1u;
            buffer->cached_head = node;
        } else {
            free_cache_block(const_cast<std::uint8_t*>(node->data), hooks);
            free_cache_block(node, hooks);
        }
        node = next;
    }
    buffer->first = node;
    buffer->saved_cursor = buffer->cursor;
}

std::int32_t audio_sample_rate_index(const DecodeFormatState* format_state,
                                     std::int32_t sample_rate,
                                     const AudioFormatTables& tables) {
    const std::int32_t* const rates =
        tables.sample_rates != nullptr ? tables.sample_rates : kDefaultSampleRates;
    for (std::int32_t i = 0; i < static_cast<std::int32_t>(kAudioSampleRateCount); ++i) {
        if (rates[i] == sample_rate) {
            return i;
        }
    }
    if (format_state != nullptr) {
        const std::int32_t custom_rate = signed_word(read_u32_le(&format_state->unknown_08[0]));
        if (custom_rate != 0 && custom_rate == sample_rate) {
            return static_cast<std::int32_t>(kAudioSampleRateCount);
        }
    }
    return -1;
}

std::int32_t audio_configuration_select(const AudioDecoder* decoder,
                                        AudioConfigurationRequest* config,
                                        std::int32_t encoding_begin,
                                        std::int32_t encoding_end,
                                        const AudioFormatTables& tables) {
    if (decoder == nullptr || config == nullptr) {
        return 0;
    }
    const std::int32_t channel_index = sub32(config->channels, 1);
    const std::int32_t rate_index =
        audio_sample_rate_index(&decoder->format_state, config->sample_rate, tables);
    if (rate_index < 0 || encoding_begin >= encoding_end) {
        return 0;
    }

    // Original address math: decoder + 0x6dc8 + 12 * (10 * (channels - 1) + rate_index) + enc.
    const std::int64_t row_base =
        (static_cast<std::int64_t>(channel_index) * 10 + static_cast<std::int64_t>(rate_index)) *
        static_cast<std::int64_t>(kAudioEncodingCount);
    const std::uint32_t* const encodings =
        tables.encoding_table != nullptr ? tables.encoding_table : kDefaultEncodingTable;

    for (std::int32_t enc = encoding_begin; enc < encoding_end; ++enc) {
        const std::int64_t table_offset = row_base + static_cast<std::int64_t>(enc);
        if (table_offset < 0 ||
            table_offset >= static_cast<std::int64_t>(sizeof(decoder->format_state.format_table))) {
            continue;
        }
        if (decoder->format_state.format_table[static_cast<std::size_t>(table_offset)] != 0u) {
            config->encoding = encodings[static_cast<std::size_t>(enc)];
            return 1;
        }
    }
    return 0;
}

int audio_callback_table_contains(std::uint32_t callback_address,
                                  const std::uint32_t* callback_table) {
    if (callback_table == nullptr) {
        return 0;
    }
    // 4 rows x 4 dwords = 16 entries (original VA 0x9eea10..0x9eea50).
    for (std::size_t row = 0u; row < 4u; ++row) {
        for (std::size_t col = 0u; col < 4u; ++col) {
            if (callback_table[row * 4u + col] == callback_address) {
                return 1;
            }
        }
    }
    return 0;
}

std::int32_t audio_selected_callback_validate(AudioDecoder* decoder,
                                              const AudioCallbackValidateHooks& hooks) {
    if (decoder == nullptr) {
        return -1;
    }
    std::uint32_t candidate = decoder->stereo_callback_address;
    if (candidate == kAudioSpecialCallbackAddress) {
        candidate = read_u32_le(&decoder->unknown_4BA4[0]);
    }
    const int found =
        hooks.table_contains != nullptr
            ? hooks.table_contains(candidate, hooks.user_data)
            : audio_callback_table_contains(candidate, hooks.callback_table);
    if (found != 0) {
        write_u32_le(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u], 1u);
        write_u32_le(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u], 1u);
        return 0;
    }
    if ((decoder->format_state.flags & 0x20u) == 0u && hooks.report_diagnostic != nullptr) {
        hooks.report_diagnostic(kAudioCallbackValidateDiagnosticLine, hooks.user_data);
    }
    decoder->last_error = kAudioInvalidCallbackStatus;
    return -1;
}

std::int32_t audio_decoder_init_callback_table(AudioDecoder* decoder,
                                               const AudioDecoderCallbackInitHooks& hooks) {
    if (decoder == nullptr) {
        return 0;
    }
    std::uint32_t copied[kAudioCallbackInitDwordCount]{};
    if (hooks.copy_table != nullptr) {
        hooks.copy_table(copied, hooks.source_table, hooks.user_data);
    } else if (hooks.source_table != nullptr) {
        std::memcpy(copied, hooks.source_table, sizeof(copied));
    }
    for (std::size_t i = 0u; i < kAudioCallbackInitDwordCount; ++i) {
        write_u32_le(&decoder->unknown_4BA4[i * 4u], copied[i]);
    }

    write_u32_le(&decoder->unknown_4BA4[0x4ca4u - 0x4ba4u], 1u);
    write_u32_le(&decoder->unknown_4BA4[0x4ca8u - 0x4ba4u], 1u);

    const std::uint32_t stored_first = read_u32_le(&decoder->unknown_4BA4[0]);
    const std::uint32_t reference_first =
        hooks.has_reference_first
            ? hooks.reference_first
            : (hooks.source_table != nullptr ? hooks.source_table[0] : 0u);
    if (stored_first != reference_first) {
        write_u32_le(&decoder->unknown_4BA4[0x4ba8u - 0x4ba4u], kAudioSpecialCallbackAddress);
        write_u32_le(&decoder->unknown_4BA4[0x4c68u - 0x4ba4u], kAudioFallbackCallback4c68);
        write_u32_le(&decoder->unknown_4BA4[0x4c28u - 0x4ba4u], kAudioFallbackCallback4c28);
    }

    if ((decoder->format_state.flags & 0x20u) == 0u &&
        decoder->format_state.format_id != 0 &&
        hooks.report_diagnostic != nullptr) {
        hooks.report_diagnostic(hooks.user_data);
    }
    return 1;
}

void audio_synthesis_window_initialize(const AudioDecoder* decoder,
                                       const AudioSynthesisWindowHooks& hooks) {
    if (decoder == nullptr || hooks.synthesis_window == nullptr || hooks.intwinbase == nullptr) {
        return;
    }
    double gain = read_f64(&decoder->unknown_4D50[0x4d68u - 0x4d50u]);
    if (gain < 0.0) {
        gain = read_f64(&decoder->unknown_6EB8[0]);
    }
    gain *= hooks.scale_constant;

    std::int32_t dst_index = 0; // ecx (float index)
    std::int32_t src_index = 0; // edi (0..255 forward, then 256..1 reverse)

    // Forward pass: edx = 0..255, reads intwinbase[0..255].
    for (std::int32_t step = 0; step < 0x100; ++step) {
        if (dst_index < 0x210) {
            const float value =
                static_cast<float>(static_cast<double>(hooks.intwinbase[src_index]) * gain);
            hooks.synthesis_window[dst_index] = value;
            hooks.synthesis_window[dst_index + 16] = value;
        }
        if ((step & 0x1f) == 0x1f) {
            dst_index -= 0x3ff;
        }
        if ((step & 0x3f) == 0x3f) {
            gain = toggle_f64_sign_bit(gain);
        }
        ++src_index;
        dst_index += 0x20;
    }

    // Reverse pass: edx = 256..511, reads intwinbase[256..1].
    for (std::int32_t step = 0x100; step < 0x200; ++step) {
        if (dst_index < 0x210) {
            const float value =
                static_cast<float>(static_cast<double>(hooks.intwinbase[src_index]) * gain);
            hooks.synthesis_window[dst_index] = value;
            hooks.synthesis_window[dst_index + 16] = value;
        }
        if ((step % 32) == 31) {
            dst_index -= 0x3ff;
        }
        if ((step % 64) == 63) {
            gain = toggle_f64_sign_bit(gain);
        }
        --src_index;
        dst_index += 0x20;
    }
}

float* audio_coefficient_row_generate(AudioDecoder* decoder,
                                      float* out_row,
                                      std::int32_t row_index,
                                      const AudioCoefficientRowHooks& hooks) {
    (void)decoder;
    if (out_row == nullptr) {
        return nullptr;
    }
    const double row_scale =
        hooks.row_scales != nullptr ? hooks.row_scales[row_index] : 1.0;
    std::int32_t exponent_num = 3;
    float* cursor = out_row;
    for (std::size_t i = 0u; i < kAudioCoefficientRowEntries; ++i) {
        const double exponent = static_cast<double>(exponent_num) / hooks.exponent_divisor;
        const double power =
            hooks.pow_fn != nullptr
                ? hooks.pow_fn(hooks.base, exponent, hooks.user_data)
                : std::pow(hooks.base, exponent);
        *cursor = static_cast<float>(power * row_scale);
        ++cursor;
        --exponent_num;
    }
    return cursor;
}

void audio_coefficient_rows_initialize(AudioDecoder* decoder,
                                       const AudioCoefficientRowsHooks& hooks) {
    if (decoder == nullptr) {
        return;
    }
    constexpr std::size_t kTableStartInUnknown2574 = 0x3098u - 0x2574u;
    for (std::int32_t row = 0; row < static_cast<std::int32_t>(kAudioCoefficientRowCount); ++row) {
        const std::size_t row_offset =
            kTableStartInUnknown2574 + static_cast<std::size_t>(row) * 0x100u;
        float row_buf[kAudioCoefficientRowStrideFloats]{};
        std::memcpy(row_buf, &decoder->unknown_2574[row_offset], sizeof(row_buf));

        float* const end_ptr =
            hooks.generate_row != nullptr
                ? hooks.generate_row(decoder, row_buf, row, hooks.user_data)
                : audio_coefficient_row_generate(decoder, row_buf, row, hooks.row_hooks);
        if (end_ptr != nullptr) {
            const std::uint32_t zero_bits = 0u;
            std::memcpy(end_ptr, &zero_bits, sizeof(zero_bits));
        }
        std::memcpy(&decoder->unknown_2574[row_offset], row_buf, sizeof(row_buf));
    }
}

bool decode_request_prepare(DecodeWorkerThread* worker,
                            const InlineNarrowText* path_text,
                            std::uint32_t request_value,
                            const DecodeRequestPrepareHooks& hooks) {
    if (worker == nullptr) {
        return false;
    }

    if (hooks.reset_text != nullptr) {
        hooks.reset_text(&worker->text, hooks.user_data);
    } else {
        worker->text.buffer[0] = 0u;
        worker->text.length = 0u;
    }

    void* const old_buf_3c =
        hooks.buffer_3c != nullptr
            ? *hooks.buffer_3c
            : reinterpret_cast<void*>(static_cast<std::uintptr_t>(worker->unknown_3c));
    void* const old_buf_44 =
        hooks.buffer_44 != nullptr
            ? *hooks.buffer_44
            : reinterpret_cast<void*>(static_cast<std::uintptr_t>(worker->unknown_44));
    if (hooks.delete_array != nullptr) {
        hooks.delete_array(old_buf_3c, hooks.user_data);
        hooks.delete_array(old_buf_44, hooks.user_data);
    } else {
        std::free(old_buf_3c);
        std::free(old_buf_44);
    }

    worker->unknown_3c = 0u;
    if (hooks.buffer_3c != nullptr) {
        *hooks.buffer_3c = nullptr;
    }
    worker->unknown_40 = 0u;
    worker->unknown_44 = 0u;
    if (hooks.buffer_44 != nullptr) {
        *hooks.buffer_44 = nullptr;
    }
    worker->unknown_48 = 0u;
    worker->unknown_4c[0] = 0u;
    worker->unknown_4c[0x100u] = 0u;

    if (&worker->text != path_text) {
        if (hooks.assign_text != nullptr) {
            hooks.assign_text(&worker->text, path_text, 0u, 0xffffffffu, hooks.user_data);
        } else if (path_text != nullptr) {
            worker->text = *path_text;
        }
    }

    worker->unknown_38 = request_value;

    const char* path_cstr = nullptr;
    if (worker->text.capacity < 16u) {
        path_cstr = reinterpret_cast<const char*>(worker->text.buffer);
    } else if (hooks.resolve_text_cstr != nullptr) {
        path_cstr = hooks.resolve_text_cstr(&worker->text, hooks.user_data);
    }

    DecodeRequestResource* resource = nullptr;
    if (hooks.open_resource != nullptr) {
        hooks.open_resource(path_cstr, 1u, &resource, hooks.user_data);
    }

    // EH state 0 begins immediately after open_resource; RAII guard matches 0x901770 unwind.
    RequestResourceGuard resource_guard{&resource, hooks.destroy_resource, hooks.user_data};
    if (resource == nullptr) {
        return false;
    }
    if (hooks.resource_is_valid == nullptr ||
        !hooks.resource_is_valid(resource, hooks.user_data)) {
        return false;
    }

    const std::uint32_t size =
        hooks.resource_size != nullptr ? hooks.resource_size(resource, hooks.user_data) : 0u;
    worker->unknown_48 = size;

    void* const raw_buf =
        hooks.allocate_array != nullptr
            ? hooks.allocate_array(static_cast<std::size_t>(size), hooks.user_data)
            : std::malloc(static_cast<std::size_t>(size));
    if (hooks.buffer_44 != nullptr) {
        *hooks.buffer_44 = raw_buf;
    }
    worker->unknown_44 = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(raw_buf) & 0xffffffffu);

    if (hooks.resource_read != nullptr) {
        hooks.resource_read(resource, raw_buf, size, hooks.user_data);
    }

    // Success path releases the local resource reference BEFORE signaling events.
    resource_guard.release();

    if (hooks.reset_event != nullptr) {
        (void)hooks.reset_event(worker->idle_event, hooks.user_data);
    }
    if (hooks.set_event != nullptr) {
        (void)hooks.set_event(worker->request_event, hooks.user_data);
    }
    return true;
}

bool decode_mp3_buffer(const std::uint8_t* input_data,
                       std::uint32_t input_size,
                       std::uint32_t target_sample_rate,
                       float** out_samples,
                       std::uint32_t* out_sample_count,
                       char* out_title,
                       char* out_artist,
                       const Mp3DecodeHooks& hooks) {
    std::uint32_t local_initialized = 0u;
    std::uint32_t* const initialized_flag =
        hooks.initialized_flag != nullptr ? hooks.initialized_flag : &local_initialized;

    if (*initialized_flag == 0u) {
        if (hooks.init_stage_1 != nullptr) {
            hooks.init_stage_1(hooks.user_data);
        }
        if (hooks.init_stage_2 != nullptr) {
            hooks.init_stage_2(hooks.user_data);
        }
        if (hooks.init_stage_3 != nullptr) {
            hooks.init_stage_3(hooks.user_data);
        }
        *initialized_flag = 1u;
    }

    auto cleanup_decoder = [&](AudioDecoder* decoder) {
        if (hooks.close_reset != nullptr) {
            (void)hooks.close_reset(decoder, hooks.user_data);
        } else {
            (void)audio_decoder_close_reset(decoder, hooks.close_hooks);
        }
        if (hooks.destroy_decoder != nullptr) {
            hooks.destroy_decoder(decoder, hooks.user_data);
        }
        if (hooks.free_decoder != nullptr) {
            hooks.free_decoder(decoder, hooks.user_data);
        } else {
            std::free(decoder);
        }
    };

    AudioDecoder* const decoder =
        hooks.create_decoder != nullptr
            ? hooks.create_decoder(*initialized_flag, hooks.user_data)
            : create_audio_decoder(nullptr, *initialized_flag, hooks.factory_hooks);
    if (decoder != nullptr) {
        if (hooks.close_reset != nullptr) {
            (void)hooks.close_reset(decoder, hooks.user_data);
        } else {
            (void)audio_decoder_close_reset(decoder, hooks.close_hooks);
        }
        decoder->backend_table_address = kAudioFeedBackendTableAddress;
        decoder->stream_flags = 0u;
        if (hooks.init_feed_backend != nullptr) {
            hooks.init_feed_backend(decoder, hooks.user_data);
        }
    }

    if (hooks.reset_format_state_fn != nullptr) {
        (void)hooks.reset_format_state_fn(decoder, hooks.user_data);
    } else {
        (void)reset_format_state(decoder, hooks.format_reset_hooks);
    }

    if (decoder == nullptr) {
        return false;
    }

    const std::int32_t fmt_err =
        hooks.configure_format != nullptr
            ? hooks.configure_format(decoder, target_sample_rate, hooks.user_data)
            : 0;
    if (fmt_err != 0) {
        decoder->last_error = fmt_err;
        cleanup_decoder(decoder);
        return false;
    }

    if (input_size != 0u) {
        if (input_data == nullptr) {
            decoder->last_error = kAudioNullFeedBufferStatus;
            cleanup_decoder(decoder);
            return false;
        }
        const std::int32_t feed_rc =
            hooks.append_buffer != nullptr
                ? hooks.append_buffer(
                      decoder, input_data, signed_word(input_size), hooks.user_data)
                : audio_stream_append_buffer(
                      decoder, input_data, signed_word(input_size), hooks.stream_append_hooks);
        if (feed_rc != 0) {
            cleanup_decoder(decoder);
            return false;
        }
        if (decoder->last_error == kAudioNeedMoreStatus) {
            decoder->last_error = 0;
        }
    }

    std::int32_t estimated =
        hooks.query_length != nullptr ? hooks.query_length(decoder, hooks.user_data) : 0;
    if (estimated < 0) {
        cleanup_decoder(decoder);
        return false;
    }
    if (estimated == 0) {
        estimated = signed_word(target_sample_rate * 0x3c0u);
    }

    std::uint32_t capacity = static_cast<std::uint32_t>(estimated);
    auto alloc_pcm = [&](std::size_t bytes) -> void* {
        if (hooks.allocate_array != nullptr) {
            return hooks.allocate_array(bytes, hooks.user_data);
        }
        return std::malloc(bytes);
    };
    auto delete_pcm = [&](void* block) {
        if (hooks.delete_array != nullptr) {
            hooks.delete_array(block, hooks.user_data);
        } else {
            std::free(block);
        }
    };
    auto copy_mem = [&](void* dst, const void* src, std::size_t bytes) {
        if (hooks.copy_bytes != nullptr) {
            hooks.copy_bytes(dst, src, bytes, hooks.user_data);
        } else if (bytes > 0u) {
            std::memcpy(dst, src, bytes);
        }
    };

    auto* pcm = static_cast<float*>(alloc_pcm(saturating_mul4_u32(capacity)));
    std::uint32_t total_samples = 0u;
    std::uint32_t chunk_bytes = 0u;

    for (;;) {
        const void* chunk_ptr = nullptr;
        const std::int32_t status =
            hooks.decode_chunk != nullptr
                ? hooks.decode_chunk(decoder, &chunk_ptr, &chunk_bytes, hooks.user_data)
                : 0;
        if (status == kNameStateInterruptedStatus) {
            chunk_bytes = 1u;
            continue;
        }
        if (status == 0) {
            const std::uint32_t new_total = total_samples + (chunk_bytes >> 2u);
            if (new_total > capacity) {
                const std::int32_t signed_cap = signed_word(capacity);
                capacity = static_cast<std::uint32_t>(add32(signed_cap, signed_cap / 5));
                auto* const grown = static_cast<float*>(alloc_pcm(saturating_mul4_u32(capacity)));
                copy_mem(grown, pcm, static_cast<std::size_t>(total_samples) << 2u);
                delete_pcm(pcm);
                pcm = grown;
            }
            copy_mem(pcm + total_samples, chunk_ptr, static_cast<std::size_t>(chunk_bytes));
            total_samples = new_total;
        }
        if (chunk_bytes == 0u) {
            break;
        }
    }

    AudioId3v1Metadata* id3v1 = nullptr;
    AudioId3v2Metadata* id3v2 = nullptr;
    if (hooks.get_id3 != nullptr) {
        (void)hooks.get_id3(decoder, &id3v1, &id3v2, hooks.user_data);
    }

    auto copy_tag = [&](char* dst, const char* src) {
        if (dst == nullptr || src == nullptr) {
            return;
        }
        if (hooks.copy_text != nullptr) {
            (void)hooks.copy_text(dst, src, kAudioId3CopyMaxBytes, hooks.user_data);
        } else {
            (void)copy_cstr_bounded(dst, src, kAudioId3CopyMaxBytes);
        }
    };

    if (id3v2 != nullptr && id3v2->title != nullptr) {
        copy_tag(out_title, reinterpret_cast<const char*>(id3v2->title->data));
        if (id3v2->artist != nullptr) {
            copy_tag(out_artist, reinterpret_cast<const char*>(id3v2->artist->data));
        }
    } else if (id3v1 != nullptr) {
        copy_tag(out_title, id3v1->title);
        copy_tag(out_artist, id3v1->artist);
    }

    if (out_samples != nullptr) {
        *out_samples = pcm;
    }
    if (out_sample_count != nullptr) {
        *out_sample_count = total_samples;
    }

    cleanup_decoder(decoder);
    return true;
}

bool decode_ogg_vorbis_buffer(const std::uint8_t* input_data,
                              std::uint32_t input_size,
                              std::uint32_t target_sample_rate,
                              float** out_samples,
                              std::uint32_t* out_sample_count,
                              const OggDecodeHooks& hooks) {
    OggMemoryStream stream{};
    stream.data = input_data;
    stream.size = input_size;
    stream.position = 0u;

    OggVorbisFileState vf{};
    const OggVorbisCallbackTable callbacks{};
    const std::int32_t open_rc =
        hooks.open_callbacks != nullptr
            ? hooks.open_callbacks(&stream, &vf, callbacks, hooks.user_data)
            : -1;
    if (open_rc < 0) {
        return false;
    }

    const OggVorbisInfo* info = vf.vi;
    if (vf.seekable != 0 && vf.links >= 3 && info != nullptr) {
        info = &vf.vi[vf.current_link];
    }
    const std::int32_t source_rate = info != nullptr ? info->rate : 1;

    const std::int64_t pcm_total =
        hooks.pcm_total != nullptr ? hooks.pcm_total(&vf, -1, hooks.user_data) : 0;

    // Exact IEEE-754 conversion sequence at 0x4f8b73..0x4f8b9a:
    // uint32 -> binary64 -> binary32, divided by float(source_rate), widened to binary64.
    const float target_f = static_cast<float>(static_cast<double>(target_sample_rate));
    const float source_f = static_cast<float>(source_rate);
    const double ratio = static_cast<double>(target_f / source_f);

    OggResamplerState* const resampler =
        hooks.resampler_open != nullptr ? hooks.resampler_open(ratio, hooks.user_data) : nullptr;

    const auto estimated_count = static_cast<std::int32_t>(static_cast<double>(pcm_total) * ratio);
    const std::uint32_t capacity = static_cast<std::uint32_t>(estimated_count);
    if (out_sample_count != nullptr) {
        *out_sample_count = capacity;
    }

    auto alloc_arr = [&](std::size_t bytes) -> void* {
        if (hooks.allocate_array != nullptr) {
            return hooks.allocate_array(bytes, hooks.user_data);
        }
        return std::malloc(bytes);
    };
    auto delete_arr = [&](void* block) {
        if (hooks.delete_array != nullptr) {
            hooks.delete_array(block, hooks.user_data);
        } else {
            std::free(block);
        }
    };
    auto free_mem = [&](void* block) {
        if (hooks.free_block != nullptr) {
            hooks.free_block(block, hooks.user_data);
        } else {
            std::free(block);
        }
    };
    auto copy_mem = [&](void* dst, const void* src, std::size_t bytes) {
        if (hooks.copy_bytes != nullptr) {
            hooks.copy_bytes(dst, src, bytes, hooks.user_data);
        } else if (bytes > 0u) {
            std::memcpy(dst, src, bytes);
        }
    };

    auto* const output_buf = static_cast<float*>(alloc_arr(saturating_mul4_u32(capacity)));
    if (out_samples != nullptr) {
        *out_samples = output_buf;
    }
    auto* const scratch_bytes = static_cast<std::uint8_t*>(alloc_arr(kOggScratchBufferBytes));
    auto* const scratch_floats = reinterpret_cast<float*>(scratch_bytes);

    std::uint32_t ping_pong = 0u;
    std::int32_t written = 0;
    std::int32_t leftover = 0;
    float* active_buf = scratch_floats;

    std::int32_t read_count =
        hooks.read_samples != nullptr
            ? hooks.read_samples(&vf, active_buf, kOggReadChunkSamples, hooks.user_data)
            : 0;

    std::int32_t in_used = 0;
    while (read_count > 0) {
        const std::int32_t remaining_out = sub32(signed_word(capacity), written);
        const std::int32_t produced =
            hooks.resampler_process != nullptr
                ? hooks.resampler_process(resampler,
                                          ratio,
                                          active_buf,
                                          add32(read_count, leftover),
                                          0,
                                          &in_used,
                                          output_buf + written,
                                          remaining_out,
                                          hooks.user_data)
                : 0;
        written = add32(written, produced);

        if (in_used < read_count) {
            leftover = sub32(read_count, in_used);
            ping_pong ^= 1u;
            float* const other_half = scratch_floats + (static_cast<std::size_t>(ping_pong) << 15u);
            copy_mem(other_half,
                     active_buf + in_used,
                     static_cast<std::size_t>(leftover) * sizeof(float));
        } else {
            leftover = 0;
        }

        active_buf = scratch_floats + (static_cast<std::size_t>(ping_pong) << 15u);
        read_count =
            hooks.read_samples != nullptr
                ? hooks.read_samples(
                      &vf, active_buf + leftover, sub32(kOggReadChunkSamples, leftover), hooks.user_data)
                : 0;
    }

    active_buf = scratch_floats + (static_cast<std::size_t>(ping_pong) << 15u);
    const std::int32_t flushed =
        hooks.resampler_process != nullptr
            ? hooks.resampler_process(resampler,
                                      ratio,
                                      active_buf,
                                      leftover,
                                      1,
                                      &in_used,
                                      output_buf + written,
                                      sub32(signed_word(capacity), written),
                                      hooks.user_data)
            : 0;
    if (out_sample_count != nullptr) {
        *out_sample_count = static_cast<std::uint32_t>(add32(written, flushed));
    }

    delete_arr(scratch_bytes);
    if (resampler != nullptr) {
        free_mem(resampler->field_2c);
        free_mem(resampler->field_40);
        free_mem(resampler->field_00);
        free_mem(resampler->field_04);
        free_mem(resampler);
    }
    if (hooks.ov_clear != nullptr) {
        hooks.ov_clear(&vf, hooks.user_data);
    }
    return true;
}

std::uint32_t decode_worker_dispatch(DecodeWorkerThread* worker,
                                     const DecodeWorkerDispatchHooks& hooks) {
    if (worker == nullptr) {
        return 0u;
    }

    auto ascii_stricmp = [](const char* lhs, const char* rhs) -> int {
        if (lhs == nullptr && rhs == nullptr) {
            return 0;
        }
        if (lhs == nullptr) {
            return -1;
        }
        if (rhs == nullptr) {
            return 1;
        }
        for (;;) {
            unsigned char ca = static_cast<unsigned char>(*lhs);
            unsigned char cb = static_cast<unsigned char>(*rhs);
            if (ca >= 'A' && ca <= 'Z') {
                ca = static_cast<unsigned char>(ca + ('a' - 'A'));
            }
            if (cb >= 'A' && cb <= 'Z') {
                cb = static_cast<unsigned char>(cb + ('a' - 'A'));
            }
            if (ca != cb) {
                return static_cast<int>(ca) - static_cast<int>(cb);
            }
            if (ca == 0u) {
                return 0;
            }
            ++lhs;
            ++rhs;
        }
    };

    auto cmp_ext = [&](const char* lhs, const char* rhs) -> int {
        if (hooks.stricmp_fn != nullptr) {
            return hooks.stricmp_fn(lhs, rhs, hooks.user_data);
        }
        return ascii_stricmp(lhs, rhs);
    };

    auto delete_arr = [&](void* block) {
        if (hooks.delete_array != nullptr) {
            hooks.delete_array(block, hooks.user_data);
        } else {
            std::free(block);
        }
    };

    if (hooks.wait_for_single_object != nullptr) {
        (void)hooks.wait_for_single_object(
            worker->request_event, kWaitInfiniteTimeout, hooks.user_data);
    }
    if (worker->stop != 0u) {
        return 0u;
    }

    for (;;) {
        const char* base = nullptr;
        if (worker->text.capacity < 16u) {
            base = reinterpret_cast<const char*>(worker->text.buffer);
        } else if (hooks.resolve_text_cstr != nullptr) {
            base = hooks.resolve_text_cstr(&worker->text, hooks.user_data);
        }

        bool found_dot = false;
        std::uint32_t dot_offset = 0xffffffffu;
        if (worker->text.length >= 1u && base != nullptr) {
            std::uint32_t pos = worker->text.length - 1u;
            for (;;) {
                if (base[pos] == '.') {
                    found_dot = true;
                    dot_offset = pos;
                    break;
                }
                if (pos == 0u) {
                    break;
                }
                --pos;
            }
        }

        if (found_dot && dot_offset != 0xffffffffu) {
            const char* const ext = base + dot_offset;
            enum class Format { kNone, kFlac, kMp3, kOgg };
            Format format = Format::kNone;

            // Exact original _stricmp order: ".flac", ".fla", ".mp3", ".ogg".
            if (cmp_ext(ext, kDecodeExtensionFlac) == 0 ||
                cmp_ext(ext, kDecodeExtensionFla) == 0) {
                format = Format::kFlac;
            } else if (cmp_ext(ext, kDecodeExtensionMp3) == 0) {
                format = Format::kMp3;
            } else if (cmp_ext(ext, kDecodeExtensionOgg) == 0) {
                format = Format::kOgg;
            }

            if (format != Format::kNone) {
                void* const input_raw = hooks.buffer_44 != nullptr ? *hooks.buffer_44 : nullptr;
                const auto* const input_data = static_cast<const std::uint8_t*>(input_raw);
                const std::uint32_t input_size = worker->unknown_48;
                float* out_samples =
                    hooks.buffer_3c != nullptr ? static_cast<float*>(*hooks.buffer_3c) : nullptr;
                float* const initial_out_samples = out_samples;
                char* const title_buf = reinterpret_cast<char*>(&worker->unknown_4c[0]);
                char* const artist_buf = reinterpret_cast<char*>(&worker->unknown_4c[0x100u]);

                bool decoded_ok = false;
                if (format == Format::kFlac) {
                    if (hooks.decode_flac != nullptr) {
                        decoded_ok = hooks.decode_flac(input_data,
                                                       input_size,
                                                       &worker->unknown_40,
                                                       &out_samples,
                                                       &worker->unknown_40,
                                                       title_buf,
                                                       &worker->unknown_40,
                                                       artist_buf,
                                                       &worker->unknown_40,
                                                       hooks.user_data);
                    }
                } else if (format == Format::kMp3) {
                    if (hooks.decode_mp3 != nullptr) {
                        decoded_ok = hooks.decode_mp3(input_data,
                                                      input_size,
                                                      worker->unknown_38,
                                                      &out_samples,
                                                      &worker->unknown_40,
                                                      title_buf,
                                                      &worker->unknown_40,
                                                      artist_buf,
                                                      &worker->unknown_40,
                                                      hooks.user_data);
                    } else {
                        decoded_ok = decode_mp3_buffer(input_data,
                                                       input_size,
                                                       worker->unknown_38,
                                                       &out_samples,
                                                       &worker->unknown_40,
                                                       title_buf,
                                                       artist_buf,
                                                       hooks.mp3_hooks);
                    }
                } else if (format == Format::kOgg) {
                    if (hooks.decode_ogg != nullptr) {
                        decoded_ok = hooks.decode_ogg(input_data,
                                                      input_size,
                                                      worker->unknown_38,
                                                      &out_samples,
                                                      &worker->unknown_40,
                                                      hooks.user_data);
                    } else {
                        decoded_ok = decode_ogg_vorbis_buffer(input_data,
                                                              input_size,
                                                              worker->unknown_38,
                                                              &out_samples,
                                                              &worker->unknown_40,
                                                              hooks.ogg_hooks);
                    }
                }

                if (out_samples != initial_out_samples) {
                    if (hooks.buffer_3c != nullptr) {
                        *hooks.buffer_3c = out_samples;
                    }
                    worker->unknown_3c = static_cast<std::uint32_t>(
                        reinterpret_cast<std::uintptr_t>(out_samples) & 0xffffffffu);
                }

                void* const in_to_delete =
                    hooks.buffer_44 != nullptr ? *hooks.buffer_44 : nullptr;
                delete_arr(in_to_delete);
                if (hooks.buffer_44 != nullptr) {
                    *hooks.buffer_44 = nullptr;
                }
                worker->unknown_44 = 0u;
                worker->unknown_48 = 0u;

                if (!decoded_ok) {
                    void* const out_to_delete =
                        hooks.buffer_3c != nullptr ? *hooks.buffer_3c : out_samples;
                    delete_arr(out_to_delete);
                    if (hooks.buffer_3c != nullptr) {
                        *hooks.buffer_3c = nullptr;
                    }
                    worker->unknown_3c = 0u;
                    worker->unknown_40 = 0u;
                }
            }
        }

        if (hooks.set_event != nullptr) {
            (void)hooks.set_event(worker->idle_event, hooks.user_data);
        }
        if (hooks.wait_for_single_object == nullptr) {
            break;
        }
        (void)hooks.wait_for_single_object(
            worker->request_event, kWaitInfiniteTimeout, hooks.user_data);
        if (worker->stop != 0u) {
            break;
        }
    }

    return 0u;
}

std::uint32_t page_header_stream_id_le32(const OggPageHeaderView* view) {
    if (view == nullptr || view->header == nullptr) {
        return 0u;
    }
    const std::uint8_t* const header = view->header;
    std::uint32_t value = header[17];
    value = (value << 8u) | header[16];
    value = (value << 8u) | header[15];
    return (value << 8u) | header[14];
}

// Original loop VA 0x4f91f0..0x4f9212 inside FLAC wrapper VA 0x4f9080,
// Decomp/recovered/flac-pcm/.
std::uint32_t flac_channel_zero(const std::int16_t* input,
                                std::uint32_t byte_count,
                                float* output) {
    const std::uint32_t words = byte_count >> 1u;
    std::uint32_t produced = 0u;
    for (std::uint32_t i = 0u; i < words; i += 2u) {
        output[produced++] = static_cast<float>(input[i]) * kFlacPcmScale;
    }
    return produced;
}

} // namespace rr::recovered::decode_worker
