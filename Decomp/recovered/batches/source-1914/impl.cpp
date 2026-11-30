#include "impl.hpp"

// Game.exe 0x455010, i386 thiscall. Caller at 0x48b934
// passes a pointer to a four-byte resource-name handle. The helper may change
// either handle, hence the original reloads both across the removal call.
void UiVisual::set_handle(const ResourceHandle& source) {
    int32_t old = handle;
    if (old != source.value) {
        if (old >= 0) {
            ResourcePool& pool = ui_resource_manager_get()->pool;
            ResourceRecord& record = pool.records[pool.handle_to_dense[old]];
            --record.references; // unsigned word preserves i386 wraparound
            if (record.references == 0) {
                old = handle;
                ui_resource_manager_get()->pool.remove(old);
            }
        }
        int32_t next_handle = source.value;
        handle = next_handle;
        if (next_handle >= 0) {
            ResourcePool& pool = ui_resource_manager_get()->pool;
            ++pool.records[pool.handle_to_dense[next_handle]].references;
        }
    }
    dirty_flags |= 0x1000u;
    ui_visual_mark_chain(this);
}
