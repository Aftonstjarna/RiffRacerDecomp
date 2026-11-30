#include "impl.hpp"

// Game.exe VA 0x44bdd0. Records remain untouched; count arithmetic wraps.
void SPRITE_STDCALL sprite_record_release_range(SpriteRecord* first, SpriteRecord* last) {
    while (first != last) {
        SpriteReference* ref = first->reference;
        if (ref) {
            SpriteOwner* owner = reinterpret_cast<SpriteOwner*>(
                reinterpret_cast<char*>(ref) + ref->table->owner_offset);
            if (--owner->count == 0)
                owner->dispose(1);
        }
        ++first;
    }
}
