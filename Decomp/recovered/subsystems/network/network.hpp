#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer network storage,
// HTTP connection/parser/header helpers, cloud device selection, application
// service construction, and startup singleton initializers.
//
// Tier-3 classification: high_level_unmatched (0 matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::network {

inline constexpr std::uint32_t kCloudStoragePrimaryVtable = 0x00a00eb4u;
inline constexpr std::uint32_t kCloudStorageSaveDeviceVtable = 0x00a00ec8u;
inline constexpr std::uint32_t kCloudStorageInterfaceVtable = 0x00a00ec0u;
inline constexpr std::uint32_t kHttpInitialCapacity = 0x20u;

inline constexpr std::uint32_t kApplicationServiceVtable = 0x009fbdc4u;
inline constexpr std::uint32_t kApplicationServiceField3cInit = 0xfffffffeu;

inline constexpr std::uint32_t kStartupWorkerVtable = 0x009fe634u;
inline constexpr std::uint32_t kEmptyNarrowLiteralVa = 0x009998bcu;
inline constexpr std::size_t kStartupWorkerSize = 0x14u;
inline constexpr std::size_t kStartupGraphicsSize = 0x0bbcu;
inline constexpr std::size_t kStartupStageSize = 0x00f4u;
inline constexpr std::size_t kStartupSaveDeviceSize = 0x44u;

/// Portable 0x40-byte WsNetworkCloudStorage layout (VA 0x56c910).
struct WsNetworkCloudStorage {
    std::uint32_t primary_vtable = 0;      // +0x00
    std::uint32_t save_device_vtable = 0;  // +0x04
    std::uint8_t save_device_enabled = 0;  // +0x08
    std::uint8_t reserved09[3]{};          // +0x09..+0x0b (untouched)
    std::uint32_t interface_vtable = 0;    // +0x0c
    std::uint32_t state10 = 0;             // +0x10
    std::uint32_t state14 = 0;             // +0x14
    std::uint32_t state18 = 0;             // +0x18
    std::uint32_t state1c = 0;             // +0x1c
    std::uint32_t state20 = 0;             // +0x20
    InlineNarrowText text{};               // +0x24..+0x3b
    std::uint8_t flag3c = 0;               // +0x3c
    std::uint8_t reserved3d[3]{};          // +0x3d..+0x3f (untouched)
};

static_assert(offsetof(WsNetworkCloudStorage, save_device_vtable) == 0x04,
              "WsNetworkCloudStorage save_device_vtable offset");
static_assert(sizeof(WsNetworkCloudStorage) == 0x40, "WsNetworkCloudStorage size");

/// Portable 0x10-byte WsNetworkHTTP layout (VA 0x59ed70).
struct WsNetworkHttp {
    static constexpr std::uint32_t kPrimaryVtable = 0x00a05a40u;

    std::uint32_t vtable_identity = 0; // +0x00
    VectorHeader32 items{};            // +0x04..+0x0f
};

static_assert(sizeof(WsNetworkHttp) == 0x10, "WsNetworkHttp size");

using U32VectorReallocateFn =
    void (*)(VectorHeader32& items, std::uint32_t new_capacity, void* user_data);

/// Initializes a WsNetworkCloudStorage object (original VA 0x56c910) while
/// preserving reserved09, text.buffer[1..15], and reserved3d.
void init_cloud_storage(WsNetworkCloudStorage& obj);

/// Initializes a WsNetworkHttp object (original VA 0x59ed70), zeroes its
/// 32-bit vector header, and reserves kHttpInitialCapacity elements.
WsNetworkHttp* init_network_http(WsNetworkHttp& obj,
                                 U32VectorReallocateFn reallocate,
                                 void* user_data = nullptr);

/// Partial 0xd8-byte HttpConnection layout (VA 0x5c1060).
/// Reuses VectorHeader32 at +0xc0..+0xcb for the input/response byte buffer.
struct HttpConnection {
    std::uint8_t reserved_00_63[0x64]{};         // +0x00..+0x63 (untouched)
    std::uint32_t state_64 = 0;                 // +0x64
    std::uint8_t reserved_68_bf[0xc0 - 0x68]{}; // +0x68..+0xbf (untouched)
    VectorHeader32 buffer{};                    // +0xc0..+0xcb
    std::uint8_t reserved_cc_cf[0xd0 - 0xcc]{}; // +0xcc..+0xcf (untouched)
    std::uint8_t flag_d0 = 0;                   // +0xd0
    std::uint8_t reserved_d1_d3[0xd4 - 0xd1]{}; // +0xd1..+0xd3 (untouched)
    std::uint32_t value_d4 = 0;                 // +0xd4
};

