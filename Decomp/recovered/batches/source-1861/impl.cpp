#include "impl.hpp"

// VA 0x56CA20. The instruction computes the +4 address modulo 2^32,
// then falls back to the local device if that address is zero. It never
// dereferences the object. Keep the address operation integer-based so that
// the i386 wraparound case is defined in portable C++.
void select_cloud_device_address(uint32_t object_address, uint8_t use_cloud)
{
    uint32_t selected = 0;
    if (use_cloud != 0 && object_address != 0)
        selected = object_address + uint32_t(4);
    cloud_active_device = selected != 0 ? selected : cloud_local_device;
}

void CloudDeviceSelector::select(uint8_t use_cloud)
{
    select_cloud_device_address(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)), use_cloud);
}
