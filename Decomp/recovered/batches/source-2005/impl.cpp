#include "impl.hpp"
// Game.exe VA 0x498f50. Field names describe observations, not proven types.
// Calls at 0x492610 and 0x492730 are supplied by the surrounding engine.
void CleanupWorker::prepare_cleanup() {
    uint32_t saved = 0;
    if (active) {
        saved = saved_cc;
        cleanup_services.wait(event_c8, 0xffffffffu);
        cleanup_services.set_event(event_c0);
        cleanup_services.wait(event_c4, 0xffffffffu);
        cleanup_services.reset_event(event_c8);
        saved_cc = 0;
        active = 0;
    }
    mark_slot0 = 1;
    mark_slot1 = 1;
    for (unsigned i = 0; i != 2; ++i) {
        cleanup_services.collect(this);
        cleanup_services.flush(this, 1);
    }
    CleanupList* list = *cleanup_services.list;
    for (uint32_t i = 0; i < static_cast<uint32_t>(list->end - list->begin); ++i)
        list->begin[i]->mark = 1;
    cursor34 = cursor30;
    CleanupRecord* end = records_end;
    for (CleanupRecord* record = records_begin; record != end; ++record) {
        CleanupObject* object = record->object;
        if (object) {
            CleanupOwner* owner = reinterpret_cast<CleanupOwner*>(
                reinterpret_cast<uint8_t*>(object) + object->vtable->owner_offset);
            --owner->references;
            if (!owner->references) owner->vtable->release(owner, 1);
        }
    }
    records_end = records_begin;
    cursor7c = cursor78;
    cursor88 = cursor84;
    if (saved && !active) {
        active = 1;
        saved_cc = saved;
        cleanup_services.set_event(event_c0);
    }
}
