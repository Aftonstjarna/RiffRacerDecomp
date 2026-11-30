#include "impl.hpp"
#include <stdint.h>

// Game.exe VA 0x44be90, RVA 0x4be90. At 0x44bc30 the caller uses this
// while reallocating a vector of 20-byte records; 0x44bdd0 releases the
// corresponding references. This operation constructs copies and does not
// release the previous destination contents.
SpriteRecord* sprite_record_copy_range(const SpriteRecord* first,
                                       const SpriteRecord* last,
                                       SpriteRecord* destination)
{
    uintptr_t out = reinterpret_cast<uintptr_t>(destination);
    while (first != last) {
        if (out != 0) {
            SpriteRecord* dst = reinterpret_cast<SpriteRecord*>(out);
            SpriteReferencedObject* object = first->object;
            dst->object = object;
            if (object != 0) {
                intptr_t offset = object->table->count_base_offset;
                uintptr_t address = reinterpret_cast<uintptr_t>(object) +
                                    static_cast<uintptr_t>(offset) + 4u;
                uint32_t* count = reinterpret_cast<uint32_t*>(address);
                ++*count;
            }
            dst->field04 = first->field04;
            dst->field08 = first->field08;
            dst->field0c = first->field0c;
            dst->field10 = first->field10;
        }
        ++first;
        // Integer arithmetic reproduces the original's null destination step:
        // only its first iteration is skipped when a longer range is supplied.
        out += sizeof(SpriteRecord);
    }
    return reinterpret_cast<SpriteRecord*>(out);
}
