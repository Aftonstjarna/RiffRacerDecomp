#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer network storage and
// HTTP parser object constructors (VAs 0x56c910 and 0x59ed70).
#include "../common/types.hpp"
#include <cstdint>

namespace rr::recovered::network {

inline constexpr std::uint32_t kCloudStoragePrimaryVtable = 0x00a00eb4u;
inline constexpr std::uint32_t kCloudStorageSaveDeviceVtable = 0x00a00ec8u;
inline constexpr std::uint32_t kCloudStorageInterfaceVtable = 0x00a00ec0u;
inline constexpr std::uint32_t kHttpInitialCapacity = 0x20u;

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

} // namespace rr::recovered::network
