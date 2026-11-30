#include "impl.hpp"
#include <stddef.h>

int32_t ResourceName::find_worker() {
    PooledName temporary;
    find_name_make(&temporary, reinterpret_cast<const char*>(this));
    temporary.value = 0;
    int32_t result = -1;
    const int32_t count = find_name_get_manager()->count;
    if (count != 0) {
        WorkerResourceManager* manager = find_name_singleton;
        unsigned char* arena = find_name_arena;
        uint32_t i = 0;
        do {
            if (!manager) {
                manager = find_name_ensure_singleton();
                arena = find_name_arena;
            }
            // Original computes the signed byte distance, arithmetic-shifts by
            // three, and compares it as unsigned. Valid vectors have begin <= end.
            const intptr_t byte_count = reinterpret_cast<intptr_t>(manager->records_end) -
                                         reinterpret_cast<intptr_t>(manager->records);
            const uint32_t available = static_cast<uint32_t>(byte_count >> 3);
            if (i >= available)
                find_name_bounds_failure();
            const char* a = reinterpret_cast<const char*>(arena + 4 + manager->records[i].offset);
            const char* b = reinterpret_cast<const char*>(arena + 4 + temporary.offset);
            while (*a && *a == *b) { ++a; ++b; }
            if (*a == *b) {
                if (!manager)
                    manager = find_name_ensure_singleton();
                result = manager->reverse[i];
                break;
            }
            ++i;
        } while (i < static_cast<uint32_t>(count));
    }
    find_name_release(&temporary);
    return result;
}
