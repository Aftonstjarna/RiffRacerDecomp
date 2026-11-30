#include "impl.hpp"

// VA 0x442880, 32-bit thiscall. Preserve the source slot's index before
// growth, since a reference into the vector may move when it is reallocated.
// Caller 0x4427e0 writes and retains its result, then appends that slot to
// the vector at owner +8. Its concrete owner and element types are unknown.
void ResourceRecordVector::append(ResourceRecord* const* source) {
    uintptr_t source_address = reinterpret_cast<uintptr_t>(source);
    uintptr_t begin_address = reinterpret_cast<uintptr_t>(begin);
    uintptr_t end_address = reinterpret_cast<uintptr_t>(end);
    const bool internal = source_address < end_address && source_address >= begin_address;
    uint32_t index = 0;
    if (internal) {
        // The original uses a signed 32-bit arithmetic shift after subtraction.
        uint32_t difference = static_cast<uint32_t>(source_address - begin_address);
        index = (difference >> 2) | ((difference & 0x80000000u) ? 0xc0000000u : 0u);
    }
    if (end == capacity_end) resource_record_ensure_spare(*this);
    if (end != 0) {
        ResourceRecord* value = internal ? begin[index] : *source;
        *end = value;
        if (value != 0) {
            unsigned char* object = reinterpret_cast<unsigned char*>(value);
            const unsigned char* table = *reinterpret_cast<const unsigned char* const*>(object);
            int32_t offset = *reinterpret_cast<const int32_t*>(table + 4);
            uint32_t* count = reinterpret_cast<uint32_t*>(object + offset + 4);
            ++*count;
        }
    }
    // The original advances even when the destination was null.
    end = reinterpret_cast<ResourceRecord**>(reinterpret_cast<uintptr_t>(end) + 4u);
}
