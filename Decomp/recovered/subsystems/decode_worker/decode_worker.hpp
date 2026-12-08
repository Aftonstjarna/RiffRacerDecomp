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
inline constexpr std::uint32_t kAudioCallbackBackendTableAddress = 0x00baf4a0u;
inline constexpr std::uint32_t kAudioDecoderInternalBufferOffset = 0x5d28u;
inline constexpr std::uint32_t kAudioFlag24BitOutput = 0x4000u;
inline constexpr std::int32_t kStreamReadExactMismatchStatus = -10;
inline constexpr std::int32_t kStreamAppendDiagnosticLine = 0x301;
inline constexpr const char* kStreamAppendDiagnosticFormat =
    "\n[..\\SDK\\mpg123\\readers.c:%i] error: Failed to add buffer, return: %i\n";
inline constexpr std::uint32_t kResampleInitialPhaseQ15 = 0x4000u;
inline constexpr std::int32_t kResampleQ15Scale = 32768;
inline constexpr std::uint32_t kStreamFlagSuppressPositionAccounting = 0x08u;
inline constexpr std::uint32_t kStreamFlagAlternateInput = 0x40u;
inline constexpr std::int32_t kAudioBufferAppendAllocFailureStatus = -2;
inline constexpr double kAudioDecoderDefaultOutscale = -1.0; // Game.exe VA 0xa068d8
inline constexpr std::uint32_t kAudioFeedBackendTableAddress = 0x00baf500u;
inline constexpr std::uint32_t kAudioSpecialCallbackAddress = 0x005ae540u;
inline constexpr std::uint32_t kAudioFallbackCallback4c68 = 0x005ae660u;
inline constexpr std::uint32_t kAudioFallbackCallback4c28 = 0x005ae750u;
inline constexpr std::int32_t kAudioInvalidCallbackStatus = 0x25;
inline constexpr std::int32_t kAudioNullFeedBufferStatus = 0x1f;
inline constexpr std::int32_t kAudioNeedMoreStatus = 0x12;
inline constexpr std::int32_t kAudioCallbackValidateDiagnosticLine = 0x149;
inline constexpr std::size_t kAudioSampleRateCount = 9u;
inline constexpr std::size_t kAudioEncodingCount = 12u;
inline constexpr std::size_t kAudioCallbackTableEntries = 16u;
inline constexpr std::size_t kAudioCallbackInitDwordCount = 64u;
inline constexpr std::size_t kAudioSynthesisWindowBaseCount = 257u;
inline constexpr std::size_t kAudioSynthesisWindowFloatCount = 544u;
inline constexpr std::size_t kAudioCoefficientRowCount = 27u;
inline constexpr std::size_t kAudioCoefficientRowEntries = 63u;
inline constexpr std::size_t kAudioCoefficientRowStrideFloats = 64u;
inline constexpr std::size_t kAudioId3CopyMaxBytes = 0x100u;
inline constexpr std::uint32_t kOggMemoryReadCallbackAddress = 0x004f8ff0u;
inline constexpr std::uint32_t kOggMemorySeekCallbackAddress = 0x004f9030u;
inline constexpr std::uint32_t kOggMemoryCloseCallbackAddress = 0x00000000u;
inline constexpr std::uint32_t kOggMemoryTellCallbackAddress = 0x004f9070u;
inline constexpr std::size_t kOggScratchBufferBytes = 0x40000u;
inline constexpr std::int32_t kOggReadChunkSamples = 0x8000;
inline constexpr std::uint32_t kWaitInfiniteTimeout = 0xffffffffu;
inline constexpr const char* kDecodeExtensionFlac = ".flac"; // Game.exe VA 0x9fbe0c
inline constexpr const char* kDecodeExtensionFla = ".fla";   // Game.exe VA 0x9fbe14
inline constexpr const char* kDecodeExtensionMp3 = ".mp3";   // Game.exe VA 0x9fbdfc
inline constexpr const char* kDecodeExtensionOgg = ".ogg";   // Game.exe VA 0x9fbe04
/// Exact binary32 scale constant at Game.exe VA 0xa06428 (`0x38000000` = 1.0f / 32768.0f)
/// used by the FLAC wrapper PCM conversion loop (VA 0x4f91f0..0x4f9212).
inline constexpr float kFlacPcmScale = 1.0f / 32768.0f;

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
    std::uint8_t decode_buffer_0008[0x2400]{};           // +0x0008..+0x2407
    std::uint32_t state_2408 = 0;                        // +0x2408
    std::uint32_t state_240c = 0;                        // +0x240C
    std::uint8_t unknown_2410[0x2430 - 0x2410]{};        // +0x2410..+0x242F
    std::uint32_t external_buffer_addr_2430 = 0;         // +0x2430
    std::uint32_t external_buffer_size_2434 = 0;         // +0x2434
    std::uint8_t unknown_2438[0x2448 - 0x2438]{};        // +0x2438..+0x2447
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
    std::uint8_t unknown_4CF8[0x4D40 - 0x4CF8]{};        // +0x4CF8..+0x4D3F
    std::uint32_t heap_buffer_addr_4d40 = 0;             // +0x4D40
    std::uint8_t unknown_4D44[0x4D4C - 0x4D44]{};        // +0x4D44..+0x4D4B
    std::uint32_t bitstream_bit_offset = 0;              // +0x4D4C
    std::uint8_t unknown_4D50[0x4DA0 - 0x4D50]{};        // +0x4D50..+0x4D9F (32-bit cursor at +0x4D50)
    std::uint32_t frame_copy_size = 0;                   // +0x4DA0
    std::uint32_t state_4da4 = 0;                        // +0x4DA4
    std::uint8_t decode_buffer_4da8[0x1F00]{};           // +0x4DA8..+0x6CA7 (+0x5D28 at [0xF80])
    std::uint32_t buffered_ptr_6ca8 = 0;                 // +0x6CA8
    std::uint32_t buffered_ptr_6cac = 0;                 // +0x6CAC
    std::uint32_t state_6cb0 = 0;                        // +0x6CB0
    std::uint8_t unknown_6CB4[0x6CC4 - 0x6CB4]{};        // +0x6CB4..+0x6CC3
    std::uint32_t state_6cc4 = 0;                        // +0x6CC4
    std::uint32_t state_6cc8 = 0;                        // +0x6CC8
    std::uint32_t unknown_6ccc = 0;                      // +0x6CCC
    std::uint32_t state_6cd0 = 0;                        // +0x6CD0
    std::uint32_t unknown_6cd4 = 0;                      // +0x6CD4
    std::uint32_t state_6cd8 = 0;                        // +0x6CD8
    std::uint32_t state_6cdc = 0;                        // +0x6CDC
    std::uint32_t state_6ce0 = 0;                        // +0x6CE0
    std::uint32_t state_6ce4 = 0;                        // +0x6CE4
    std::uint32_t unknown_6ce8 = 0;                      // +0x6CE8
    std::uint32_t output_flags = 0;                      // +0x6CEC
    std::uint32_t output_ordinary_factor = 0;            // +0x6CF0
    std::uint32_t output_common_factor = 0;              // +0x6CF4
    std::uint32_t state_6cf8 = 0;                        // +0x6CF8
    std::uint32_t unknown_6cfc = 0;                      // +0x6CFC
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
static_assert(offsetof(AudioDecoder, decode_buffer_0008) == 0x0008, "decode_buffer_0008 offset");
static_assert(offsetof(AudioDecoder, state_2408) == 0x2408, "state_2408 offset");
static_assert(offsetof(AudioDecoder, state_240c) == 0x240C, "state_240c offset");
static_assert(offsetof(AudioDecoder, external_buffer_addr_2430) == 0x2430, "external_buffer_addr_2430 offset");
static_assert(offsetof(AudioDecoder, external_buffer_size_2434) == 0x2434, "external_buffer_size_2434 offset");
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
static_assert(offsetof(AudioDecoder, heap_buffer_addr_4d40) == 0x4D40, "heap_buffer_addr_4d40 offset");
static_assert(offsetof(AudioDecoder, bitstream_bit_offset) == 0x4D4C, "bitstream_bit_offset offset");
static_assert(offsetof(AudioDecoder, frame_copy_size) == 0x4DA0, "frame_copy_size offset");
static_assert(offsetof(AudioDecoder, state_4da4) == 0x4DA4, "state_4da4 offset");
static_assert(offsetof(AudioDecoder, decode_buffer_4da8) == 0x4DA8, "decode_buffer_4da8 offset");
static_assert(offsetof(AudioDecoder, buffered_ptr_6ca8) == 0x6CA8, "buffered_ptr_6ca8 offset");
static_assert(offsetof(AudioDecoder, buffered_ptr_6cac) == 0x6CAC, "buffered_ptr_6cac offset");
static_assert(offsetof(AudioDecoder, state_6cb0) == 0x6CB0, "state_6cb0 offset");
static_assert(offsetof(AudioDecoder, state_6cc4) == 0x6CC4, "state_6cc4 offset");
static_assert(offsetof(AudioDecoder, state_6cc8) == 0x6CC8, "state_6cc8 offset");
static_assert(offsetof(AudioDecoder, state_6cd0) == 0x6CD0, "state_6cd0 offset");
static_assert(offsetof(AudioDecoder, state_6cd8) == 0x6CD8, "state_6cd8 offset");
static_assert(offsetof(AudioDecoder, state_6cdc) == 0x6CDC, "state_6cdc offset");
static_assert(offsetof(AudioDecoder, state_6ce0) == 0x6CE0, "state_6ce0 offset");
static_assert(offsetof(AudioDecoder, state_6ce4) == 0x6CE4, "state_6ce4 offset");
static_assert(offsetof(AudioDecoder, output_flags) == 0x6CEC, "output_flags offset");
static_assert(offsetof(AudioDecoder, output_ordinary_factor) == 0x6CF0, "output_ordinary_factor offset");
static_assert(offsetof(AudioDecoder, output_common_factor) == 0x6CF4, "output_common_factor offset");
static_assert(offsetof(AudioDecoder, state_6cf8) == 0x6CF8, "state_6cf8 offset");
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
/// (VAs 0x58de70, 0x58deb0, 0x58df50, 0x58e0d0, 0x58e1f0, 0x58e2a0).
/// other[0..4] correspond to +0x14 (committed_base), +0x18 (chunk_size),
/// +0x1C (cache_limit), +0x20 (cached_count), and +0x24 (raw 32-bit recycled).
inline constexpr std::size_t kAudioChunkBufferCommittedBaseIndex = 0;
inline constexpr std::size_t kAudioChunkBufferChunkSizeIndex = 1;
inline constexpr std::size_t kAudioChunkBufferCacheLimitIndex = 2;
inline constexpr std::size_t kAudioChunkBufferCachedCountIndex = 3;
inline constexpr std::size_t kAudioChunkBufferRecycledRawIndex = 4;

