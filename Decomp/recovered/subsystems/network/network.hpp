#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer network storage,
// HTTP connection/parser/header helpers, cloud device selection, application
// service construction, and startup singleton initializers.
//
// Tier-3 classification: high_level_unmatched (0 matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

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

inline constexpr std::uint32_t kNetworkBootstrapVtable = 0x00a00ffcu;
inline constexpr std::size_t kNetworkBootstrapObjectSize = 0x08u;
inline constexpr std::size_t kNetworkServiceObjectSize = 0x238u;
inline constexpr std::uint32_t kJsonStringTypeTag = 2u;

inline constexpr std::size_t kLifetimeObjectSize = 0x390u;
inline constexpr std::size_t kLifetimeSecondary16Offset = 0x10u;
inline constexpr std::size_t kLifetimeSecondary20Offset = 0x14u;
inline constexpr std::size_t kLifetimeEmbeddedMemberOffset = 0x130u;
inline constexpr std::size_t kLifetimeEmbeddedMemberSize = 0x24cu;
inline constexpr std::size_t kSecondaryInterfaceOffset16c = 0x16cu;
inline constexpr std::size_t kSecondaryInterfaceOffset26c = 0x26cu;
inline constexpr std::uint32_t kLifetimePrimaryVtable = 0x009fa118u;
inline constexpr std::uint32_t kLifetimeSecondary16Vtable = 0x009fa1a8u;
inline constexpr std::uint32_t kLifetimeSecondary20Vtable = 0x009fa1e4u;
inline constexpr std::uint32_t kLifetimeBase20Vtable = 0x009fbe20u;
inline constexpr std::uint32_t kLifetimeBase16Vtable = 0x009fa16cu;
inline constexpr std::uint32_t kLifetimeStorageBaseVtable = 0x009fbe38u;
inline constexpr std::uint32_t kLifetimeFinalBaseVtable = 0x009fbe30u;
inline constexpr std::uint32_t kLifetimeWaitInfinite = 0xffffffffu;

using NarrowReserveFn = bool (*)(InlineNarrowText& text,
                                 std::uint32_t new_capacity,
                                 bool trim,
                                 void* user_data);
using NarrowAppendRangeFn = InlineNarrowText* (*)(InlineNarrowText& dst,
                                                  const char* ptr,
                                                  std::uint32_t count,
                                                  void* user_data);

struct HttpStringPrefixHooks {
    NarrowReserveFn reserve = nullptr;                   // VA 0x416730
    NarrowAppendRangeFn append_range = nullptr;          // VA 0x442170
    NarrowAppendSubstringFn append_substring = nullptr;  // VA 0x4420b0
    void* user_data = nullptr;
};

/// Constructs an InlineNarrowText by reserving `strlen(prefix) + suffix->length`,
/// appending `prefix`, and appending `suffix` (original VA 0x4b2e60,
/// Decomp/native/http_string_prefix_construct.S).
InlineNarrowText* construct_http_string_prefix(InlineNarrowText* output,
                                               const char* prefix,
                                               const InlineNarrowText* suffix,
                                               const HttpStringPrefixHooks& hooks = {});

/// Portable 0x08-byte bootstrap object initialized by network_parse_open (VA 0x56faa0).
struct NetworkBootstrapObject {
    std::uint32_t vtable_address = 0; // +0x00 (0x00a00ffc)
    std::uint32_t field_04 = 0;       // +0x04 (0)
};

static_assert(sizeof(NetworkBootstrapObject) == kNetworkBootstrapObjectSize,
              "NetworkBootstrapObject size");

struct NetworkParseOpenState {
    NetworkBootstrapObject* bootstrap_bfcd38 = nullptr; // global 0x00bfcd38
    NetworkBootstrapObject* bootstrap_c0d57c = nullptr; // global 0x00c0d57c
    void* service_bfb610 = nullptr;                     // global 0x00bfb610 (0x238 bytes)
    WsNetworkCloudStorage* cloud_bfcd30 = nullptr;      // global 0x00bfcd30 (0x40 bytes)
    WsNetworkHttp* http_c0055c = nullptr;               // global 0x00c0055c (0x10 bytes)
};

