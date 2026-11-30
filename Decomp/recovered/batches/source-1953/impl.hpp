#ifndef RESOURCE_SLOT_5C_HPP
#define RESOURCE_SLOT_5C_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RESOURCE_THISCALL __thiscall
#elif defined(__i386__)
#define RESOURCE_THISCALL __attribute__((thiscall))
#else
#define RESOURCE_THISCALL
#endif

// The original is a 32-bit layout. The first pointer selects a table whose
// second word is a signed byte adjustment to the reference-counted subobject.
struct ResourceInterface {
    const unsigned char* adjustment_table;
};
struct ResourceControl;
typedef void (RESOURCE_THISCALL *ResourceDestroy)(ResourceControl*, unsigned);
struct ResourceControlVtable {
    ResourceDestroy destroy;
};
struct ResourceControl {
    const ResourceControlVtable* vtable;
    uint32_t references;
};
struct ResourceOwner {
    unsigned char unknown[0x5c];
    ResourceInterface* slot;
    void RESOURCE_THISCALL assign_consume(ResourceInterface* incoming);
};
#endif
