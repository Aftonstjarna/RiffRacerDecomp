#include "impl.hpp"
#include <stdint.h>

extern "C" uint32_t original_cloud_device_select(void *, uint32_t)
    __attribute__((thiscall));
extern "C" int test_install_fs(void *);
extern "C" unsigned test_get_fs_head();

// Exact audited fixture: 0xBF0000..0xC0EFFF.
extern "C" {
__attribute__((section(".shared_globals"), used, aligned(4)))
unsigned char oracle_globals[0x1f000];
}
uint32_t cloud_local_device;
uint32_t cloud_active_device;

static uint32_t get32(unsigned offset)
{
    return uint32_t(oracle_globals[offset]) |
           (uint32_t(oracle_globals[offset + 1]) << 8) |
           (uint32_t(oracle_globals[offset + 2]) << 16) |
           (uint32_t(oracle_globals[offset + 3]) << 24);
}
static void put32(unsigned offset, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        oracle_globals[offset + i] = static_cast<unsigned char>(value >> (8 * i));
}

extern "C" int test_main()
{
    const unsigned active = 0xcb4c, local = 0xcd08;
    const uint32_t fs_head = 0x13579bdf;
    uint32_t fs_storage[4] = {fs_head, 0, 0, 0};
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_head)
        return 1;
    const uint32_t objects[] = {0, 1, 4, 0xfffffffbU, 0xfffffffcU,
                                0xfffffffdU, 0xffffffffU, 0x12345678U};
    const uint32_t flags[] = {0, 1, 2, 0x7f, 0x80, 0xff, 0x100,
                              0x101, 0xffffff00U, 0xffffffffU};
    const uint32_t locals[] = {0, 1, 0x12345678U, 0xffffffffU};
    unsigned char object_storage[80];
    for (unsigned o = 0; o < sizeof(objects) / sizeof(objects[0]) + 1; ++o) {
        uint32_t address = o == sizeof(objects) / sizeof(objects[0])
            ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(object_storage)) : objects[o];
        for (unsigned f = 0; f < sizeof(flags) / sizeof(flags[0]); ++f) {
            for (unsigned l = 0; l < sizeof(locals) / sizeof(locals[0]); ++l) {
                for (unsigned i = 0; i < sizeof(oracle_globals); ++i)
                    oracle_globals[i] = static_cast<unsigned char>((i * 37U + 17U) & 0xff);
                for (unsigned i = 0; i < sizeof(object_storage); ++i)
                    object_storage[i] = static_cast<unsigned char>(i ^ 0xa5);
                put32(active, 0x76543210U);
                put32(local, locals[l]);
                cloud_local_device = locals[l];
                cloud_active_device = 0x76543210U;
                select_cloud_device_address(address, static_cast<uint8_t>(flags[f]));
                uint32_t result = original_cloud_device_select(
                    reinterpret_cast<void *>(static_cast<uintptr_t>(address)), flags[f]);
                if (test_get_fs_head() != fs_head || result != get32(active) ||
                    cloud_active_device != get32(active) || get32(local) != locals[l] ||
                    cloud_local_device != locals[l])
                    return 2;
                for (unsigned i = 0; i < sizeof(oracle_globals); ++i) {
                    if ((i >= active && i < active + 4) ||
                        (i >= local && i < local + 4))
                        continue;
                    if (oracle_globals[i] != static_cast<unsigned char>((i * 37U + 17U) & 0xff))
                        return 3;
                }
                for (unsigned i = 0; i < sizeof(object_storage); ++i)
                    if (object_storage[i] != static_cast<unsigned char>(i ^ 0xa5))
                        return 4;
            }
        }
    }
    CloudDeviceSelector real_object;
    cloud_local_device = 0xabcdef12U;
    cloud_active_device = 0;
    real_object.select(1);
    if (cloud_active_device != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&real_object)) + 4U)
        return 5;
    real_object.select(0);
    if (cloud_active_device != cloud_local_device)
        return 6;
    return 0;
}