struct NetworkParseOpenHooks {
    StartupAllocateFn allocate = nullptr;                      // IAT 0x0092d4b4
    StartupConstructFn construct_service = nullptr;            // VA 0x00414550
    StartupConstructFn construct_cloud_storage = nullptr;      // VA 0x0056c910 (default: init_cloud_storage)
    StartupConstructFn construct_network_http = nullptr;       // VA 0x0059ed70 (default: init_network_http)
    U32VectorReallocateFn reallocate_http_items = nullptr;     // passed to default init_network_http
    void (*network_parse_open_import)(void* user_data) = nullptr; // IAT 0x0092d500
    void* user_data = nullptr;
};

/// Lazily initializes the four network/service singletons and invokes the
/// networkParseOpen import (original VA 0x56faa0, Decomp/native/network_parse_open.S).
void open_network_parse_services(NetworkParseOpenState& state,
                                 const NetworkParseOpenHooks& hooks = {});

/// Returns `state.service_bfb610 + 4` when non-null, else nullptr
/// (original VA 0x56fba0, Decomp/native/network_parse_open.S).
void* get_network_service_secondary_interface(const NetworkParseOpenState& state);

/// Returns `state.service_bfb610` (original VA 0x56fbb0, Decomp/native/network_parse_open.S).
void* get_network_service_singleton(const NetworkParseOpenState& state);

/// Portable typed JSON value node layout (VA 0x5d0e90).
struct JsonTypedNode {
    std::uint32_t type = 0;            // +0x00 (kJsonStringTypeTag == 2)
    const char* payload = nullptr;     // +0x04 in 32-bit original
};

/// 32-bit address-model typed JSON value node layout (VA 0x5d0e90).
struct JsonTypedNode32 {
    std::uint32_t type = 0;    // +0x00
    std::uint32_t payload = 0; // +0x04
};

static_assert(sizeof(JsonTypedNode32) == 0x08u, "JsonTypedNode32 size");

struct JsonTypedAccessorHooks {
    const JsonTypedNode* (*lookup)(const void* container,
                                   const char* key,
                                   void* user_data) = nullptr; // VA 0x5d0d00
    const char* empty_sentinel = "";                           // VA 0x009998bc
    void* user_data = nullptr;
};

struct JsonTypedAccessor32Hooks {
    const JsonTypedNode32* (*lookup)(const void* container,
                                     std::uint32_t key,
                                     void* user_data) = nullptr; // VA 0x5d0d00
    std::uint32_t empty_sentinel = kEmptyNarrowLiteralVa;        // VA 0x009998bc
    void* user_data = nullptr;
};

/// Resolves a key through `hooks.lookup` and returns `node->payload` only when
/// `node != nullptr && node->type == 2`, else `hooks.empty_sentinel`
/// (original VA 0x5d0e90, Decomp/native/json_typed_accessor.S).
const char* read_json_typed_string(const void* container,
                                   const char* key,
                                   const JsonTypedAccessorHooks& hooks);

/// 32-bit address-model form of VA 0x5d0e90 returning `kEmptyNarrowLiteralVa`
/// (0x009998bc) by default when missing or non-string.
std::uint32_t read_json_typed_value32(const void* container,
                                      std::uint32_t key,
                                      const JsonTypedAccessor32Hooks& hooks);

/// One entry in the NUL-terminated config lookup table at VA 0x99a0c0
/// (12 bytes in original: `{const char* name, uint32_t value, uint8_t f28, uint8_t f29}`).
struct LifetimeConfigTableEntry {
    const char* name = nullptr;
    std::uint32_t value_24 = 0;
    std::uint8_t flag_28 = 0;
    std::uint8_t flag_29 = 0;
};

