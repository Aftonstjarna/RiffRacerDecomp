#include "impl.hpp"

// VA 0x43f1b0, Game.exe SHA-256
// 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
// The table adjustment identifies a possibly different base subobject.
static ResourceControl* control_of(ResourceInterface* resource) {
    int32_t adjustment;
    // Read the 32-bit word without depending on table pointer aliasing.
    unsigned char* dst = reinterpret_cast<unsigned char*>(&adjustment);
    for (unsigned i = 0; i < sizeof(adjustment); ++i)
        dst[i] = resource->adjustment_table[4 + i];
    return reinterpret_cast<ResourceControl*>(reinterpret_cast<unsigned char*>(resource) + adjustment);
}
static void release(ResourceInterface* resource) {
    ResourceControl* control = control_of(resource);
    --control->references; // unsigned arithmetic preserves x86 wraparound
    if (control->references == 0)
        control->vtable->destroy(control, 1);
}
void RESOURCE_THISCALL ResourceOwner::assign_consume(ResourceInterface* incoming) {
    if (slot != incoming) {
        if (slot) release(slot);
        slot = incoming;
        if (incoming) ++control_of(incoming)->references;
    }
    if (incoming) release(incoming);
}
