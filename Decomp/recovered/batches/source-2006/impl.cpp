#include "impl.hpp"

// VA 0x457bb0.  The vector and intrusive reference operations are those
// visible in the original x86 routine; class and service names are provisional.
static ReferenceBase* reference_base(ViewContent* value) {
    return reinterpret_cast<ReferenceBase*>(
        reinterpret_cast<unsigned char*>(value) + value->virtual_base_offsets[1]);
}
static void retain(ViewContent* value) {
    if (value) ++reference_base(value)->references;
}
static void release(ViewContent* value) {
    if (value) {
        ReferenceBase* base = reference_base(value);
        if (--base->references == 0) base->vtable[0](base, 1);
    }
}

void Viewport::add_content(ViewContent* value) {
    if (flags & 0x1000) {
        ViewportService* service = viewport_service;
        service->vtable[0x168 / 4](service);
    }

    for (ViewContent** p = content.begin; p != content.end; ++p)
        if (*p == value) return;

    // A temporary strong reference survives vector reallocation. The slot
    // construction retains again; destruction of the temporary releases it.
    retain(value);
    if (content.end == content.capacity_end) content_vector_grow(content, 1);
    if (content.end) {
        *content.end = value;
        retain(value);
    }
    ++content.end;
    release(value);
}
