#include "network.hpp"

namespace rr::recovered::network {
namespace {

std::uint32_t arithmetic_shift_right_2(std::uint32_t value) {
    return (value >> 2) | ((value & 0x80000000u) != 0u ? 0xc0000000u : 0u);
}

} // namespace

void init_cloud_storage(WsNetworkCloudStorage& obj) {
    obj.primary_vtable = kCloudStoragePrimaryVtable;
    obj.save_device_vtable = kCloudStorageSaveDeviceVtable;
    obj.save_device_enabled = 1u;
    obj.interface_vtable = kCloudStorageInterfaceVtable;
    obj.state10 = 0u;
    obj.state14 = 0u;
    obj.state18 = 0u;
    obj.state1c = 0u;
    obj.state20 = 0u;
    obj.text.capacity = 0x0000000fu;
    obj.text.length = 0u;
    obj.text.buffer[0] = 0u;
    obj.flag3c = 0u;
}

WsNetworkHttp* init_network_http(WsNetworkHttp& obj,
                                 U32VectorReallocateFn reallocate,
                                 void* user_data) {
    obj.vtable_identity = WsNetworkHttp::kPrimaryVtable;
    obj.items.begin = 0u;
    obj.items.end = 0u;
    obj.items.capacity_end = 0u;

    const std::uint32_t capacity = arithmetic_shift_right_2(obj.items.capacity_end - obj.items.begin);
    if (capacity < kHttpInitialCapacity && reallocate != nullptr) {
        reallocate(obj.items, kHttpInitialCapacity, user_data);
    }
    return &obj;
}

} // namespace rr::recovered::network
