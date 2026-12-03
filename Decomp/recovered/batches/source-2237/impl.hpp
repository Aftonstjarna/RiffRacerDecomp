#pragma once
// Readable recovery of the original wsNetworkCloudStorage constructor
// (Game.exe VA 0x56c910, RVA 0x16c910, 98 bytes).
//
// Provenance: direct original disassembly, the accepted fragment
// Decomp/native/network_message_construct.S, and the adjacent allocation
// site at 0x56fb3a (operator new with size 0x40).  RTTI in the original
// image names this class wsNetworkCloudStorage and its base vtables
// elSaveDevice / elSaveDevicePC.  No virtual calls, allocations, or other
// external services are performed by the constructor itself.
#include <stdint.h>

// MSVC x86 member functions already use thiscall.  GCC needs the explicit
// attribute so the recovered constructor receives this in ECX, matching the
// original routine, instead of on the stack.
#if defined(_MSC_VER)
#define RR_METHOD __declspec(noinline)
#else
#define RR_METHOD __attribute__((thiscall, noinline))
#endif

namespace rr {
namespace recovered {

// Inline narrow-string storage used at offsets 0x24..0x3b.  The constructor
// only clears the first character, length, and sets the small-buffer
// capacity.  Bytes buffer[1..15] retain whatever the caller supplied.
struct InlineNarrowText {
    unsigned char buffer[16];  // +0x00 (object +0x24)
    uint32_t length;           // +0x10 (object +0x34)
    uint32_t capacity;         // +0x14 (object +0x38)
};

// Observed 0x40-byte object prefix.  The allocation site allocates exactly
// 0x40 bytes, so this is the complete object size for this class instance.
// Virtual dispatch is not used by the constructor; the original Windows
// vtable identities are stored as plain data, as the original routine does.
// The two secondary slots are volatile to keep both construction stores
// (base stage followed by complete-object stage) observable under /O2.
class wsNetworkCloudStorage {
public:
    uint32_t primary_vtable;              // +0x00
    volatile uint32_t save_device_vtable; // +0x04
    uint8_t save_device_enabled;          // +0x08
    uint8_t reserved09[3];                // +0x09..0x0b (untouched)
    volatile uint32_t interface_vtable;   // +0x0c
    uint32_t state10;                     // +0x10
    uint32_t state14;                     // +0x14
    uint32_t state18;                     // +0x18
    uint32_t state1c;                     // +0x1c
    uint32_t state20;                     // +0x20
    InlineNarrowText text;                // +0x24..0x3b
    uint8_t flag3c;                       // +0x3c
    uint8_t reserved3d[3];                // +0x3d..0x3f (untouched)

    RR_METHOD wsNetworkCloudStorage();
};

static_assert(sizeof(InlineNarrowText) == 0x18, "inline text layout");
static_assert(sizeof(wsNetworkCloudStorage) == 0x40, "observed object size");

} // namespace recovered
} // namespace rr