struct AudioChunkBuffer {
    AudioChunk* first = nullptr;
    AudioChunk* last = nullptr;
    std::int32_t length = 0;
    std::int32_t cursor = 0;
    std::int32_t saved_cursor = 0;
    std::uint32_t other[5]{};
    AudioChunk* cached_head = nullptr;
};

/// Portable view of the output byte buffer subobject at AudioDecoder +0x6CD8
/// (VA 0x55d1c0, source-916).
struct AudioByteBuffer {
    std::uint8_t* data = nullptr; // original +0x00 (+0x6CD8)
    std::uint32_t unknown_04 = 0; // original +0x04 (+0x6CDC)
    std::uint32_t size = 0;       // original +0x08 (+0x6CE0)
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

/// Portable 3-word growable audio metadata/string buffer (VA 0x5ae020; original 32-bit 12 bytes).
struct AudioStorage {
    std::uint8_t* data = nullptr; // original +0x00
    std::uint32_t size = 0;       // original +0x04
    std::uint32_t fill = 0;       // original +0x08
};
static_assert(sizeof(void*) != 4 || sizeof(AudioStorage) == 12, "AudioStorage 32-bit size");
static_assert(sizeof(void*) != 4 || offsetof(AudioStorage, size) == 4,
              "AudioStorage 32-bit size offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioStorage, fill) == 8,
              "AudioStorage 32-bit fill offset");

/// Portable 32-byte-equivalent ID3 text/comment/extra metadata record (VAs 0x58b300,
/// 0x58b3c0, 0x58b510, 0x58b640). Preserves byte +7 on append and dispose.
struct AudioRecord32 {
    std::uint16_t field_00 = 0;    // original +0x00..+0x01
    std::uint8_t field_02 = 0;     // original +0x02
    std::uint8_t field_03[4]{};    // original +0x03..+0x06
    std::uint8_t preserved_07 = 0; // original +0x07 (untouched by append/dispose)
    AudioStorage first{};          // original +0x08..+0x13
    AudioStorage second{};         // original +0x14..+0x1f
};
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord32, preserved_07) == 7,
              "AudioRecord32 32-bit preserved_07 offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord32, first) == 0x08,
              "AudioRecord32 32-bit first offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord32, second) == 0x14,
              "AudioRecord32 32-bit second offset");
