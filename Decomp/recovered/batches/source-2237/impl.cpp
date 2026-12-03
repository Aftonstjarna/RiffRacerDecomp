#include "impl.hpp"

// Original VA 0x56c910..0x56c972 (98 bytes), thiscall, no stack arguments,
// plain ret.  The original writes the elSaveDevice base vtable and enabled
// flag and the elSaveDevicePC base vtable first, then replaces the three
// virtual-table identities with the complete wsNetworkCloudStorage vtables
// and clears the remaining observed members.  EAX receives this before the
// final stores; constructors in the original toolchain return this in EAX.
//
// The sole direct caller found in the executable is VA 0x56fb47, immediately
// after operator new(0x40) at 0x56fb3a.  The object is therefore 0x40 bytes,
// matching the largest field touched at +0x3c.  The untouched gap at +0x09
// and the inline text tail beyond buffer[0] are deliberately not written.
namespace rr {
namespace recovered {

RR_METHOD wsNetworkCloudStorage::wsNetworkCloudStorage()
    : save_device_vtable(0x009f99d8u), // elSaveDevice base stage
      save_device_enabled(1),
      interface_vtable(0x009ffe24u) {   // elSaveDevicePC base stage
    primary_vtable = 0x00a00eb4u;       // complete-object primary vtable
    save_device_vtable = 0x00a00ec8u;   // complete-object +0x04 vtable
    interface_vtable = 0x00a00ec0u;     // complete-object +0x0c vtable
    state10 = 0;
    state14 = 0;
    state18 = 0;
    state1c = 0;
    state20 = 0;
    // Original store order for the inline text: capacity, length, first byte.
    text.capacity = 0x0000000fu;        // small-string capacity 15
    text.length = 0;
    text.buffer[0] = 0;
    flag3c = 0;
}

} // namespace recovered
} // namespace rr
