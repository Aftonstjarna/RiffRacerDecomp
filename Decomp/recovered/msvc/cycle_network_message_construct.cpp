// Original wsNetworkCloudStorage constructor, VA 0x56c910, 98 bytes.
// RTTI identifies wsNetworkCloudStorage with elSaveDevice at +0x04 and
// elSaveDevicePC at +0x0c; the words below are the original Windows vtable
// identities, stored as data and not dereferenced by this routine.
// The two secondary vtable slots are written first by the base stages and
// then overwritten by the complete-object vtables. Keeping those slots
// volatile preserves both observable construction stores under /O2.
// The text member mirrors the original inlined small-string initializer,
// which stores capacity, length and the first byte in that order; the rest
// of its inline buffer and the gaps stay untouched.

struct InlineText {
    char buffer[16];    // +0x00
    unsigned length;    // +0x10
    unsigned capacity;  // +0x14
};

struct NetworkMessage {
    unsigned primary_vtable;               // +0x00
    volatile unsigned save_device_vtable;  // +0x04
    unsigned char enabled;                 // +0x08
    unsigned char reserved09[3];           // +0x09
    volatile unsigned interface_vtable;    // +0x0c
    unsigned state;                        // +0x10
    unsigned field14;                      // +0x14
    unsigned field18;                      // +0x18
    unsigned field1c;                      // +0x1c
    unsigned field20;                      // +0x20
    InlineText text;                       // +0x24
    unsigned char flag;                    // +0x3c
    unsigned char reserved3d[3];           // +0x3d
    __declspec(noinline) NetworkMessage();
};

NetworkMessage::NetworkMessage()
    : save_device_vtable(0x009f99d8), enabled(1), interface_vtable(0x009ffe24) {
    primary_vtable = 0x00a00eb4;
    save_device_vtable = 0x00a00ec8;
    interface_vtable = 0x00a00ec0;
    state = 0;
    field14 = 0;
    field18 = 0;
    field1c = 0;
    field20 = 0;
    text.capacity = 0x0f;
    text.length = 0;
    text.buffer[0] = 0;
    flag = 0;
}