/// Portable 0x390-byte service lifetime object layout
/// (VAs 0x44e470, 0x44eae0, 0x44eb10, 0x44ebe0, 0x44f0c0, 0x44f0d0, 0x45004f, 0x450057).
struct LifetimeServiceObject {
    std::uint32_t primary_vtable = 0;                          // +0x00
    VectorHeader32 strings{};                                  // +0x04..+0x0f
    std::uint32_t secondary16_vtable = 0;                      // +0x10
    std::uint32_t secondary20_vtable = 0;                      // +0x14
    std::uint32_t thread_priority = 0;                         // +0x18
    std::uint32_t thread_handle = 0;                           // +0x1c
    std::uint32_t thread_id = 0;                               // +0x20
    std::uint32_t config_value_24 = 0;                         // +0x24
    std::uint8_t config_flag_28 = 0;                           // +0x28
    std::uint8_t config_flag_29 = 0;                           // +0x29
    std::uint8_t reserved_2a_2b[2]{};                          // +0x2a..+0x2b
    std::uint32_t field_2c = 0;                                // +0x2c
    std::uint8_t user_name_buffers[0x100]{};                   // +0x30..+0x12f
    std::uint8_t embedded_member_130[kLifetimeEmbeddedMemberSize]{}; // +0x130..+0x37b
    std::uint32_t wake_event = 0;                              // +0x37c
    std::uint32_t idle_event = 0;                              // +0x380
    std::uint32_t field_384 = 0;                               // +0x384
    std::uint32_t field_388 = 0;                               // +0x388
    std::uint8_t stop_flag = 0;                                // +0x38c
    std::uint8_t reserved_38d_38f[3]{};                        // +0x38d..+0x38f
};

static_assert(offsetof(LifetimeServiceObject, strings) == 0x04u,
              "LifetimeServiceObject strings offset");
static_assert(offsetof(LifetimeServiceObject, secondary16_vtable) == kLifetimeSecondary16Offset,
              "LifetimeServiceObject secondary16_vtable offset");
static_assert(offsetof(LifetimeServiceObject, secondary20_vtable) == kLifetimeSecondary20Offset,
              "LifetimeServiceObject secondary20_vtable offset");
static_assert(offsetof(LifetimeServiceObject, thread_handle) == 0x1cu,
              "LifetimeServiceObject thread_handle offset");
static_assert(offsetof(LifetimeServiceObject, config_value_24) == 0x24u,
              "LifetimeServiceObject config_value_24 offset");
static_assert(offsetof(LifetimeServiceObject, config_flag_28) == 0x28u,
              "LifetimeServiceObject config_flag_28 offset");
static_assert(offsetof(LifetimeServiceObject, config_flag_29) == 0x29u,
              "LifetimeServiceObject config_flag_29 offset");
static_assert(offsetof(LifetimeServiceObject, embedded_member_130) == kLifetimeEmbeddedMemberOffset,
              "LifetimeServiceObject embedded_member_130 offset");
static_assert(offsetof(LifetimeServiceObject, wake_event) == 0x37cu,
              "LifetimeServiceObject wake_event offset");
static_assert(offsetof(LifetimeServiceObject, idle_event) == 0x380u,
              "LifetimeServiceObject idle_event offset");
static_assert(offsetof(LifetimeServiceObject, stop_flag) == 0x38cu,
              "LifetimeServiceObject stop_flag offset");
static_assert(sizeof(LifetimeServiceObject) == kLifetimeObjectSize,
              "LifetimeServiceObject size");

struct LifetimeConfigReadHooks {
    const char* primary_path = nullptr;                        // VA 0x9fa090
    const char* fallback_path = nullptr;                       // VA 0x9fa080
    const char* open_mode = "rb";                              // VA 0x9fa078
    const LifetimeConfigTableEntry* config_table = nullptr;    // VA 0x99a0c0 (name==nullptr terminated)
    int (*fopen_s)(void** out_file,
                   const char* path,
                   const char* mode,
                   void* user_data) = nullptr;                 // IAT 0x92d3cc
    int (*fseek)(void* file, long offset, int origin, void* user_data) = nullptr; // IAT 0x92d3c0
    long (*ftell)(void* file, void* user_data) = nullptr;      // IAT 0x92d3c4
    std::size_t (*fread)(void* buffer,
                         std::size_t elem_size,
                         std::size_t count,
                         void* file,
                         void* user_data) = nullptr;           // IAT 0x92d3c8
    int (*fclose)(void* file, void* user_data) = nullptr;      // IAT 0x92d470
    void* (*alloc_array)(std::size_t bytes, void* user_data) = nullptr; // VA 0x8f87c8
    void (*free_array)(void* ptr, void* user_data) = nullptr;  // IAT 0x92d4a0
    int (*strncmp_fn)(const char* lhs,
                      const char* rhs,
                      std::size_t count,
                      void* user_data) = nullptr;              // IAT 0x92d3d4
    void* user_data = nullptr;
};