static_assert(offsetof(HttpConnection, state_64) == 0x64, "HttpConnection state_64 offset");
static_assert(offsetof(HttpConnection, buffer) == 0xc0, "HttpConnection buffer offset");
static_assert(offsetof(HttpConnection, flag_d0) == 0xd0, "HttpConnection flag_d0 offset");
static_assert(offsetof(HttpConnection, value_d4) == 0xd4, "HttpConnection value_d4 offset");
static_assert(sizeof(HttpConnection) == 0xd8, "HttpConnection size");

/// Resets HttpConnection buffer cursor, flag_d0, value_d4, and state_64
/// without touching any other fields or buffer capacity (original VA 0x5c1060).
void reset_http_connection(HttpConnection& connection, std::uint32_t value);

/// Returns a pointer to the active inline or heap character storage of an
/// InlineNarrowText (capacity < 16 => inline buffer; capacity >= 16 => heap pointer).
char* narrow_text_data(InlineNarrowText& text);
const char* narrow_text_data(const InlineNarrowText& text);

/// Configures an InlineNarrowText to reference an external heap buffer.
void set_narrow_text_heap(InlineNarrowText& text,
                          char* heap_ptr,
                          std::uint32_t length,
                          std::uint32_t capacity);

using NarrowEraseFn = InlineNarrowText* (*)(InlineNarrowText& text,
                                            std::uint32_t offset,
                                            std::uint32_t count,
                                            void* user_data);
using NarrowOutOfRangeFn = void (*)(const char* message, void* user_data);

struct HttpResponseStringHooks {
    NarrowEraseFn erase = nullptr;
    NarrowOutOfRangeFn out_of_range = nullptr;
    void* user_data = nullptr;
};

/// Null-tolerant pointer-range erase on an InlineNarrowText (original VA 0x5a07d0).
/// Computes offset/count using original 32-bit unsigned rules, delegates to
/// hooks.erase (or a portable default erase), reloads the active storage pointer,
/// and returns base + offset (or nullptr if default out_of_range rejects offset > length).
char* erase_response_string_range(InlineNarrowText& text,
                                  const char* first,
                                  const char* last,
                                  const HttpResponseStringHooks& hooks = {});

using NarrowAppendSubstringFn = InlineNarrowText* (*)(InlineNarrowText& dst,
                                                      const InlineNarrowText& src,
                                                      std::uint32_t position,
                                                      std::uint32_t count,
                                                      void* user_data);
using NarrowInsertStringRangeFn = InlineNarrowText* (*)(InlineNarrowText& dst,
                                                        std::uint32_t dst_position,
                                                        const InlineNarrowText& src,
                                                        std::uint32_t src_position,
                                                        std::uint32_t count,
                                                        void* user_data);
using NarrowMoveConstructFn = InlineNarrowText* (*)(InlineNarrowText& dst,
                                                    InlineNarrowText& src,
                                                    void* user_data);

struct HttpHeaderAppendHooks {
    NarrowAppendSubstringFn append_substring = nullptr;
    NarrowInsertStringRangeFn insert_string_range = nullptr;
    NarrowMoveConstructFn move_construct = nullptr;
    void* user_data = nullptr;
};

/// Concatenates `left` and `right` by reusing whichever buffer has spare
/// capacity and move-constructing into `output` (original VA 0x576e80).
InlineNarrowText* http_request_header_append(InlineNarrowText* output,
                                             InlineNarrowText* left,
                                             InlineNarrowText* right,
                                             const HttpHeaderAppendHooks& hooks = {});

/// Explicit state replacing globals 0x00bfcd08 (local) and 0x00bfcb4c (active).
struct CloudDeviceSelectionState {
    void* local_device = nullptr;            // 0x00bfcd08 (portable host pointer)
    void* active_device = nullptr;           // 0x00bfcb4c (portable host pointer)
    std::uint32_t local_device_address = 0;  // 0x00bfcd08 (32-bit address model)
    std::uint32_t active_device_address = 0; // 0x00bfcb4c (32-bit address model)
};

/// Selects `&storage->save_device_vtable` when `use_cloud != 0` and
/// `storage != nullptr`, otherwise falls back to `state.local_device`
/// (original VA 0x56ca20).
void* select_cloud_device(CloudDeviceSelectionState& state,
                          WsNetworkCloudStorage* storage,
                          std::uint8_t use_cloud);

