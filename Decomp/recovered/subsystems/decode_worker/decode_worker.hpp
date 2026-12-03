#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer decode worker and
// audio decoder lifecycle (VAs 0x48d7d0, 0x55be40, 0x55c360, 0x55cff0, and 0x55c910).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::decode_worker {

inline constexpr std::int32_t kAudioUnavailableStatus = 0x18;
inline constexpr std::int32_t kFormatUnavailableStatus = 0x19;
inline constexpr std::int32_t kNameStateInsufficientBufferStatus = 0x0e;
inline constexpr std::int32_t kNameStateInterruptedStatus = -11;
inline constexpr std::uint32_t kDecodeWorkerCreatedFlag = 1u;
inline constexpr const char* kDisablingFormatsNote = "Note: Disabling all formats.\n";

/// Partial layout of the decode worker thread object (VA 0x48d7d0).
struct DecodeWorkerThread {
    std::uint32_t vtable_address = 0; // +0x00
    std::uint32_t priority = 0;       // +0x04
    std::uint32_t thread_handle = 0;  // +0x08
    std::uint32_t thread_id = 0;      // +0x0c
    std::uint8_t unknown_10 = 0;      // +0x10
    std::uint8_t unknown_11[3]{};     // +0x11..+0x13
    std::uint32_t request_event = 0;  // +0x14
    std::uint32_t idle_event = 0;     // +0x18
    std::uint8_t stop = 0;            // +0x1c
    std::uint8_t unknown_1d[3]{};     // +0x1d..+0x1f
    InlineNarrowText text{};          // +0x20..+0x37
    std::uint32_t unknown_38 = 0;     // +0x38
    std::uint32_t unknown_3c = 0;     // +0x3c
    std::uint32_t unknown_40 = 0;     // +0x40
    std::uint32_t unknown_44 = 0;     // +0x44
    std::uint32_t unknown_48 = 0;     // +0x48
    std::uint8_t unknown_4c[0x200]{}; // +0x4c..+0x24b
};

static_assert(offsetof(DecodeWorkerThread, thread_handle) == 0x08, "thread_handle offset");
static_assert(offsetof(DecodeWorkerThread, request_event) == 0x14, "request_event offset");
static_assert(offsetof(DecodeWorkerThread, idle_event) == 0x18, "idle_event offset");
static_assert(offsetof(DecodeWorkerThread, stop) == 0x1c, "stop offset");
static_assert(offsetof(DecodeWorkerThread, text) == 0x20, "text offset");
static_assert(sizeof(DecodeWorkerThread) == 0x24c, "DecodeWorkerThread size");

