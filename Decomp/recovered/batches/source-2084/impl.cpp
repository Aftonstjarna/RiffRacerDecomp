#include "impl.hpp"

// 0x44be90 and 0x44bdd0 are the original copy/release dependencies. Kept
// local to this operation; the 17 meaningful bytes are copied individually.
static SpriteOwner* owner_of(SpriteReference* ref) {
    return reinterpret_cast<SpriteOwner*>(reinterpret_cast<char*>(ref) + ref->table->owner_offset);
}

void SpriteRecordVector::reserve_records(uint32_t capacity) {
    SpriteRecord* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x0cccccccu)
            replacement = static_cast<SpriteRecord*>(sprite_record_allocate(capacity * 20u));
        if (!replacement)
            sprite_record_allocation_failure();
    }

    // The original skips the copy only while the destination is null, then
    // advances it by 20 even on that iteration.
    uintptr_t dst_address = reinterpret_cast<uintptr_t>(replacement);
    for (SpriteRecord* src = first; src != last; ++src, dst_address += sizeof(SpriteRecord)) {
        if (dst_address) {
            SpriteRecord* dst = reinterpret_cast<SpriteRecord*>(dst_address);
            SpriteReference* ref = src->reference;
            dst->reference = ref;
            if (ref) ++owner_of(ref)->count;
            dst->field04 = src->field04;
            dst->field08 = src->field08;
            dst->field0c = src->field0c;
            dst->field10 = src->field10;
        }
    }

    // PE32 signed pointer difference divided by 20, truncating toward zero.
    int32_t byte_count = static_cast<int32_t>(static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(last) - reinterpret_cast<uintptr_t>(first)));
    int32_t count = byte_count / 20;
    if (first) {
        for (SpriteRecord* src = first; src != last; ++src) {
            SpriteReference* ref = src->reference;
            if (ref) {
                SpriteOwner* owner = owner_of(ref);
                if (--owner->count == 0) owner->dispose(1);
            }
        }
        sprite_record_deallocate(first);
    }
    first = replacement;
    capacity_end = reinterpret_cast<SpriteRecord*>(reinterpret_cast<uintptr_t>(replacement) + capacity * 20u);
    last = reinterpret_cast<SpriteRecord*>(reinterpret_cast<uintptr_t>(replacement) + static_cast<uint32_t>(count) * 20u);
}