/// 32-bit address wraparound form of VA 0x56ca20: computes `(object_address + 4) mod 2^32`
/// when `use_cloud != 0 && object_address != 0`, falling back to
/// `state.local_device_address` when zero.
std::uint32_t select_cloud_device_address(CloudDeviceSelectionState& state,
                                          std::uint32_t object_address,
                                          std::uint8_t use_cloud);

/// Portable 0x148-byte ApplicationService layout (VA 0x48ce90).
struct ApplicationService {
    std::uint32_t vtable_address = 0;           // +0x00
    std::uint32_t fields_04_10[4]{};            // +0x04..+0x13
    std::uint32_t field_14 = 0;                 // +0x14
    std::uint32_t fields_18_38[9]{};            // +0x18..+0x3b
    std::uint32_t field_3c = 0;                 // +0x3c
    std::uint8_t buffer[0x100]{};               // +0x40..+0x13f
    std::uint8_t field_140 = 0;                 // +0x140
    std::uint8_t untouched_141_143[3]{};        // +0x141..+0x143 (untouched)
    std::uint32_t field_144 = 0;                // +0x144
};

static_assert(offsetof(ApplicationService, buffer) == 0x40,
              "ApplicationService buffer offset");
static_assert(offsetof(ApplicationService, field_140) == 0x140,
              "ApplicationService field_140 offset");
static_assert(offsetof(ApplicationService, field_144) == 0x144,
              "ApplicationService field_144 offset");
static_assert(sizeof(ApplicationService) == 0x148, "ApplicationService size");

struct ApplicationServiceHooks {
    ApplicationService** singleton_slot = nullptr;
    void (*publish_singleton)(ApplicationService* service, void* user_data) = nullptr;
    void (*clear_bytes)(void* dst, int value, std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Constructs an ApplicationService object in place (original VA 0x48ce90),
/// publishing the singleton before initializing scalar fields and clearing
/// `buffer` while preserving `untouched_141_143`.
ApplicationService* construct_application_service(ApplicationService* service,
                                                const ApplicationServiceHooks& hooks = {});

/// Portable 0x14-byte worker singleton initialized by object_5cfb10 (VA 0x5cfb10).
struct StartupWorkerObject {
    std::uint32_t vtable_address = 0; // +0x00 (0x009fe634)
    std::uint32_t field_04 = 0;       // +0x04 (1)
    std::uint32_t field_08 = 0;       // +0x08 (0)
    std::uint32_t field_0c = 0;       // +0x0c (0)
    std::uint32_t field_10 = 0;       // +0x10 (0x009998bc)
};

static_assert(sizeof(StartupWorkerObject) == 0x14, "StartupWorkerObject size");

using StartupAllocateFn = void* (*)(std::size_t bytes, void* user_data);
using StartupConstructFn = void* (*)(void* memory, void* user_data);

struct StartupWorkerHooks {
    StartupWorkerObject** singleton_slot = nullptr; // 0x00bfccfc
    StartupAllocateFn allocate = nullptr;           // IAT 0x0092d4b4
    void* user_data = nullptr;
};

struct StartupSingletonHooks {
    void** singleton_slot = nullptr;                // 0x00bfcc44 / 0x00bfcd2c / 0x00bfcd08
    StartupAllocateFn allocate = nullptr;           // IAT 0x0092d4b4
    StartupConstructFn construct = nullptr;         // 0x0049fd30 / 0x0055e530 / 0x00535710
    void* user_data = nullptr;
};

/// Ensures the 0x14-byte worker singleton at 0x00bfccfc (original VA 0x5cfb10).
StartupWorkerObject* ensure_startup_worker_singleton(const StartupWorkerHooks& hooks);

/// Ensures the 0x0bbc-byte graphics singleton at 0x00bfcc44 via constructor 0x0049fd30
/// (original VA 0x5cfb60).
void* ensure_startup_graphics_singleton(const StartupSingletonHooks& hooks);

/// Ensures the 0x00f4-byte stage singleton at 0x00bfcd2c via constructor 0x0055e530
/// (original VA 0x5cfbe0).
void* ensure_startup_stage_singleton(const StartupSingletonHooks& hooks);

/// Ensures the 0x44-byte save-device singleton at 0x00bfcd08 via constructor 0x00535710
/// (original VA 0x5cfc60).
void* ensure_startup_save_device_singleton(const StartupSingletonHooks& hooks);

} // namespace rr::recovered::network
