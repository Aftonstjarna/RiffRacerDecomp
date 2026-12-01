#include "impl.hpp"

// VA 0x421e00. The offset at vbtable +4 selects the reference-counted
// virtual base; its first word is a vtable, followed by the 32-bit count.
static void release_reference(WorkerReference* object) {
    char* base = reinterpret_cast<char*>(object) + object->virtual_base_offsets[1];
    uint32_t* count = reinterpret_cast<uint32_t*>(base + 4);
    --*count;
    if (*count == 0) {
        WorkerDelete* vtable = *reinterpret_cast<WorkerDelete**>(base);
        vtable[0](base, 1);
    }
}

void WorkerView::release() {
    if (resource) {
        for (unsigned i = 0; i != 4; ++i) {
            if (slots[i])
                resource->remove_slot(slots[i]);
        }
    }
    // remove_slot is an external operation and may have changed resource.
    if (resource) {
        release_reference(resource);
        resource = 0;
    }
}
