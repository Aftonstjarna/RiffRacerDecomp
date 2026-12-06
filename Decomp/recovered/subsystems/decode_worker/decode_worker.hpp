#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer decode worker and
// audio decoder/stream/buffer/resample lifecycle.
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

inline constexpr std::uint32_t kDecodeWorkerActiveVtable = 0x009fbdf0u;
inline constexpr std::uint32_t kDecodeWorkerBaseVtable = 0x009fbe20u;
inline constexpr std::uint32_t kDecodeWorkerEntryAddress = 0x0048dc50u;
inline constexpr std::uint32_t kAudioBackendResetTableAddress = 0x00baf470u;
inline constexpr std::int32_t kStreamReadExactMismatchStatus = -10;
inline constexpr std::int32_t kStreamAppendDiagnosticLine = 0x301;
inline constexpr const char* kStreamAppendDiagnosticFormat =
    "\n[..\\SDK\\mpg123\\readers.c:%i] error: Failed to add buffer, return: %i\n";
inline constexpr std::uint32_t kResampleInitialPhaseQ15 = 0x4000u;
inline constexpr std::int32_t kResampleQ15Scale = 32768;
inline constexpr std::uint32_t kStreamFlagSuppressPositionAccounting = 0x08u;
inline constexpr std::uint32_t kStreamFlagAlternateInput = 0x40u;

/// Partial layout of the decode worker thread object (VAs 0x48d6e0, 0x48d7d0, 0x48d800).
/// unknown_4c[0] corresponds to +0x4c (primary text first byte) and
/// unknown_4c[0x100] corresponds to +0x14c (secondary text first byte).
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

static_assert(offsetof(DecodeWorkerThread, vtable_address) == 0x00, "vtable_address offset");
static_assert(offsetof(DecodeWorkerThread, priority) == 0x04, "priority offset");
static_assert(offsetof(DecodeWorkerThread, thread_handle) == 0x08, "thread_handle offset");
static_assert(offsetof(DecodeWorkerThread, thread_id) == 0x0c, "thread_id offset");
static_assert(offsetof(DecodeWorkerThread, unknown_10) == 0x10, "unknown_10 offset");
static_assert(offsetof(DecodeWorkerThread, request_event) == 0x14, "request_event offset");
static_assert(offsetof(DecodeWorkerThread, idle_event) == 0x18, "idle_event offset");
static_assert(offsetof(DecodeWorkerThread, stop) == 0x1c, "stop offset");
static_assert(offsetof(DecodeWorkerThread, text) == 0x20, "text offset");
static_assert(offsetof(DecodeWorkerThread, unknown_38) == 0x38, "unknown_38 offset");
static_assert(offsetof(DecodeWorkerThread, unknown_4c) == 0x4c, "unknown_4c offset");
static_assert(sizeof(DecodeWorkerThread) == 0x24c, "DecodeWorkerThread size");

