#include "impl.hpp"

// Direct original disassembly: 0x41a9a0..0x41ab2c. Callers at 0x4187f9
// and 0x4188dc pass a character-buffer address in ECX. No normalization occurs.
int32_t ResourceName::find() {
    ResourceNameDescriptor temporary;
    resource_name_temporary_make(&temporary, reinterpret_cast<const char*>(this));
    temporary.unused = 0;
    ResourceNameManager* manager = resource_name_get_manager();
    const int32_t count = manager->count;
    int32_t result = -1;
    if (count != 0) {
        const unsigned char* arena = resource_name_get_arena();
        // The original sign-extends count then compares the index as unsigned.
        for (uint32_t i = 0; i < static_cast<uint32_t>(count); ++i) {
            // The machine subtracts 32-bit pointers, arithmetic-shifts by 3,
            // and compares the resulting bit pattern as unsigned.
            const uint32_t bytes = static_cast<uint32_t>(
                reinterpret_cast<uintptr_t>(manager->entries_end) -
                reinterpret_cast<uintptr_t>(manager->entries));
            const uint32_t size = (bytes >> 3) |
                ((bytes & 0x80000000u) ? 0xe0000000u : 0u);
            if (i >= size) resource_name_bounds_failure();
            const unsigned char* a = arena + manager->entries[i].offset + 4;
            const unsigned char* b = arena + temporary.offset + 4;
            while (*a == *b && *a) { ++a; ++b; }
            if (*a == *b) {
                result = manager->values[i];
                break;
            }
        }
    }
    resource_name_temporary_release(&temporary);
    return result;
}