struct WorkerThreadHooks {
    void (*cleanup)(DecodeWorkerThread* worker, void* user_data) = nullptr;
    void (*delete_object)(void* block, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Embedded format-selection state inside AudioDecoder (+0x6DA8..+0x6EB7).
struct DecodeFormatState {
    std::int32_t format_id = 0;
    std::uint32_t flags = 0;
    std::uint8_t unknown_08[0x18]{};
    std::uint8_t format_table[0xF0]{};
};

static_assert(sizeof(DecodeFormatState) == 0x110, "DecodeFormatState size");

/// Unified 0x6FC8-byte AudioDecoder combining observed regions from
/// VAs 0x55be40, 0x55c360, 0x55cff0, and 0x55c910.
struct AudioDecoder {
    std::uint8_t unknown_0000[0x0004]{};                 // +0x0000..+0x0003
    std::uint32_t state_0004 = 0;                        // +0x0004
    std::uint8_t unknown_0008[0x6CD8 - 0x0008]{};        // +0x0008..+0x6CD7
    std::uint32_t state_6cd8 = 0;                        // +0x6CD8
    std::uint32_t state_6cdc = 0;                        // +0x6CDC
    std::uint32_t state_6ce0 = 0;                        // +0x6CE0
    std::uint32_t state_6ce4 = 0;                        // +0x6CE4
    std::uint8_t unknown_6CE8[0x6D00 - 0x6CE8]{};        // +0x6CE8..+0x6CFF
    std::uint32_t state_6d00 = 0;                        // +0x6D00
    std::uint32_t state_6d04 = 0;                        // +0x6D04
    std::uint32_t state_6d08 = 0;                        // +0x6D08
    std::uint8_t unknown_6D0C[0x6D50 - 0x6D0C]{};        // +0x6D0C..+0x6D4F
    std::uint32_t stream_flags = 0;                      // +0x6D50
    std::uint8_t unknown_6D54[0x6DA8 - 0x6D54]{};
    DecodeFormatState format_state{};                    // +0x6DA8..+0x6EB7
    std::uint8_t unknown_6EB8[0x6ED8 - 0x6EB8]{};
    std::int32_t last_error = 0;                         // +0x6ED8
    std::uint32_t created = 0;                           // +0x6EDC
    std::uint8_t unknown_6EE0[0x6EE8 - 0x6EE0]{};
    std::uint32_t metadata_state = 0;                    // +0x6EE8
    std::uint8_t name_storage[0x6F6C - 0x6EEC]{};        // +0x6EEC..+0x6F6B
    std::uint32_t state_6f6c = 0;                        // +0x6F6C
    std::uint8_t metadata_structure[0x6FC8 - 0x6F70]{};  // +0x6F70..+0x6FC7
};

static_assert(offsetof(AudioDecoder, state_0004) == 0x0004, "state_0004 offset");
static_assert(offsetof(AudioDecoder, state_6cd8) == 0x6CD8, "state_6cd8 offset");
static_assert(offsetof(AudioDecoder, state_6cdc) == 0x6CDC, "state_6cdc offset");
static_assert(offsetof(AudioDecoder, state_6ce0) == 0x6CE0, "state_6ce0 offset");
static_assert(offsetof(AudioDecoder, state_6ce4) == 0x6CE4, "state_6ce4 offset");
static_assert(offsetof(AudioDecoder, state_6d00) == 0x6D00, "state_6d00 offset");
static_assert(offsetof(AudioDecoder, state_6d04) == 0x6D04, "state_6d04 offset");
static_assert(offsetof(AudioDecoder, state_6d08) == 0x6D08, "state_6d08 offset");
static_assert(offsetof(AudioDecoder, stream_flags) == 0x6D50, "stream_flags offset");
static_assert(offsetof(AudioDecoder, format_state) == 0x6DA8, "format_state offset");
static_assert(offsetof(AudioDecoder, last_error) == 0x6ED8, "last_error offset");
static_assert(offsetof(AudioDecoder, created) == 0x6EDC, "created offset");
static_assert(offsetof(AudioDecoder, metadata_state) == 0x6EE8, "metadata_state offset");
static_assert(offsetof(AudioDecoder, name_storage) == 0x6EEC, "name_storage offset");
static_assert(offsetof(AudioDecoder, state_6f6c) == 0x6F6C, "state_6f6c offset");
static_assert(offsetof(AudioDecoder, metadata_structure) == 0x6F70, "metadata_structure offset");
static_assert(sizeof(AudioDecoder) == 0x6FC8, "AudioDecoder size");

struct DecoderFactoryHooks {
    AudioDecoder* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* block, void* user_data) = nullptr;
    void (*construct)(AudioDecoder* decoder, void* context, void* user_data) = nullptr;
    int (*initialize)(AudioDecoder* decoder, void* user_data) = nullptr;
    void (*destroy)(AudioDecoder* decoder, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct DecoderResetHooks {
    void (*report_note)(const char* message, void* user_data) = nullptr;
    void (*clear_table)(void* dst, int value, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct NameBufferHooks {
    void (*decode_metadata_names)(AudioDecoder* decoder, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct NameStateUpdateHooks {
    std::int32_t (*step_state)(AudioDecoder* decoder, void* user_data) = nullptr;
    void (*prepare_output)(AudioDecoder* decoder, void* user_data) = nullptr;
    void (*finalize_state)(AudioDecoder* decoder, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// DecodeWorkerThread scalar deleting destructor (original VA 0x48d7d0).
DecodeWorkerThread* scalar_deleting_destructor(DecodeWorkerThread* worker,
                                               std::uint32_t flags,
                                               const WorkerThreadHooks& hooks);

/// Allocates, constructs, and initializes a 0x6FC8-byte AudioDecoder when
/// ready_flag is nonzero (original VA 0x55be40).
AudioDecoder* create_audio_decoder(void* context,
                                   std::uint32_t ready_flag,
                                   const DecoderFactoryHooks& hooks);

/// Resets format_table and emits note when unmuted and format_id >= 3
/// (original VA 0x55cff0).
int reset_format_state(AudioDecoder* decoder, const DecoderResetHooks& hooks);

/// Publishes primary name storage and metadata structure pointers after
/// lazy tag refresh (original VA 0x55c910).
std::int32_t get_name_buffers(AudioDecoder* decoder,
                              void** primary,
                              void** metadata_out,
                              const NameBufferHooks& hooks);

/// Drives AudioDecoder name/frame state update loop (original VA 0x55c360),
/// publishing updated state_6cdc and state_6ce0 outputs on success.
std::int32_t update_name_state(AudioDecoder* decoder,
                               std::uint32_t* out_primary,
                               std::uint32_t* out_secondary,
                               const NameStateUpdateHooks& hooks);

/// Shared fallback callback for audio dispatch slots (original VA 0x58e5b0,
/// RVA 0x18e5b0): sets last_error = kAudioUnavailableStatus (0x18) and returns -1.
std::int32_t audio_unavailable_callback(AudioDecoder* decoder);

} // namespace rr::recovered::decode_worker
