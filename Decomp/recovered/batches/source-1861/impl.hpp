#ifndef RIFF_CLOUD_DEVICE_SELECT_HPP
#define RIFF_CLOUD_DEVICE_SELECT_HPP

#include <stdint.h>

// The original process holds these two 32-bit addresses in globals at
// 0xBFCD08 and 0xBFCB4C. Port integration supplies the corresponding storage.
extern uint32_t cloud_local_device;
extern uint32_t cloud_active_device;

// Only the address of this object is consumed. Its +4 subobject is selected;
// the layout and meaning of its remaining fields are outside this recovery.
struct CloudDeviceSelector {
    void select(uint8_t use_cloud);
};

// Adapter for testing arbitrary i386 ECX values, including null and wraparound.
void select_cloud_device_address(uint32_t object_address, uint8_t use_cloud);

#endif
