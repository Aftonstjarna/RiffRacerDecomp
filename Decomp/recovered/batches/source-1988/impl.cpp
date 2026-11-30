#include "impl.hpp"

// VA 0x492610. The service bindings stand for the original global at
// 0xbfcc44, the WaitForSingleObject import, and the three engine helpers.
// Read the slot index again after waiting: a returning wait can change it.
uint32_t WorkerCollectContext::collect_slot() {
    WorkerCollectOwner* owner = worker_collect_services.owner;
    uint32_t index = slot_index;
    if (!owner->skip_wait)
        worker_collect_services.wait(owner->handles[index], 0xffffffffu);
    const uint32_t result = owner->results[index];
    selected = &slots[slot_index];
    uint32_t i = 0;
    if (selected->records.end != selected->records.begin) {
        do {
            WorkerRecord* record = selected->records.begin[i];
            worker_collect_services.reset_record(record);
            if (recycled.end == recycled.capacity)
                worker_collect_services.ensure_spare(&recycled);
            if (recycled.end)
                *recycled.end = record;
            ++recycled.end;
            ++i;
        } while (i < static_cast<uint32_t>(selected->records.end - selected->records.begin));
    }
    worker_collect_services.reset_slot(selected);
    return result;
}
