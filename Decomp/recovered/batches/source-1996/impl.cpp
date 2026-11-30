#include "impl.hpp"
// 0x492730, 32-bit thiscall. Names describe observed roles only.
// The range helper at 0x49a940 captures its end, but reloads begin after callbacks.
static void clear_records(WorkerRange& range) {
    WorkerRecord* cursor = range.begin;
    WorkerRecord* const end = range.end;
    while (cursor != end) {
        WorkerObject* object = cursor->object;
        if (object) {
            WorkerOwner* owner = reinterpret_cast<WorkerOwner*>(
                reinterpret_cast<char*>(object) + object->table->owner_offset);
            --owner->references;
            if (!owner->references) owner->table->release(owner, 1);
        }
        ++cursor;
    }
    range.end = range.begin;
}
void Worker::flush_slot(uint8_t flag) {
    current->flush = flag;
    current->flag1 = flag1;
    current->flag2 = flag2;
    if (flag) {
        cursor34 = cursor30;
        clear_records(records);
        cursor7c = cursor78;
        cursor88 = cursor84;
    }
    WorkerEvents* events = worker_events;
    uint32_t selected = event_index;
    events->published[selected] = current;
    worker_reset_event(events->reset_event[selected]);
    worker_set_event(events->set_event[selected]);
    if (++event_index >= 2) event_index = 0;
    WorkerClock* clock = worker_clock;
    current = 0;
    if (++clock->index >= 3) clock->index = 0;
    clock->table->advance(clock);
    uint32_t observed_clock_index = clock->index;
    ++record_index;
    clock_index = observed_clock_index;
    if (record_index >= 3) record_index = 0;
    // Three records at 0x2ca0, each 12 bytes; only the first word is cleared.
    uint32_t* word = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(this) + 0x2ca0 + record_index * 12);
    *word = 0;
    ++flush_count;
}
