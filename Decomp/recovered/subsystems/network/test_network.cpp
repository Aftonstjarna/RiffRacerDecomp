#include "network.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>

namespace {

using namespace rr::recovered;
using namespace rr::recovered::network;

struct ReallocRecord {
    int calls = 0;
    std::uint32_t last_capacity = 0;
    std::uint32_t seen_begin = 1;
    std::uint32_t seen_end = 1;
    std::uint32_t seen_cap_end = 1;
};

void hook_reallocate_u32(VectorHeader32& items, std::uint32_t new_capacity, void* user_data) {
    auto* rec = static_cast<ReallocRecord*>(user_data);
    ++rec->calls;
    rec->last_capacity = new_capacity;
    rec->seen_begin = items.begin;
    rec->seen_end = items.end;
    rec->seen_cap_end = items.capacity_end;
    items.begin = 0x2000u;
    items.end = 0x2000u;
    items.capacity_end = 0x2000u + new_capacity * 4u;
}

void test_cloud_storage_prefills_and_gaps() {
    for (std::uint8_t fill : {std::uint8_t{0x00}, std::uint8_t{0xff}, std::uint8_t{0xa5}}) {
        WsNetworkCloudStorage obj{};
        std::memset(static_cast<void*>(&obj), fill, sizeof(obj));
        init_cloud_storage(obj);

        assert(obj.primary_vtable == kCloudStoragePrimaryVtable);
        assert(obj.save_device_vtable == kCloudStorageSaveDeviceVtable);
        assert(obj.save_device_enabled == 1u);
        assert(obj.interface_vtable == kCloudStorageInterfaceVtable);
        assert(obj.state10 == 0u && obj.state14 == 0u && obj.state18 == 0u &&
               obj.state1c == 0u && obj.state20 == 0u);
        assert(obj.text.capacity == 15u);
        assert(obj.text.length == 0u);
        assert(obj.text.buffer[0] == 0u);
        assert(obj.flag3c == 0u);

        // Reserved gaps and inline text tail bytes 1..15 remain untouched.
        for (std::size_t i = 0; i < 3; ++i) {
            assert(obj.reserved09[i] == fill);
            assert(obj.reserved3d[i] == fill);
        }
        for (std::size_t i = 1; i < 16; ++i) {
            assert(obj.text.buffer[i] == fill);
        }
    }
}

void test_network_http_init() {
    WsNetworkHttp obj{};
    obj.vtable_identity = 0xdeadbeefu;
    obj.items = {0x100u, 0x200u, 0x300u};

    ReallocRecord rec{};
    WsNetworkHttp* ret = init_network_http(obj, &hook_reallocate_u32, &rec);
    assert(ret == &obj);
    assert(obj.vtable_identity == WsNetworkHttp::kPrimaryVtable);
    assert(rec.calls == 1);
    assert(rec.last_capacity == kHttpInitialCapacity);
    // Vector words must be zeroed BEFORE reallocate is called.
    assert(rec.seen_begin == 0u && rec.seen_end == 0u && rec.seen_cap_end == 0u);
    assert(obj.items.begin == 0x2000u);
    assert(obj.items.end == 0x2000u);
    assert(obj.items.capacity_end == 0x2080u);
}

} // namespace

int main() {
    test_cloud_storage_prefills_and_gaps();
    test_network_http_init();
    std::printf("PASS: test-network\n");
    return 0;
}
