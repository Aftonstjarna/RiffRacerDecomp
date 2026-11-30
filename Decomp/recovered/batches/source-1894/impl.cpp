#include "impl.hpp"
#include <stddef.h>
extern "C" void* memmove(void*, const void*, size_t);

void NarrowStorage::move_storage_from(NarrowStorage* source) {
    if (source->capacity < 16) {
        // The original uses 32-bit unsigned wraparound for length + 1.
        uint32_t count = source->length + 1u;
        if (count != 0)
            memmove(storage, source->storage, count);
    } else {
        // Copy the four-byte pointer representation, without touching the
        // remainder of the union. This routine does not free destination storage.
        for (unsigned i = 0; i != 4; ++i)
            storage[i] = source->storage[i];
        for (unsigned i = 0; i != 4; ++i)
            source->storage[i] = 0;
    }
    length = source->length;
    capacity = source->capacity;
    source->capacity = 15;
    source->length = 0;
    source->storage[0] = 0;
}