static_assert(sizeof(void*) != 4 || sizeof(AudioRecord32) == 32, "AudioRecord32 32-bit size");

/// Portable 36-byte-equivalent ID3 picture metadata record (VAs 0x58b360,
/// 0x58b460, 0x58b5a0, 0x58b6b0). Preserves bytes +1..+3 on append and dispose.
struct AudioRecord36 {
    std::uint8_t field_00 = 0;      // original +0x00
    std::uint8_t preserved_01[3]{}; // original +0x01..+0x03 (untouched by append/dispose)
    AudioStorage first{};           // original +0x04..+0x0f
    AudioStorage second{};          // original +0x10..+0x1b
    std::uint32_t data_size = 0;    // original +0x1c
    std::uint8_t* data = nullptr;   // original +0x20
};
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord36, first) == 0x04,
              "AudioRecord36 32-bit first offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord36, second) == 0x10,
              "AudioRecord36 32-bit second offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord36, data_size) == 0x1c,
              "AudioRecord36 32-bit data_size offset");
static_assert(sizeof(void*) != 4 || offsetof(AudioRecord36, data) == 0x20,
              "AudioRecord36 32-bit data offset");
static_assert(sizeof(void*) != 4 || sizeof(AudioRecord36) == 36, "AudioRecord36 32-bit size");

/// Portable native-pointer metadata arrays corresponding to AudioDecoder
/// +0x6f8c..+0x6fab (pictures +0x6fa4, comments +0x6f8c, extras +0x6f9c, texts +0x6f94).
struct AudioDecoderMetadataArrays {
    AudioRecord36* pictures = nullptr;
    std::uint32_t picture_count = 0;
    AudioRecord32* comments = nullptr;
    std::uint32_t comment_count = 0;
    AudioRecord32* extras = nullptr;
    std::uint32_t extra_count = 0;
    AudioRecord32* texts = nullptr;
    std::uint32_t text_count = 0;
};

