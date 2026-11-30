#include "impl.hpp"

// VA 0x418540, original x86 thiscall. No validity or bounds checks beyond
// the negative-handle branch are present in the original.
const char* ResourceNameHandle::text() const {
    if (value < 0)
        return resource_name_empty_text;
    const ResourceNameManager* manager = resource_name_manager_get();
    const int16_t entry_index = manager->handle_to_entry[value];
    const uint32_t offset = manager->entries[entry_index].arena_offset;
    return reinterpret_cast<const char*>(resource_name_arena + 4 + offset);
}