/// Reads the optional config override file, scans `hooks.config_table`, and
/// updates `obj.config_value_24`, `obj.config_flag_28`, and `obj.config_flag_29`
/// on the first prefix match (original VA 0x44e470, Decomp/native/lifetime_config_read.S).
bool read_lifetime_config(LifetimeServiceObject& obj,
                          const LifetimeConfigReadHooks& hooks);

struct LifetimeDestructHooks {
    LifetimeServiceObject** singleton_slot = nullptr;          // global 0x00c0d40c
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr; // IAT 0x92d124
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr; // IAT 0x92d104
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;   // IAT 0x92d120
    std::int32_t (*close_handle)(std::uint32_t handle, void* user_data) = nullptr; // IAT 0x92d0d4
    void (*destroy_embedded_member)(void* member_130, void* user_data) = nullptr; // VA 0x48d800
    void (*destroy_narrow_range)(std::uint32_t begin,
                                 std::uint32_t end,
                                 void* user_data) = nullptr;   // VA 0x4268f0
    void (*delete_storage)(std::uint32_t ptr, void* user_data) = nullptr; // IAT 0x92d4b0
    void (*delete_object)(void* obj, void* user_data) = nullptr;          // IAT 0x92d4b0
    void* user_data = nullptr;
};

/// Runs the non-deleting destructor sequence for the 0x390-byte service object
/// (original VA 0x44eb10, Decomp/native/lifetime_destruct.S).
void destruct_lifetime_service(LifetimeServiceObject& obj,
                               const LifetimeDestructHooks& hooks = {});

/// Scalar deleting destructor: runs `destruct_lifetime_service`, deletes `obj`
/// iff `(flags & 1) != 0`, and returns `obj` (original VA 0x44eae0,
/// Decomp/native/lifetime_dispose.S).
LifetimeServiceObject* dispose_lifetime_service(LifetimeServiceObject* obj,
                                                std::uint32_t flags,
                                                const LifetimeDestructHooks& hooks = {});

/// Secondary-interface (+0x10) deleting destructor adjuster thunk
/// (original VA 0x45004f, Decomp/native/lifetime_adjust16.S).
LifetimeServiceObject* dispose_lifetime_service_from_secondary16(
    void* secondary16_ptr,
    std::uint32_t flags,
    const LifetimeDestructHooks& hooks = {});

/// Secondary-interface (+0x14) deleting destructor adjuster thunk
/// (original VA 0x450057, Decomp/native/lifetime_adjust20.S).
LifetimeServiceObject* dispose_lifetime_service_from_secondary20(
    void* secondary20_ptr,
    std::uint32_t flags,
    const LifetimeDestructHooks& hooks = {});

struct LifetimeSingletonHooks {
    LifetimeServiceObject** singleton_slot = nullptr; // global 0x00bfcbbc
    StartupAllocateFn allocate = nullptr;             // IAT 0x0092d4b4
    LifetimeServiceObject* (*construct)(LifetimeServiceObject* obj,
                                        void* user_data) = nullptr; // VA 0x0044e5d0
    void* user_data = nullptr;
};

/// Lazily allocates (0x390 bytes) and constructs the global lifetime service
/// singleton at 0x00bfcbbc (original VA 0x44ebe0,
/// Decomp/native/lifetime_initialize_global.S).
LifetimeServiceObject* ensure_lifetime_service_singleton(const LifetimeSingletonHooks& hooks);

