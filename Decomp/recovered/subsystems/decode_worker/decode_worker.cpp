#include "decode_worker.hpp"

#include <cstring>

namespace rr::recovered::decode_worker {
namespace {

std::int32_t signed_word(std::uint32_t bits) {
    if (bits <= 0x7fffffffu) {
        return static_cast<std::int32_t>(bits);
    }
    return -1 - static_cast<std::int32_t>(~bits);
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

} // namespace rr::recovered::decode_worker
