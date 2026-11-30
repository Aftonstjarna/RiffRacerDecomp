#include "impl.hpp"

// Game.exe 0x43f140, i386 thiscall. Callers at 0x4401eb and 0x452712
// pass a pointer to a four-byte resource-name handle. The helper may change
// either handle, hence the original reloads both across the removal call.
void WorkerResource::set_handle(const ResourceHandle& source) {
    int32_t old = handle;
    if (old != source.value) {
        if (old >= 0) {
            ResourcePool& pool = worker_resource_manager_get()->pool;
            ResourceRecord& record = pool.records[pool.handle_to_dense[old]];
            --record.references; // unsigned word preserves i386 wraparound
            if (record.references == 0) {
                old = handle;
                worker_resource_manager_get()->pool.remove(old);
            }
        }
        int32_t next_handle = source.value;
        handle = next_handle;
        if (next_handle >= 0) {
            ResourcePool& pool = worker_resource_manager_get()->pool;
            ++pool.records[pool.handle_to_dense[next_handle]].references;
        }
    }
    worker_resource_mark_chain(this);
}