/// Returns pointer to subobject at `this + 0x16c` (original VA 0x44f0c0,
/// Decomp/native/secondary_interface_offset_16c_get.S).
void* get_secondary_interface_offset_16c(LifetimeServiceObject* obj);
const void* get_secondary_interface_offset_16c(const LifetimeServiceObject* obj);

/// Returns pointer to subobject at `this + 0x26c` (original VA 0x44f0d0,
/// Decomp/native/secondary_interface_offset_26c_get.S).
void* get_secondary_interface_offset_26c(LifetimeServiceObject* obj);
const void* get_secondary_interface_offset_26c(const LifetimeServiceObject* obj);

// ---------------------------------------------------------------------------
// HTTP Request Builder & Response Parser (VAs 0x5c1790, 0x5c1d70)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kHttpMethodGet = 0u;
inline constexpr std::uint32_t kHttpMethodPost = 1u;
inline constexpr std::uint32_t kHttpStateIdle = 0u;
inline constexpr std::uint32_t kHttpStatePendingSend = 1u;
inline constexpr std::uint32_t kHttpStatePendingResponse = 2u;
inline constexpr std::uint32_t kHttpDefaultPort = 80u;
inline constexpr std::uint32_t kHttpParseErrorCode = 0xffffffffu;
inline constexpr const char* kHttpUserAgent = "OctaneHTTP/5.1";

/// Portable 64-bit-clean counterpart of the HTTP client connection object
/// used by http_request_build (VA 0x5c1790) and http_response_parse (VA 0x5c1d70),
/// extending the partial 0xd8-byte HttpConnection layout with status_code (+0xd8).
struct HttpClientConnection {
    std::uint32_t state_64 = kHttpStateIdle;             // +0x64
    std::uint32_t request_method = kHttpMethodGet;       // +0x68 (0=GET, 1=POST)
    std::string path{};                                  // +0x6c..+0x83
    std::string host{};                                  // +0x84..+0x9b
    std::string extra_headers{};                         // +0x9c..+0xb3
    const void* post_body = nullptr;                     // +0xb4
    std::uint32_t post_body_size = 0u;                   // +0xb8
    std::uint32_t redirect_limit = 0u;                   // +0xbc
    std::vector<std::uint8_t> response_buffer{};         // +0xc0..+0xcb
    std::size_t body_offset = 0u;                        // +0xcc (offset into response_buffer, valid when has_body)
    bool has_body = false;                               // +0xcc != nullptr
    std::uint8_t flag_d0 = 0u;                           // +0xd0
    std::uint32_t error_code_d4 = 0u;                    // +0xd4
    std::uint32_t status_code_d8 = 0u;                   // +0xd8
};

struct HttpRequestBuildHooks {
    bool (*socket_send)(const void* data,
                        std::uint32_t size,
                        void* user_data) = nullptr; // socket vtable +0x30
    std::uint32_t (*socket_get_last_error)(void* user_data) = nullptr; // socket vtable +0x38
    void* user_data = nullptr;
};

struct HttpResponseParseHooks {
    std::uint32_t (*socket_available)(void* user_data) = nullptr; // socket vtable +0x28
    void (*socket_receive)(std::vector<std::uint8_t>& buffer,
                           std::uint32_t max_bytes,
                           void* user_data) = nullptr; // socket vtable +0x2c
    bool (*get_header)(const char* header_name,
                       std::string& out_value,
                       void* user_data) = nullptr; // connection vtable +0x24
    bool (*socket_connect)(const char* host,
                           std::uint32_t port,
                           void* user_data) = nullptr; // socket vtable +0x04
    std::uint32_t (*socket_get_last_error)(void* user_data) = nullptr; // socket vtable +0x38
    void* user_data = nullptr;
};

/// Formats an HTTP/1.1 GET (method 0) or POST (method 1) request with Host,
/// Connection: Close, User-Agent: OctaneHTTP/5.1, optional Content-Length,
/// and extra_headers, then sends it via the socket hooks (original VA 0x5c1790,
/// Decomp/native/http_request_build.S).
void build_and_send_http_request(HttpClientConnection& connection,
                                 const HttpRequestBuildHooks& hooks = {});

