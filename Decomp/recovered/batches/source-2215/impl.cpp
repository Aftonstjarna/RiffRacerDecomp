#include "impl.hpp"

// Game.exe 0x419ec0. ECX is the first byte of a NUL-terminated name.
// The caller at 0x418079 passes the selected inline/heap string buffer.
int32_t ResourceNameInput::lookup() const {
    const char* name = reinterpret_cast<const char*>(this);
    ResourceNameTemporary temporary(name);
    temporary.unused = 0;
    ResourceNameSingleton* singleton = resource_name_singleton_get();
    // A negative int16 count is sign-extended and then used as an unsigned
    // loop bound by the original. Such a state normally fails the vector check.
    uint32_t count = static_cast<uint32_t>(static_cast<int32_t>(singleton->count));
    if (count == 0) return -1;
    singleton = resource_name_singleton_current();
    const char* arena = resource_name_arena_base();
    for (uint32_t i = 0; i < count; ++i) {
        if (!singleton) {
            singleton = resource_name_singleton_get();
            arena = resource_name_arena_base();
        }
        // Original computes an arithmetic right shift of the byte difference,
        // then compares the resulting 32-bit value as unsigned.
        intptr_t bytes = reinterpret_cast<intptr_t>(singleton->records_end) -
                         reinterpret_cast<intptr_t>(singleton->records);
        uint32_t available = static_cast<uint32_t>(bytes >> 3);
        if (i >= available) resource_name_index_out_of_range();
        const unsigned char* a = reinterpret_cast<const unsigned char*>(arena + 4 + singleton->records[i].arena_offset);
        const unsigned char* b = reinterpret_cast<const unsigned char*>(arena + 4 + temporary.offset);
        while (*a && *a == *b) { ++a; ++b; }
        if (*a == *b) {
            if (!singleton) singleton = resource_name_singleton_get();
            return singleton->dense_to_handle[i];
        }
    }
    return -1;
}