struct AudioAllocatorHooks {
    void* (*allocate_block)(std::size_t bytes, void* user_data) = nullptr;
    void* (*reallocate_block)(void* block, std::size_t bytes, void* user_data) = nullptr;
    void (*free_block)(void* block, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AudioRecord32RemoveHooks {
    void (*dispose_record)(AudioRecord32* record, void* user_data) = nullptr;
    AudioAllocatorHooks allocator_hooks{};
    void* user_data = nullptr;
};

struct AudioRecord36RemoveHooks {
    void (*dispose_record)(AudioRecord36* record, void* user_data) = nullptr;
    AudioAllocatorHooks allocator_hooks{};
    void* user_data = nullptr;
};

struct AudioDecoderResetStreamHooks {
    void (*backend_reset)(AudioDecoder* decoder, void* user_data) = nullptr;
    void (*clear_record36_array)(AudioRecord36** records,
                                 std::uint32_t* count,
                                 void* user_data) = nullptr;
    void (*clear_record32_array)(AudioRecord32** records,
                                 std::uint32_t* count,
                                 void* user_data) = nullptr;
    void (*clear_metadata)(AudioDecoder* decoder, void* user_data) = nullptr;
    AudioDecoderMetadataArrays* metadata_arrays = nullptr;
    AudioAllocatorHooks allocator_hooks{};
    void* user_data = nullptr;
};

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

struct AudioDecoderResetBuffersHooks {
    void* external_buffer = nullptr;          // portable native pointer for +0x2430
    std::uint32_t self_address_32 = 0;        // optional 32-bit base for +0x6CA8/+0x6CAC
    std::uint8_t** out_buffered_6ca8 = nullptr; // optional native pointer synced to +0x5D28
    std::uint8_t** out_buffered_6cac = nullptr; // optional native pointer synced to +0x5D28
    void* (*fill_memory)(void* dst, int value, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AudioDecoderResetStateHooks {
    std::int32_t (*reset_buffers)(AudioDecoder* decoder, void* user_data) = nullptr;
    AudioDecoderResetBuffersHooks reset_buffers_hooks{};
    void (*reset_stream)(AudioDecoder* decoder, void* user_data) = nullptr;
    void** heap_buffer_4d40 = nullptr; // optional portable native pointer paired with +0x4D40
    void (*free_block)(void* block, void* user_data) = nullptr;
    void* user_data = nullptr;
    AudioDecoderResetStreamHooks reset_stream_hooks{};
};

using AudioCloseCallbackFn = void (*)(AudioDecoder* decoder, void* user_data);

struct AudioDecoderCloseHooks {
    AudioCloseCallbackFn close_callback = nullptr; // original backend_table[+4]
    AudioCloseCallbackFn (*resolve_close_callback)(std::uint32_t backend_table_address,
                                                   void* user_data) = nullptr;
    std::int32_t (*reset_state)(AudioDecoder* decoder, void* user_data) = nullptr;
    AudioDecoderResetStateHooks reset_state_hooks{};
    void* user_data = nullptr;
};

struct AudioBufferCacheHooks {
    void* (*allocate_block)(std::size_t bytes, void* user_data) = nullptr;
    void (*free_block)(void* block, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AudioBufferResetHooks {
    AudioBufferCacheHooks cache_hooks{};
    std::int32_t (*rebalance_cache)(AudioChunkBuffer* buffer, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AudioBufferAppendHooks {
    AudioBufferCacheHooks cache_hooks{};
    AudioBufferCopyHooks copy_hooks{};
};

struct AudioBufferedBackendInitHooks {
    AudioChunkBuffer* chunk_buffer = nullptr; // optional portable chunk buffer synced with decoder->buffer
    AudioBufferCacheHooks cache_hooks{};
    std::int32_t (*rebalance_cache)(AudioBuffer32* buffer, void* user_data) = nullptr;
    void* user_data = nullptr;
};

using AudioBackendInitFn = std::int32_t (*)(AudioDecoder* decoder, void* user_data);

struct AudioCallbackBackendSelectHooks {
    AudioBackendInitFn init_backend = nullptr; // original backend_table[0] (0x00baf4a0)
    AudioBackendInitFn (*resolve_init_backend)(std::uint32_t backend_table_address,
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

/// Compacts bytes 1, 2, 3 of each complete 4-byte group in place inside
/// AudioByteBuffer (AudioDecoder +0x6CD8) and replaces size with bytes written
/// (original VA 0x55d1c0, source-916; completes buffer-*).
void buffer_pack_high_three_bytes(AudioByteBuffer* buffer);

/// Computes wrapping 32-bit product for AudioDecoder output format sizing:
/// (output_common_factor * multiplier) << 2 when output_flags & 0x4000 is set,
/// else output_common_factor * output_ordinary_factor * multiplier
/// (original VA 0x55d190, source-914).
std::uint32_t audio_flag_selected_product(const AudioDecoder* decoder,
                                          std::uint32_t multiplier);

/// Resets AudioDecoder internal/external decode buffers, buffered pointers at
/// +0x6CA8/+0x6CAC (+0x5D28), first 0x22 bytes of saved_frame_bytes, and state
/// words (+0x2408/+0x240C/+0x4DA4/+0x6CB0/+0x6CE0) (original VA 0x58a410).
std::int32_t audio_decoder_reset_buffers(AudioDecoder* decoder,
                                         const AudioDecoderResetBuffersHooks& hooks = {});

/// Resets AudioDecoder buffers and stream, frees optional heap allocation at
/// +0x4D40, clears +0x6CD0/+0x6CC8, and sets +0x6CC4 = 1 (original VA 0x58a500).
std::int32_t audio_decoder_reset_state(AudioDecoder* decoder,
                                       const AudioDecoderResetStateHooks& hooks = {});

/// Invokes optional backend close callback, clears format/active fields
/// (+0x6CEC/+0x6CF8/+0x6CF4/+0x0004) when state_0004 != 0, and resets decoder
/// state via audio_decoder_reset_state (original VA 0x55c990).
std::int32_t audio_decoder_close_reset(AudioDecoder* decoder,
                                       const AudioDecoderCloseHooks& hooks = {});

/// Walks AudioChunkBuffer::cached_head freeing each node's payload then node,
/// and clears cached_count (+0x20) and cached_head (+0x24) (original VA 0x58de70).
void audio_buffer_dispose_cached(AudioChunkBuffer* buffer,
                                 const AudioBufferCacheHooks& hooks = {});

/// Trims or grows AudioChunkBuffer::cached_head to match unsigned cache_limit
/// (+0x1C), allocating AudioChunk nodes and chunk_size (+0x18) buffers; returns
/// 0 on success or -1 on allocation failure (original VA 0x58deb0).
std::int32_t audio_buffer_rebalance_cache(AudioChunkBuffer* buffer,
                                          const AudioBufferCacheHooks& hooks = {});

/// Drains active AudioChunkBuffer::first nodes into the cache (up to unsigned
/// cache_limit) or frees excess nodes, calls audio_buffer_rebalance_cache, and
/// zeroes active pointers/counts/committed_base while returning rebalance status
/// (original VA 0x58df50).
std::int32_t audio_buffer_reset(AudioChunkBuffer* buffer,
                                const AudioBufferResetHooks& hooks = {});

/// Resets active fields (+0x00..+0x14) of AudioDecoder::buffer while preserving
/// cache settings (+0x18..+0x24), invokes cache rebalance (ignoring its return),
/// sets stream_flags |= 0x08, zeroes state_6d40/cached_position, and returns 0
/// (original VA 0x58e1f0).
std::int32_t audio_buffered_backend_initialize(AudioDecoder* decoder,
                                               const AudioBufferedBackendInitHooks& hooks = {});

/// Selects the callback reader backend (0x00baf4a0), stores state_6d40 = -1,
/// default handle -1 (+0x6D48), alternate handle (+0x6D4C), stream_flags = 0x40,
/// invokes backend_table[0], and normalizes result to 0 (>= 0) or -1 (< 0)
/// (original VA 0x58e750).
std::int32_t audio_callback_backend_select(AudioDecoder* decoder,
                                           std::uint32_t handle,
                                           const AudioCallbackBackendSelectHooks& hooks = {});

/// Resizes an AudioStorage buffer: new_size == 0 frees data when size != 0 and
/// zeroes {data, size, fill}; matching size returns 1 without reallocation;
/// otherwise malloc/reallocs and updates {data, size} preserving fill (original VA 0x5ae020).
int audio_storage_resize(AudioStorage* storage,
                         std::uint32_t new_size,
                         const AudioAllocatorHooks& hooks = {});

/// Frees second.data (+0x14) then first.data (+0x08) when non-null and zeroes
/// both AudioStorage subrecords, leaving +0x00..+0x07 untouched (original VA 0x58b300).
void audio_record32_dispose_buffers(AudioRecord32* record,
                                    const AudioAllocatorHooks& hooks = {});

/// Disposes every element in *records[0..*count-1], unconditionally passes
/// *records to free, and clears *records = nullptr and *count = 0 (original VA 0x58b3c0).
void audio_record32_array_clear(AudioRecord32** records,
                                std::uint32_t* count,
                                const AudioAllocatorHooks& hooks = {});

/// Grows *records by one AudioRecord32 via malloc/realloc, increments *count,
/// initializes all fields except preserved_07 (+0x07), and returns the new
/// element or nullptr on allocation failure (original VA 0x58b510).
AudioRecord32* audio_record32_append(AudioRecord32** records,
                                     std::uint32_t* count,
                                     const AudioAllocatorHooks& hooks = {});

/// Disposes the final element of *records when *count >= 1, then frees and clears
/// the array when *count <= 1 or shrinks via realloc/malloc and decrements *count
/// (original VA 0x58b640).
void audio_record32_remove_last(AudioRecord32** records,
                                std::uint32_t* count,
                                const AudioRecord32RemoveHooks& hooks = {});

/// Frees second.data (+0x10), zeroes second, frees first.data (+0x04), zeroes
/// first, and frees data (+0x20) if non-null without clearing data/data_size
/// (original VA 0x58b360).
void audio_record36_dispose_buffers(AudioRecord36* record,
                                    const AudioAllocatorHooks& hooks = {});

/// Disposes every AudioRecord36 element in *records[0..*count-1], unconditionally
/// passes *records to free, and clears *records = nullptr and *count = 0
/// (original VA 0x58b460).
void audio_record36_array_clear(AudioRecord36** records,
                                std::uint32_t* count,
                                const AudioAllocatorHooks& hooks = {});

/// Grows *records by one AudioRecord36 via malloc/realloc, increments *count,
/// initializes all fields except preserved_01 (+0x01..+0x03), and returns the new
/// element or nullptr on allocation failure (original VA 0x58b5a0).
AudioRecord36* audio_record36_append(AudioRecord36** records,
                                     std::uint32_t* count,
                                     const AudioAllocatorHooks& hooks = {});

/// Disposes the final element of *records when *count >= 1, then frees and clears
/// the array when *count <= 1 or shrinks via realloc/malloc and decrements *count
/// (original VA 0x58b6b0).
void audio_record36_remove_last(AudioRecord36** records,
                                std::uint32_t* count,
                                const AudioRecord36RemoveHooks& hooks = {});

/// Resets AudioDecoder stream/frame/gain/gapless state, invokes audio_backend_reset,
/// clears picture/comment/extra/text metadata arrays in original order
/// (+0x6fa4, +0x6f8c, +0x6f9c, +0x6f94) plus clear_decoder_metadata, and resets
/// trailing frame counters (+0x2570, +0x4cf4, +0x4d48) (original VA 0x58a550).
void audio_decoder_reset_stream(AudioDecoder* decoder,
                                const AudioDecoderResetStreamHooks& hooks = {});

/// Appends count > 0 bytes from source across the tail chunk, recycled cache,
/// or newly allocated chunks of size max(remaining, chunk_size); returns 0 on
/// success or non-positive count, and -2 on allocation failure (original VA 0x58dfc0).
std::int32_t audio_buffer_append(AudioChunkBuffer* buffer,
                                 const void* source,
                                 std::int32_t count,
                                 const AudioBufferAppendHooks& hooks = {});

/// Commits fully consumed leading chunks (cursor >= chunk->length), advancing
/// committed_base, adjusting cursor and length, recycling chunks up to cache_limit
/// or freeing overflow, and latching saved_cursor = cursor (original VA 0x58e180).
void audio_buffer_commit_consumed(AudioChunkBuffer* buffer,
                                  const AudioBufferCacheHooks& hooks = {});

/// Read-only format tables for sample-rate and encoding selection
/// (original Game.exe .rdata tables at 0x9ee8f0 and 0x9ee890).
struct AudioFormatTables {
    const std::int32_t* sample_rates = nullptr;    // 9 entries (VA 0x9ee8f0)
    const std::uint32_t* encoding_table = nullptr; // 12 entries (VA 0x9ee890)
};

/// Request/output struct for audio_configuration_select (original VA 0x55ca20).
struct AudioConfigurationRequest {
    std::uint32_t encoding = 0;   // +0x00 (output written on match)
    std::uint32_t unknown_04 = 0; // +0x04
    std::int32_t channels = 0;    // +0x08 (1 = mono, 2 = stereo)
    std::int32_t sample_rate = 0; // +0x0c
};
static_assert(offsetof(AudioConfigurationRequest, channels) == 0x08,
              "AudioConfigurationRequest channels offset");
static_assert(offsetof(AudioConfigurationRequest, sample_rate) == 0x0c,
              "AudioConfigurationRequest sample_rate offset");
static_assert(sizeof(AudioConfigurationRequest) == 0x10,
              "AudioConfigurationRequest size");

/// Hooks for audio_selected_callback_validate (original VA 0x58e820).
struct AudioCallbackValidateHooks {
    const std::uint32_t* callback_table = nullptr; // 16 entries (VA 0x9eea10..0x9eea50)
    int (*table_contains)(std::uint32_t callback_address, void* user_data) = nullptr;
    void (*report_diagnostic)(std::int32_t line, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Hooks for audio_decoder_init_callback_table (original VA 0x58ea20,
/// decode_worker_constant_init.S).
struct AudioDecoderCallbackInitHooks {
    const std::uint32_t* source_table = nullptr; // 64 dwords (VA 0x9eea10..0x9eeb10)
    void (*copy_table)(std::uint32_t* dst_64_dwords,
                       const std::uint32_t* src_table,
                       void* user_data) = nullptr;
    bool has_reference_first = false;
    std::uint32_t reference_first = 0; // defaults to source_table[0] (VA 0x9eea10)
    void (*report_diagnostic)(void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Hooks and table inputs for audio_synthesis_window_initialize (original VA 0x590c40).
struct AudioSynthesisWindowHooks {
    float* synthesis_window = nullptr;          // 544 floats (original *(decoder + 0x2444))
    const std::int32_t* intwinbase = nullptr;   // 257 signed ints (original VA 0x9eed90)
    double scale_constant = 1.0 / 2147483648.0; // original VA 0xa068c8
};

/// Hooks and constants for audio_coefficient_row_generate (original VA 0x5963d0).
struct AudioCoefficientRowHooks {
    double base = 2.0;                   // original VA 0xa06620
    double exponent_divisor = 4.0;       // original VA 0xa06638
    const double* row_scales = nullptr;  // 27 doubles (original VA 0x9f10d0)
    double (*pow_fn)(double base_val, double exp_val, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Hooks for audio_coefficient_rows_initialize (original VA 0x596390).
struct AudioCoefficientRowsHooks {
    float* (*generate_row)(AudioDecoder* decoder,
                           float* out_row,
                           std::int32_t row_index,
                           void* user_data) = nullptr;
    AudioCoefficientRowHooks row_hooks{};
    void* user_data = nullptr;
};

/// Reference-counted resource handle used by decode_request_prepare (original VA 0x48d870).
struct DecodeRequestResource {
    std::uint32_t ref_count = 0; // original +0x04
    void* opaque = nullptr;
};

/// Hooks for decode_request_prepare (original VA 0x48d870, decode_request_prepare.S).
struct DecodeRequestPrepareHooks {
    void** buffer_3c = nullptr; // portable native pointer paired with worker->unknown_3c
    void** buffer_44 = nullptr; // portable native pointer paired with worker->unknown_44
    void (*reset_text)(InlineNarrowText* text, void* user_data) = nullptr;
    void (*delete_array)(void* block, void* user_data) = nullptr;
    void (*assign_text)(InlineNarrowText* dst,
                        const InlineNarrowText* src,
                        std::uint32_t offset,
                        std::uint32_t count,
                        void* user_data) = nullptr;
    const char* (*resolve_text_cstr)(const InlineNarrowText* text, void* user_data) = nullptr;
    void (*open_resource)(const char* path,
                          std::uint32_t mode,
                          DecodeRequestResource** out_resource,
                          void* user_data) = nullptr;
    bool (*resource_is_valid)(DecodeRequestResource* resource, void* user_data) = nullptr;
    std::uint32_t (*resource_size)(DecodeRequestResource* resource, void* user_data) = nullptr;
    void* (*allocate_array)(std::size_t bytes, void* user_data) = nullptr;
    void (*resource_read)(DecodeRequestResource* resource,
                          void* dst,
                          std::uint32_t bytes,
                          void* user_data) = nullptr;
    void (*destroy_resource)(DecodeRequestResource* resource,
                             std::uint32_t delete_flag,
                             void* user_data) = nullptr;
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable ID3v2 header view for decode_mp3_buffer (original offsets +0x04 title, +0x08 artist).
struct AudioId3v2Metadata {
    std::uint32_t version = 0;     // original +0x00
    AudioStorage* title = nullptr; // original +0x04
    AudioStorage* artist = nullptr; // original +0x08
};

/// Portable ID3v1 128-byte tag view for decode_mp3_buffer (original +0x03 title, +0x21 artist).
struct AudioId3v1Metadata {
    char tag[3]{};     // +0x00..+0x02
    char title[30]{};  // +0x03..+0x20
    char artist[30]{}; // +0x21..+0x3e
    char rest[65]{};   // +0x3f..+0x7f
};
static_assert(offsetof(AudioId3v1Metadata, title) == 0x03, "AudioId3v1Metadata title offset");
static_assert(offsetof(AudioId3v1Metadata, artist) == 0x21, "AudioId3v1Metadata artist offset");
static_assert(sizeof(AudioId3v1Metadata) == 128, "AudioId3v1Metadata size");

/// Hooks for decode_mp3_buffer (original VA 0x4f87e0, decode_worker_name_free.S).
struct Mp3DecodeHooks {
    std::uint32_t* initialized_flag = nullptr; // original global VA 0xbfcd24
    void (*init_stage_1)(void* user_data) = nullptr; // VA 0x596220
    void (*init_stage_2)(void* user_data) = nullptr; // VA 0x590fc0
    void (*init_stage_3)(void* user_data) = nullptr; // VA 0x590ad0
    AudioDecoder* (*create_decoder)(std::uint32_t ready_flag, void* user_data) = nullptr;
    DecoderFactoryHooks factory_hooks{};
    std::int32_t (*close_reset)(AudioDecoder* decoder, void* user_data) = nullptr;
    AudioDecoderCloseHooks close_hooks{};
    void (*init_feed_backend)(AudioDecoder* decoder, void* user_data) = nullptr; // [0xbaf500]
    int (*reset_format_state_fn)(AudioDecoder* decoder, void* user_data) = nullptr;
    DecoderResetHooks format_reset_hooks{};
    std::int32_t (*configure_format)(AudioDecoder* decoder,
                                     std::uint32_t target_sample_rate,
                                     void* user_data) = nullptr; // VA 0x55d0e0
    std::int32_t (*append_buffer)(AudioDecoder* decoder,
                                  const void* source,
                                  std::int32_t count,
                                  void* user_data) = nullptr;
    AudioStreamAppendHooks stream_append_hooks{};
    std::int32_t (*query_length)(AudioDecoder* decoder, void* user_data) = nullptr; // VA 0x55c720
    std::int32_t (*decode_chunk)(AudioDecoder* decoder,
                                 const void** out_chunk,
                                 std::uint32_t* out_bytes,
                                 void* user_data) = nullptr; // VA 0x55c360
    std::int32_t (*get_id3)(AudioDecoder* decoder,
                            AudioId3v1Metadata** out_v1,
                            AudioId3v2Metadata** out_v2,
                            void* user_data) = nullptr; // VA 0x55c910
    void (*destroy_decoder)(AudioDecoder* decoder, void* user_data) = nullptr; // VA 0x58a800
    void (*free_decoder)(void* decoder, void* user_data) = nullptr;            // 0x92d3a4
    void* (*allocate_array)(std::size_t bytes, void* user_data) = nullptr;     // VA 0x8f87c8
    void (*delete_array)(void* block, void* user_data) = nullptr;              // 0x92d4a0
    void* (*copy_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    char* (*copy_text)(char* dst, const char* src, std::size_t max_bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Memory-stream descriptor passed to ov_open_callbacks in decode_ogg_vorbis_buffer
/// (original VA 0x4f8a90).
struct OggMemoryStream {
    const std::uint8_t* data = nullptr; // [ebp-0x318]
    std::uint32_t size = 0;             // [ebp-0x314]
    std::uint32_t position = 0;         // [ebp-0x310]
};

/// Callback table passed to ov_open_callbacks in decode_ogg_vorbis_buffer.
struct OggVorbisCallbackTable {
    std::uint32_t read_address = kOggMemoryReadCallbackAddress;
    std::uint32_t seek_address = kOggMemorySeekCallbackAddress;
    std::uint32_t close_address = kOggMemoryCloseCallbackAddress;
    std::uint32_t tell_address = kOggMemoryTellCallbackAddress;
};

/// Minimal vorbis_info view for decode_ogg_vorbis_buffer (original 32-byte entry, rate at +0x08).
struct OggVorbisInfo {
    std::int32_t version = 0;     // +0x00
    std::int32_t channels = 0;    // +0x04
    std::int32_t rate = 0;        // +0x08
    std::int32_t reserved[5]{};   // +0x0c..+0x1f
};
static_assert(offsetof(OggVorbisInfo, rate) == 0x08, "OggVorbisInfo rate offset");
static_assert(sizeof(OggVorbisInfo) == 0x20, "OggVorbisInfo size");

/// Minimal OggVorbis_File view for decode_ogg_vorbis_buffer (original VA 0x4f8a90).
struct OggVorbisFileState {
    std::int32_t seekable = 0;          // original [ebp-0x2d8]
    std::int32_t links = 0;             // original [ebp-0x284]
    std::int32_t current_link = 0;      // original [ebp-0x27c]
    const OggVorbisInfo* vi = nullptr;  // original [ebp-0x294]
    void* opaque = nullptr;
};

/// Portable libresample handle view matching the 5-call free order at 0x4f8d65..0x4f8d8a.
struct OggResamplerState {
    void* field_00 = nullptr; // original +0x00 (freed 3rd)
    void* field_04 = nullptr; // original +0x04 (freed 4th)
    void* field_2c = nullptr; // original +0x2c (freed 1st)
    void* field_40 = nullptr; // original +0x40 (freed 2nd)
    void* opaque = nullptr;
};

/// Hooks for decode_ogg_vorbis_buffer (original VA 0x4f8a90, decode_worker_record_destroy.S).
struct OggDecodeHooks {
    std::int32_t (*open_callbacks)(OggMemoryStream* stream,
                                   OggVorbisFileState* vf,
                                   const OggVorbisCallbackTable& callbacks,
                                   void* user_data) = nullptr; // VA 0x564210
    std::int64_t (*pcm_total)(OggVorbisFileState* vf,
                              std::int32_t link,
                              void* user_data) = nullptr; // VA 0x564290
    OggResamplerState* (*resampler_open)(double ratio, void* user_data) = nullptr; // VA 0x5623e0
    std::int32_t (*read_samples)(OggVorbisFileState* vf,
                                 float* dst,
                                 std::int32_t max_samples,
                                 void* user_data) = nullptr; // VA 0x565430
    std::int32_t (*resampler_process)(OggResamplerState* resampler,
                                      double ratio,
                                      const float* in_buffer,
                                      std::int32_t in_count,
                                      std::int32_t last_flag,
                                      std::int32_t* in_used,
                                      float* out_buffer,
                                      std::int32_t out_capacity,
                                      void* user_data) = nullptr; // VA 0x562630
    void (*ov_clear)(OggVorbisFileState* vf, void* user_data) = nullptr; // VA 0x5640c0
    void* (*allocate_array)(std::size_t bytes, void* user_data) = nullptr; // VA 0x8f87c8
    void (*delete_array)(void* block, void* user_data) = nullptr;          // 0x92d4a0
    void (*free_block)(void* block, void* user_data) = nullptr;            // 0x92d3a4
    void* (*copy_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Looks up sample_rate in the 9-entry standard sample-rate table (VA 0x9ee8f0),
/// falling back to custom rate at format_state +0x08 (index 9) or -1 (original VA 0x55c9f0).
std::int32_t audio_sample_rate_index(const DecodeFormatState* format_state,
                                     std::int32_t sample_rate,
                                     const AudioFormatTables& tables = {});

/// Selects the first enabled encoding in [encoding_begin, encoding_end) from
/// AudioDecoder::format_state.format_table for (config->channels - 1, rate_index),
/// writing config->encoding from the encoding table (VA 0x9ee890) and returning 1 or 0
/// (original VA 0x55ca20).
std::int32_t audio_configuration_select(const AudioDecoder* decoder,
                                        AudioConfigurationRequest* config,
                                        std::int32_t encoding_begin,
                                        std::int32_t encoding_end,
                                        const AudioFormatTables& tables = {});

/// Scans the 4x4 (16-entry) callback table (VA 0x9eea10..0x9eea50) for callback_address,
/// returning 1 if present and 0 otherwise (original VA 0x58e7e0).
int audio_callback_table_contains(std::uint32_t callback_address,
                                  const std::uint32_t* callback_table);

/// Validates decoder->stereo_callback_address (or fallback at +0x4ba4 when equal to
/// kAudioSpecialCallbackAddress) against the callback table; sets +0x4ca4/+0x4ca8 = 1
/// and returns 0 on match, or reports diagnostic (unless flags & 0x20), sets
/// last_error = 0x25, and returns -1 (original VA 0x58e820).
std::int32_t audio_selected_callback_validate(AudioDecoder* decoder,
                                              const AudioCallbackValidateHooks& hooks);

/// Copies 64 dwords into AudioDecoder +0x4ba4..+0x4ca3, sets +0x4ca4/+0x4ca8 = 1,
/// overrides fallback slots (+0x4ba8/+0x4c68/+0x4c28) if +0x4ba4 differs from table[0],
/// optionally reports diagnostic when unmuted and format_id != 0, and returns 1
/// (original VA 0x58ea20, decode_worker_constant_init.S).
std::int32_t audio_decoder_init_callback_table(AudioDecoder* decoder,
                                               const AudioDecoderCallbackInitHooks& hooks);

/// Initializes the 544-float synthesis window from the 257-entry signed base table
/// (VA 0x9eed90) using gain from +0x4d68 (or +0x6eb8 when < 0.0) scaled by
/// scale_constant (VA 0xa068c8), flipping sign every 64 steps (original VA 0x590c40).
void audio_synthesis_window_initialize(const AudioDecoder* decoder,
                                       const AudioSynthesisWindowHooks& hooks);

/// Generates 63 float coefficients pow(base, (3 - i) / exponent_divisor) * row_scales[row_index]
/// into out_row and returns out_row + 63 (original VA 0x5963d0).
float* audio_coefficient_row_generate(AudioDecoder* decoder,
                                      float* out_row,
                                      std::int32_t row_index,
                                      const AudioCoefficientRowHooks& hooks = {});

/// Populates all 27 coefficient rows (each 63 floats + trailing 0 dword = 0x100 bytes)
/// at AudioDecoder +0x3098..+0x4b97 (original VA 0x596390).
void audio_coefficient_rows_initialize(AudioDecoder* decoder,
                                       const AudioCoefficientRowsHooks& hooks = {});

/// Prepares a DecodeWorkerThread request: resets text, frees old +0x3c/+0x44 buffers,
/// zeroes +0x3c..+0x48 and +0x4c/+0x14c flags, assigns non-aliased path, opens and reads
/// resource via manager/resource vslots, releases resource, and signals idle/request events
/// (original VA 0x48d870, decode_request_prepare.S).
bool decode_request_prepare(DecodeWorkerThread* worker,
                            const InlineNarrowText* path_text,
                            std::uint32_t request_value,
                            const DecodeRequestPrepareHooks& hooks);

/// Decodes an in-memory MP3 buffer into a dynamically grown float PCM buffer and extracts
/// ID3v2 (with ID3v1 fallback) title/artist tags up to 256 bytes each
/// (original VA 0x4f87e0, decode_worker_name_free.S).
bool decode_mp3_buffer(const std::uint8_t* input_data,
                       std::uint32_t input_size,
                       std::uint32_t target_sample_rate,
                       float** out_samples,
                       std::uint32_t* out_sample_count,
                       char* out_title,
                       char* out_artist,
                       const Mp3DecodeHooks& hooks);

/// Partial view of an Ogg page header descriptor (original VA 0x59b370, source-728).
/// Offset +0x00 holds a pointer to the page header bytes; offsets [14..17] hold
/// the unsigned little-endian 32-bit stream ID.
struct OggPageHeaderView {
    const std::uint8_t* header = nullptr; // +0x00
};

/// Hooks for decode_worker_dispatch (original VA 0x48d9c0, decode_worker_dispatch.S).
struct DecodeWorkerDispatchHooks {
    void** buffer_3c = nullptr; // portable native pointer paired with worker->unknown_3c
    void** buffer_44 = nullptr; // portable native pointer paired with worker->unknown_44
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr; // IAT 0x92d124
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr; // IAT 0x92d120
    const char* (*resolve_text_cstr)(const InlineNarrowText* text,
                                     void* user_data) = nullptr; // VA 0x416160 / SSO >= 16
    int (*stricmp_fn)(const char* lhs,
                      const char* rhs,
                      void* user_data) = nullptr; // IAT 0x92d3d8
    /// FLAC decode hook (VA 0x4f9080). Preserves all 7 original stack slots,
    /// including repeated &worker->unknown_40 in slots 1, 3, 5, and 7.
    bool (*decode_flac)(const std::uint8_t* input_data,
                        std::uint32_t input_size,
                        std::uint32_t* slot1_40,
                        float** out_samples,
                        std::uint32_t* out_sample_count,
                        char* out_title,
                        std::uint32_t* slot5_40,
                        char* out_artist,
                        std::uint32_t* slot7_40,
                        void* user_data) = nullptr;
    /// MP3 decode hook (VA 0x4f87e0). Preserves repeated &worker->unknown_40 in
    /// slots 3, 5, and 7; defaults to decode_mp3_buffer(..., mp3_hooks) when null.
    bool (*decode_mp3)(const std::uint8_t* input_data,
                       std::uint32_t input_size,
                       std::uint32_t target_sample_rate,
                       float** out_samples,
                       std::uint32_t* out_sample_count,
                       char* out_title,
                       std::uint32_t* slot5_40,
                       char* out_artist,
                       std::uint32_t* slot7_40,
                       void* user_data) = nullptr;
    /// Ogg Vorbis decode hook (VA 0x4f8a90); defaults to
    /// decode_ogg_vorbis_buffer(..., ogg_hooks) when null.
    bool (*decode_ogg)(const std::uint8_t* input_data,
                       std::uint32_t input_size,
                       std::uint32_t target_sample_rate,
                       float** out_samples,
                       std::uint32_t* out_sample_count,
                       void* user_data) = nullptr;
    Mp3DecodeHooks mp3_hooks{};
    OggDecodeHooks ogg_hooks{};
    void (*delete_array)(void* block, void* user_data) = nullptr; // IAT 0x92d4a0
    void* user_data = nullptr;
};

/// Decodes and resamples an in-memory Ogg Vorbis buffer using 2x128 KiB ping-pong scratch
/// halves, flushing the resampler and freeing resampler sub-buffers in original order
/// (original VA 0x4f8a90, decode_worker_record_destroy.S).
bool decode_ogg_vorbis_buffer(const std::uint8_t* input_data,
                              std::uint32_t input_size,
                              std::uint32_t target_sample_rate,
                              float** out_samples,
                              std::uint32_t* out_sample_count,
                              const OggDecodeHooks& hooks);

/// Runs the DecodeWorkerThread dispatch loop (original VA 0x48d9c0..0x48db7c,
/// decode_worker_dispatch.S): waits on request_event, returns 0 when stop != 0,
/// scans backward from the end of text (+0x20) for the final '.', matches
/// ".flac"/".fla"/".mp3"/".ogg" case-insensitively (no M4A branch), invokes the
/// matched decoder, deletes and clears the input buffer (+0x44/+0x48) after any
/// recognized format (and deletes/clears +0x3c/+0x40 when decode returns false),
/// signals idle_event (+0x18), and waits again. Unrecognized extensions or paths
/// without '.' bypass input/output cleanup. When wait_for_single_object is null
/// and stop == 0, executes one dispatch cycle then returns 0 to avoid spinning.
std::uint32_t decode_worker_dispatch(DecodeWorkerThread* worker,
                                     const DecodeWorkerDispatchHooks& hooks = {});

/// Reads Ogg page header bytes [14..17] in original descending order (17, 16, 15, 14)
/// as an unsigned little-endian 32-bit stream ID (original VA 0x59b370, RVA 0x19b370,
/// source-728 / page_header_stream_id_le32.S). Returns 0 if view or view->header is null.
std::uint32_t page_header_stream_id_le32(const OggPageHeaderView* view);

/// Extracts channel-0 signed 16-bit PCM samples from an interleaved stereo
/// scratch block of `byte_count` bytes (original loop VA 0x4f91f0..0x4f9212
/// inside FLAC wrapper VA 0x4f9080, Decomp/recovered/flac-pcm/): shifts
/// `byte_count` right once (ignoring any odd trailing byte), takes every second
/// `int16_t` starting at index 0 (an odd word count emits its final channel-0
/// sample), converts each to binary32 float, multiplies by `kFlacPcmScale`
/// (`0x38000000`), writes to `output`, and returns the number of samples written.
std::uint32_t flac_channel_zero(const std::int16_t* input,
                                std::uint32_t byte_count,
                                float* output);

} // namespace rr::recovered::decode_worker