/// Receives an HTTP response, validates the status line and 3-digit status code,
/// follows 3xx redirects up to `redirect_limit` (parsing http://host[:port][/path]),
/// or stores `status_code_d8` / resets on error (original VA 0x5c1d70,
/// Decomp/native/http_response_parse.S).
void parse_http_response(HttpClientConnection& connection,
                         const HttpResponseParseHooks& hooks = {});

// ---------------------------------------------------------------------------
// Service Lifetime Constructor (VA 0x44e5d0)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kLifetimeDefaultConfigValue = 0x15u;
inline constexpr std::uint32_t kLifetimeDefaultField2c = 0x10000u;
inline constexpr std::uint32_t kLifetimeNameDisplay = 3u;
inline constexpr std::uint32_t kLifetimeNameSamCompatible = 2u;
inline constexpr std::uint32_t kLifetimeErrorMoreData = 0xeau;
inline constexpr std::uint32_t kLifetimeThreadDispatchVa = 0x0048dc50u;
inline constexpr std::uint32_t kLifetimeInvalidThreadHandle = 0xffffffffu;

struct LifetimeConstructHooks {
    LifetimeServiceObject** singleton_slot = nullptr; // global 0x00c0d40c
    void (*construct_embedded_member)(void* member_130,
                                      void* user_data) = nullptr; // VA 0x48d6e0
    bool (*get_user_name_ex_w)(std::uint32_t name_format,
                               std::uint16_t* buffer,
                               std::uint32_t* size_inout,
                               void* user_data) = nullptr; // Secur32!GetUserNameExW (IAT 0x92d518)
    std::uint32_t (*get_last_error)(void* user_data) = nullptr; // KERNEL32!GetLastError (IAT 0x92d108)
    void* (*alloc_array)(std::size_t bytes, void* user_data) = nullptr; // VA 0x8f87c8
    void (*free_array)(void* ptr, void* user_data) = nullptr;           // IAT 0x92d4a0
    std::uint16_t (*get_user_default_lang_id)(void* user_data) = nullptr; // KERNEL32!GetUserDefaultLangID (IAT 0x92d118)
    void (*read_config)(LifetimeServiceObject& obj,
                        void* user_data) = nullptr; // VA 0x44e470 override
    const LifetimeConfigReadHooks* config_read_hooks = nullptr; // fallback for default read_lifetime_config
    std::uint32_t (*create_event)(std::uint32_t security_attrs,
                                  std::int32_t manual_reset,
                                  std::int32_t initial_state,
                                  const char* name,
                                  void* user_data) = nullptr; // KERNEL32!CreateEventA (IAT 0x92d114)
    std::uint32_t (*begin_thread_ex)(std::uint32_t security,
                                     std::uint32_t stack_size,
                                     std::uint32_t start_address,
                                     void* arglist,
                                     std::uint32_t initflag,
                                     std::uint32_t* out_thread_id,
                                     void* user_data) = nullptr; // MSVCR120!_beginthreadex (IAT 0x92d37c)
    std::int32_t (*set_thread_priority)(std::uint32_t thread_handle,
                                        std::int32_t priority,
                                        void* user_data) = nullptr; // KERNEL32!SetThreadPriority (IAT 0x92d0d8)
    void* user_data = nullptr;
};

/// Constructs the 0x390-byte service lifetime object in place, publishing the
/// singleton, resolving display/SAM username into the two 64-UTF16LE buffers,
/// mapping the Windows LANGID via the 0x44ea6c/0x44eab8 switch table and
/// regional flags, reading optional config overrides, creating wake/idle events,
/// and starting the worker thread (original VA 0x44e5d0,
/// Decomp/native/lifetime_construct.S).
LifetimeServiceObject* construct_lifetime_service(LifetimeServiceObject* obj,
                                                  const LifetimeConstructHooks& hooks = {});

} // namespace rr::recovered::network
