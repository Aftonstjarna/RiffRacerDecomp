#include "decode_worker.hpp"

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

} // namespace rr::recovered::decode_worker