struct WorkerThreadHooks {
    void (*cleanup)(DecodeWorkerThread* worker, void* user_data) = nullptr;
    void (*delete_object)(void* block, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct WorkerConstructHooks {
    std::uint32_t (*create_event)(void* security_attributes,
                                  int manual_reset,
                                  int initial_state,
                                  const char* name,
                                  void* user_data) = nullptr;
    std::uint32_t (*begin_thread)(void* security_attributes,
                                  std::uint32_t stack_size,
                                  std::uint32_t entry_address,
                                  DecodeWorkerThread* worker,
                                  std::uint32_t init_flags,
                                  std::uint32_t* out_thread_id,
                                  void* user_data) = nullptr;
    int (*set_thread_priority)(std::uint32_t thread_handle,
                               int priority,
                               void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct WorkerCleanupHooks {
    std::uint32_t (*wait_for_object)(std::uint32_t handle,
                                     std::uint32_t timeout_ms,
                                     void* user_data) = nullptr;
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    void (*delete_text_buffer)(void* block, void* user_data) = nullptr;
    std::int32_t (*close_handle)(std::uint32_t handle, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Embedded 32-bit-compatible ring/chunk buffer header inside AudioDecoder (+0x6D7C..+0x6DA3).
struct AudioBuffer32 {
    std::uint32_t head = 0;           // +0x00 (+0x6D7C)
    std::uint32_t tail = 0;           // +0x04 (+0x6D80)
    std::uint32_t buffered_bytes = 0; // +0x08 (+0x6D84)
    std::uint32_t position = 0;       // +0x0c (+0x6D88)
    std::uint32_t checkpoint = 0;     // +0x10 (+0x6D8C)
    std::uint32_t committed_base = 0; // +0x14 (+0x6D90)
    std::uint32_t unknown_18 = 0;     // +0x18 (+0x6D94)
    std::uint32_t recycle_limit = 0;  // +0x1c (+0x6D98)
    std::uint32_t recycled_count = 0; // +0x20 (+0x6D9C)
    std::uint32_t recycled = 0;       // +0x24 (+0x6DA0)
};

static_assert(offsetof(AudioBuffer32, position) == 0x0c, "AudioBuffer32 position offset");
static_assert(offsetof(AudioBuffer32, committed_base) == 0x14, "AudioBuffer32 committed_base offset");
static_assert(sizeof(AudioBuffer32) == 0x28, "AudioBuffer32 size");

/// Embedded format-selection state inside AudioDecoder (+0x6DA8..+0x6EB7).
struct DecodeFormatState {
    std::int32_t format_id = 0;         // +0x00 (+0x6DA8)
    std::uint32_t flags = 0;            // +0x04 (+0x6DAC)
    std::uint8_t unknown_08[0x0C]{};    // +0x08..+0x13 (+0x6DB0..+0x6DBB)
    std::uint32_t frame_count = 0;      // +0x14 (+0x6DBC)
    std::uint8_t unknown_18[0x08]{};    // +0x18..+0x1F (+0x6DC0..+0x6DC7)
    std::uint8_t format_table[0xF0]{};  // +0x20..+0x10F (+0x6DC8..+0x6EB7)
};

static_assert(offsetof(DecodeFormatState, frame_count) == 0x14,
              "DecodeFormatState frame_count offset");
static_assert(sizeof(DecodeFormatState) == 0x110, "DecodeFormatState size");

/// Unified 0x6FC8-byte AudioDecoder combining observed regions across decode,
/// stream, buffer, backend, metadata, frame, bitstream, unity-array, and resample routines.
struct AudioDecoder {
    std::uint8_t unknown_0000[0x0004]{};                 // +0x0000..+0x0003
    std::uint32_t state_0004 = 0;                        // +0x0004
    std::uint8_t unknown_0008[0x2448 - 0x0008]{};        // +0x0008..+0x2447
    std::uint32_t unity_word_2448 = 0;                   // +0x2448
    float unity_first[32]{};                             // +0x244C..+0x24CB
    float unity_second[32]{};                            // +0x24CC..+0x254B
    std::uint8_t saved_frame_bytes[0x24]{};              // +0x254C..+0x256F
    std::uint32_t frame_repeats = 0;                     // +0x2570
    std::uint8_t unknown_2574[0x4BA0 - 0x2574]{};        // +0x2574..+0x4B9F
    std::int32_t resample_step_q15 = 0;                  // +0x4BA0
    std::uint8_t unknown_4BA4[0x4CB4 - 0x4BA4]{};        // +0x4BA4..+0x4CB3
    std::uint32_t stereo_callback_address = 0;           // +0x4CB4
    std::uint8_t unknown_4CB8[0x4CE8 - 0x4CB8]{};        // +0x4CB8..+0x4CE7
    std::uint32_t frame_mode = 0;                        // +0x4CE8
    std::int32_t resample_chunk_input_limit = 0;         // +0x4CEC
    std::uint8_t unknown_4CF0[0x4CF4 - 0x4CF0]{};        // +0x4CF0..+0x4CF3
    std::uint32_t frame_read_prefix = 0;                 // +0x4CF4
    std::uint8_t unknown_4CF8[0x4D4C - 0x4CF8]{};        // +0x4CF8..+0x4D4B
    std::uint32_t bitstream_bit_offset = 0;              // +0x4D4C
    std::uint8_t unknown_4D50[0x4DA0 - 0x4D50]{};        // +0x4D50..+0x4D9F (32-bit cursor at +0x4D50)
    std::uint32_t frame_copy_size = 0;                   // +0x4DA0
    std::uint8_t unknown_4DA4[0x6CD8 - 0x4DA4]{};        // +0x4DA4..+0x6CD7 (32-bit buffered at +0x6CA8)
    std::uint32_t state_6cd8 = 0;                        // +0x6CD8
    std::uint32_t state_6cdc = 0;                        // +0x6CDC
    std::uint32_t state_6ce0 = 0;                        // +0x6CE0
    std::uint32_t state_6ce4 = 0;                        // +0x6CE4
    std::uint8_t unknown_6CE8[0x6D00 - 0x6CE8]{};        // +0x6CE8..+0x6CFF
    std::uint32_t state_6d00 = 0;                        // +0x6D00
    std::uint32_t state_6d04 = 0;                        // +0x6D04
    std::uint32_t state_6d08 = 0;                        // +0x6D08
    std::uint8_t unknown_6D0C[0x6D38 - 0x6D0C]{};        // +0x6D0C..+0x6D37
    std::uint32_t frame_prefix = 0;                      // +0x6D38
    std::uint32_t backend_table_address = 0;             // +0x6D3C
    std::int32_t state_6d40 = 0;                         // +0x6D40
    std::uint32_t cached_position = 0;                   // +0x6D44
    std::uint8_t unknown_6D48[0x6D50 - 0x6D48]{};        // +0x6D48..+0x6D4F
    std::uint32_t stream_flags = 0;                      // +0x6D50
    std::uint8_t unknown_6D54[0x6D7C - 0x6D54]{};        // +0x6D54..+0x6D7B
    AudioBuffer32 buffer{};                              // +0x6D7C..+0x6DA3
    std::uint8_t unknown_6DA4[0x6DA8 - 0x6DA4]{};        // +0x6DA4..+0x6DA7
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
static_assert(offsetof(AudioDecoder, unity_word_2448) == 0x2448, "unity_word_2448 offset");
static_assert(offsetof(AudioDecoder, unity_first) == 0x244C, "unity_first offset");
static_assert(offsetof(AudioDecoder, unity_second) == 0x24CC, "unity_second offset");
static_assert(offsetof(AudioDecoder, saved_frame_bytes) == 0x254C, "saved_frame_bytes offset");
static_assert(offsetof(AudioDecoder, frame_repeats) == 0x2570, "frame_repeats offset");
static_assert(offsetof(AudioDecoder, resample_step_q15) == 0x4BA0, "resample_step_q15 offset");
static_assert(offsetof(AudioDecoder, stereo_callback_address) == 0x4CB4, "stereo_callback_address offset");
static_assert(offsetof(AudioDecoder, frame_mode) == 0x4CE8, "frame_mode offset");
static_assert(offsetof(AudioDecoder, resample_chunk_input_limit) == 0x4CEC, "resample_chunk_input_limit offset");
static_assert(offsetof(AudioDecoder, frame_read_prefix) == 0x4CF4, "frame_read_prefix offset");
static_assert(offsetof(AudioDecoder, bitstream_bit_offset) == 0x4D4C, "bitstream_bit_offset offset");
static_assert(offsetof(AudioDecoder, frame_copy_size) == 0x4DA0, "frame_copy_size offset");
static_assert(offsetof(AudioDecoder, state_6cd8) == 0x6CD8, "state_6cd8 offset");
static_assert(offsetof(AudioDecoder, state_6cdc) == 0x6CDC, "state_6cdc offset");
static_assert(offsetof(AudioDecoder, state_6ce0) == 0x6CE0, "state_6ce0 offset");
static_assert(offsetof(AudioDecoder, state_6ce4) == 0x6CE4, "state_6ce4 offset");
static_assert(offsetof(AudioDecoder, state_6d00) == 0x6D00, "state_6d00 offset");
static_assert(offsetof(AudioDecoder, state_6d04) == 0x6D04, "state_6d04 offset");
static_assert(offsetof(AudioDecoder, state_6d08) == 0x6D08, "state_6d08 offset");
static_assert(offsetof(AudioDecoder, frame_prefix) == 0x6D38, "frame_prefix offset");
static_assert(offsetof(AudioDecoder, backend_table_address) == 0x6D3C, "backend_table_address offset");
static_assert(offsetof(AudioDecoder, state_6d40) == 0x6D40, "state_6d40 offset");
static_assert(offsetof(AudioDecoder, cached_position) == 0x6D44, "cached_position offset");
static_assert(offsetof(AudioDecoder, stream_flags) == 0x6D50, "stream_flags offset");
static_assert(offsetof(AudioDecoder, buffer) == 0x6D7C, "buffer offset");
static_assert(offsetof(AudioDecoder, format_state) == 0x6DA8, "format_state offset");
static_assert(offsetof(AudioDecoder, last_error) == 0x6ED8, "last_error offset");
static_assert(offsetof(AudioDecoder, created) == 0x6EDC, "created offset");
static_assert(offsetof(AudioDecoder, metadata_state) == 0x6EE8, "metadata_state offset");
static_assert(offsetof(AudioDecoder, name_storage) == 0x6EEC, "name_storage offset");
static_assert(offsetof(AudioDecoder, state_6f6c) == 0x6F6C, "state_6f6c offset");
static_assert(offsetof(AudioDecoder, metadata_structure) == 0x6F70, "metadata_structure offset");
static_assert(sizeof(AudioDecoder) == 0x6FC8, "AudioDecoder size");

/// Portable view of the memory-stream callback context (VAs 0x55dd50, 0x55dd90).
/// Original 32-bit offsets: data at +0x2c, length at +0x30, position at +0x34.
struct AudioMemoryState {
    std::uint8_t opaque[0x2c]{};
    const std::uint8_t* data = nullptr;
    std::uint32_t length = 0;
    std::uint32_t position = 0;
};

struct AudioMemoryReadHooks {
    void* (*copy_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Linked chunk node for buffered audio stream reads (VA 0x58e0d0).
/// Original 32-bit layout: data (+0x00), length (+0x04), capacity (+0x08), next (+0x0c).
struct AudioChunk {
    const std::uint8_t* data = nullptr;
    std::int32_t length = 0;
    std::int32_t capacity = 0;
    AudioChunk* next = nullptr;
};

/// Portable native-pointer view of the embedded chunk buffer at AudioDecoder +0x6D7C
/// (VAs 0x58e0d0, 0x58e2a0).
struct AudioChunkBuffer {
    AudioChunk* first = nullptr;
    AudioChunk* last = nullptr;
    std::int32_t length = 0;
    std::int32_t cursor = 0;
    std::int32_t saved_cursor = 0;
    std::uint32_t other[5]{};
};

/// Portable wrapper embedding AudioChunkBuffer for buffered exact-read callbacks
/// (VA 0x58e2a0; original 32-bit AudioDecoder places buffer at +0x6D7C).
struct BufferedAudioStream {
    std::uint8_t opaque_prefix[0x6D7C]{};
    AudioChunkBuffer buffer{};
};
static_assert(sizeof(void*) != 4 || offsetof(BufferedAudioStream, buffer) == 0x6D7C,
              "BufferedAudioStream 32-bit buffer offset");

struct AudioBufferCopyHooks {
    void* (*copy_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct BufferedReadExactHooks {
    std::int32_t (*read_range)(AudioChunkBuffer* buffer,
                               void* destination,
                               std::int32_t count,
                               void* user_data) = nullptr;
    AudioBufferCopyHooks copy_hooks{};
    void* user_data = nullptr;
};

using AudioInputBackendReadFn = std::int32_t (*)(void* context,
                                                 void* buffer,
                                                 std::int32_t count,
                                                 void* user_data);

struct AudioInputDispatchHooks {
    void* default_context = nullptr;                  // original +0x6D48
    void* alternate_context = nullptr;                // original +0x6D4C
    AudioInputBackendReadFn alternate_read = nullptr; // original +0x6D64 (nullable)
    AudioInputBackendReadFn default_read = nullptr;   // original +0x6D70
    void* user_data = nullptr;
};

using AudioInputReadFn = std::int32_t (*)(AudioDecoder* decoder,
                                          void* buffer,
                                          std::int32_t count,
                                          void* user_data);

struct AudioInputReadLoopHooks {
    AudioInputReadFn read = nullptr; // original +0x6D58
    AudioInputReadFn (*resolve_read)(const AudioDecoder* decoder, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable native-pointer bitstream cursor state (original AudioDecoder
/// +0x4D4C bit_offset and +0x4D50 cursor, VA 0x58eab0).
struct AudioBitstreamState {
    std::uint32_t bit_offset = 0;
    const std::uint8_t* cursor = nullptr;
};

/// Hooks and native-pointer bindings for buffered audio frame reuse (VA 0x58f4a0).
struct AudioFrameReuseHooks {
    std::uint8_t* buffered = nullptr;        // original AudioDecoder +0x6CA8
    AudioBitstreamState* bitstream = nullptr; // optional native cursor synced with +0x4D4C/+0x4D50
    void* (*copy_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    std::uint32_t (*read16)(AudioDecoder* decoder,
                            AudioBitstreamState* bitstream,
                            void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable audio frame-index table (VA 0x5960b0; original x86 24-byte layout).
struct AudioIndex {
    std::uint32_t* entries = nullptr;  // original +0x00
    std::uint32_t stride = 0;          // original +0x04
    std::uint32_t covered_units = 0;   // original +0x08 (count * stride mod 2^32)
    std::uint32_t capacity = 0;        // original +0x0C
    std::uint32_t count = 0;           // original +0x10
    std::uint32_t growth = 0;          // original +0x14 (untouched by compaction)
};
static_assert(sizeof(void*) != 4 || sizeof(AudioIndex) == 24, "AudioIndex 32-bit size");
static_assert(sizeof(void*) != 4 || offsetof(AudioIndex, count) == 16, "AudioIndex 32-bit count offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioIndex, growth) == 20, "AudioIndex 32-bit growth offset");

/// Packed 32-byte metadata state record (VA 0x58b2c0), preserving byte +7.
#pragma pack(push, 1)
struct AudioMetadataState {
    std::uint16_t field_00 = 0;
    std::uint8_t field_02 = 0;
    std::uint32_t field_03 = 0;
    std::uint8_t preserved_07 = 0;
    std::uint32_t field_08 = 0;
    std::uint32_t field_0c = 0;
    std::uint32_t field_10 = 0;
    std::uint32_t field_14 = 0;
    std::uint32_t field_18 = 0;
    std::uint32_t field_1c = 0;
};
#pragma pack(pop)

static_assert(offsetof(AudioMetadataState, field_03) == 3, "AudioMetadataState field_03 offset");
static_assert(offsetof(AudioMetadataState, preserved_07) == 7, "AudioMetadataState preserved_07 offset");
static_assert(offsetof(AudioMetadataState, field_08) == 8, "AudioMetadataState field_08 offset");
static_assert(offsetof(AudioMetadataState, field_14) == 20, "AudioMetadataState field_14 offset");
static_assert(sizeof(AudioMetadataState) == 32, "AudioMetadataState size");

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

struct AudioStreamCommitHooks {
    void (*commit_consumed)(AudioBuffer32* buffer, void* user_data) = nullptr;
    void* user_data = nullptr;
};

using StreamReadFn = std::int32_t (*)(AudioDecoder* decoder,
                                      void* destination,
                                      std::uint32_t count,
                                      void* user_data);

struct AudioStreamReadHooks {
    StreamReadFn read = nullptr;
    StreamReadFn (*resolve_read)(std::uint32_t backend_table_address, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AudioStreamAppendHooks {
    std::int32_t (*append)(AudioBuffer32* buffer,
                           const void* source,
                           std::int32_t count,
                           void* user_data) = nullptr;
    void (*report_diagnostic)(const char* format,
                              std::int32_t line,
                              std::int32_t result,
                              void* user_data) = nullptr;
    void* user_data = nullptr;
};

using StereoChannelCallbackFn = std::uint32_t (*)(std::uint32_t input,
                                                  std::uint32_t channel,
                                                  AudioDecoder* decoder,
                                                  std::uint32_t lane,
                                                  void* user_data);

struct AudioStereoBridgeHooks {
    StereoChannelCallbackFn callback = nullptr;
    StereoChannelCallbackFn (*resolve_callback)(std::uint32_t callback_address,
                                                void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// DecodeWorkerThread scalar deleting destructor (original VA 0x48d7d0).
DecodeWorkerThread* scalar_deleting_destructor(DecodeWorkerThread* worker,
                                               std::uint32_t flags,
                                               const WorkerThreadHooks& hooks);

/// Initializes DecodeWorkerThread fields, creates request/idle events, spawns
/// worker thread at kDecodeWorkerEntryAddress, and sets priority (original VA 0x48d6e0).
DecodeWorkerThread* construct_decode_worker(DecodeWorkerThread* worker,
                                            const WorkerConstructHooks& hooks);

/// Shuts down DecodeWorkerThread, frees heap-backed text when capacity >= 16,
/// resets SSO text, transitions vtable, and closes thread handle (original VA 0x48d800).
void cleanup_decode_worker(DecodeWorkerThread* worker,
                           const WorkerCleanupHooks& hooks);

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

/// Memory-backed stream seek callback (original VA 0x55dd90): updates position
/// for origins 0 (set), 1 (cur), 2 (end) modulo 2^32, returning new position.
std::uint32_t audio_memory_seek_callback(AudioMemoryState* state,
                                         std::int32_t displacement,
                                         std::int32_t origin);

/// Memory-backed stream read callback (original VA 0x55dd50): copies bounded
/// bytes from state->data + state->position and advances position after copying.
std::uint32_t audio_memory_read_callback(AudioMemoryState* state,
                                         void* destination,
                                         std::uint32_t requested,
                                         const AudioMemoryReadHooks& hooks = {});

/// Resets AudioDecoder backend table identity (0x00baf470), stream_flags,
/// buffer accounting fields (+0x6d7c..+0x6d90), and state_6d40 = -1 (original VA 0x58e6f0).
void audio_backend_reset(AudioDecoder* decoder);

/// Invokes buffer commit dependency and stores/returns modulo-2^32
/// committed_base + position into cached_position (original VA 0x58e3d0).
std::uint32_t audio_stream_commit_position(AudioDecoder* decoder,
                                           const AudioStreamCommitHooks& hooks);

/// Queries cached_position, refreshing from buffer.committed_base + buffer.position
/// when stream_flags bit 3 (0x08) is set (original VA 0x58dc90).
std::uint32_t audio_stream_query_position(AudioDecoder* decoder);

/// Calls stream backend read once and preserves result if unsignedly equal to
/// count, otherwise returns kStreamReadExactMismatchStatus (-10) (original VA 0x58dc60).
std::int32_t audio_stream_read_exact(AudioDecoder* decoder,
                                     void* destination,
                                     std::uint32_t count,
                                     const AudioStreamReadHooks& hooks);

/// Reads 1 byte via stream backend read; preserves -10, maps other non-1 counts
/// to 0, and shifts byte into *accumulator on 1 (original VA 0x58dad0).
std::int32_t audio_stream_shift_byte(AudioDecoder* decoder,
                                     std::uint32_t* accumulator,
                                     const AudioStreamReadHooks& hooks);

/// Appends source bytes to decoder->buffer via hook, returning 0 on success or
/// logging (unless format_state.flags & 0x20) and returning -1 on failure (original VA 0x58e250).
std::int32_t audio_stream_append_buffer(AudioDecoder* decoder,
                                        const void* source,
                                        std::int32_t count,
                                        const AudioStreamAppendHooks& hooks);

/// Zeroes AudioMetadataState fields except preserved_07 at +7 (original VA 0x58b2c0).
void initialize_metadata_state(AudioMetadataState* state);

/// Clears AudioDecoder metadata flag at +0x6f70 and 14 32-bit words at
/// +0x6f74..+0x6fab while preserving bytes +0x6f71..+0x6f73 (original VA 0x58b220).
void clear_decoder_metadata(AudioDecoder* decoder);

/// Invokes selected stereo callback twice for channels/lanes (0, 0) and (1, 1),
/// reloading after the first call, and returns the modulo-2^32 sum (original VA 0x58e7a0).
std::uint32_t audio_stereo_callback_bridge(std::uint32_t first_input,
                                           std::uint32_t second_input,
                                           AudioDecoder* decoder,
                                           const AudioStereoBridgeHooks& hooks);

/// Computes Q15 resampler output sample count over chunks up to
/// resample_chunk_input_limit starting at phase 0x4000 (original VA 0x5909e0).
std::int32_t audio_resample_output_count(const AudioDecoder* decoder,
                                         std::int32_t input_count);

/// Rewinds (amount >= 0) or advances (amount < 0) AudioDecoder::buffer.position
/// with x86 32-bit wraparound and normalized 0 / -1 status (original VA 0x58e330).
std::int32_t audio_buffer_adjust_position(AudioDecoder* decoder, std::int32_t amount);

/// Advances AudioDecoder::buffer.position by nonnegative amount, restoring checkpoint
/// and returning -10 on insufficient bytes or returning raw position / base+position
/// (original VA 0x58e2d0).
std::int32_t audio_buffer_advance_position(AudioDecoder* decoder, std::int32_t amount);

/// Reads up to count bytes across a linked AudioChunkBuffer chain, restoring
/// saved_cursor and returning -10 when (length - cursor) < count (original VA 0x58e0d0).
std::int32_t audio_buffer_read_range(AudioChunkBuffer* buffer,
                                     void* destination,
                                     std::int32_t count,
                                     const AudioBufferCopyHooks& hooks = {});

/// Invokes audio_buffer_read_range (or hook override) on stream->buffer; preserves
/// negative results and exact counts, mapping short reads to -1 without rollback
/// (original VA 0x58e2a0).
std::int32_t audio_buffered_read_exact_callback(BufferedAudioStream* stream,
                                                void* destination,
                                                std::int32_t count,
                                                const BufferedReadExactHooks& hooks = {});

/// Dispatches an audio input read to alternate_read (when stream_flags & 0x40,
/// returning -1 if missing) or default_read (original VA 0x58d830).
std::int32_t audio_input_read_dispatch(AudioDecoder* decoder,
                                       void* buffer,
                                       std::int32_t count,
                                       const AudioInputDispatchHooks& hooks);

/// Accumulating input read loop invoking the active reader callback until count
/// bytes are read, EOF (0), or error (< 0 -> -1), updating cached_position when
/// stream_flags bit 0x08 is clear (original VA 0x58d880).
std::int32_t audio_input_read_loop(AudioDecoder* decoder,
                                   void* buffer,
                                   std::int32_t count,
                                   const AudioInputReadLoopHooks& hooks);

/// Reads 16 shifted big-endian bits from a 3-byte window at state->cursor and
/// advances bit_offset and cursor using x86 SAR-by-3 semantics (original VA 0x58eab0).
std::uint32_t audio_bitstream_read16(AudioBitstreamState* state);

/// Pure scalar MPEG audio frame header plausibility predicate: 11 sync bits,
/// nonzero layer, bitrate index != 15, sample-rate index != 3 (original VA 0x58eb00).
int audio_frame_header_plausible(std::uint32_t header);

/// Pure scalar MPEG audio frame header compatibility predicate: equality under
/// mask 0xfffe0c00 and agreement on mono mode (bits 7..6 == 3) (original VA 0x58f460).
int audio_frame_headers_compatible(std::uint32_t first, std::uint32_t second);

/// Reuses a buffered audio frame when format_state.frame_count and frame_repeats
/// permit, resetting flags/bitstream, copying saved_frame_bytes in mode 3, and
/// optionally reading a 16-bit prefix (original VA 0x58f4a0).
int audio_frame_reuse_buffered(AudioDecoder* decoder,
                               const AudioFrameReuseHooks& hooks = {});

/// Clears unity_word_2448 (+0x2448) and initializes unity_second (+0x24CC) and
/// unity_first (+0x244C) to 1.0f in the observed second-before-first store order
/// (original VA 0x58a120).
void audio_unity_arrays_initialize(AudioDecoder* decoder);

/// Compacts even-indexed AudioIndex entries when count >= 2, doubling stride,
/// halving count, and recomputing covered_units modulo 2^32 (original VA 0x5960b0).
void audio_index_compact_even(AudioIndex* index);

/// Iterates Q15 resample phase from 0x4000 for count > 0 steps using wrapped
/// 32-bit increment (resample_step_q15 * resample_chunk_input_limit) and signed
/// remainder modulo 32768 (original VA 0x5908d0).
std::int32_t audio_resample_phase_at_count(const AudioDecoder* decoder,
                                           std::int32_t count);

} // namespace rr::recovered::decode_worker
