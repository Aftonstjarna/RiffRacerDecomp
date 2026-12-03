#include "decode_worker.hpp"

#include <cstring>

namespace rr::recovered::decode_worker {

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

} // namespace rr::recovered::decode_worker
