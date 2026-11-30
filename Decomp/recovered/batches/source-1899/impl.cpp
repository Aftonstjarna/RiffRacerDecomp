#include "impl.hpp"

// Game.exe VA 0x4183c0, thiscall; callers include 0x41f86b,
// 0x41f90b and 0x41f9ab. A negative value is an invalid handle.
// Mapping entries are signed 16-bit dense indices; counters wrap as 32-bit
// machine words. The helper may mutate the pool and the source, so reload
// both the destination before removal and source after removal as observed.
UiHandle& UiHandle::assign(const UiHandle& source) {
    int32_t old = value;
    if (old != source.value) {
        if (old >= 0) {
            UiResourcePool& pool = ui_resource_singleton_get()->pool;
            UiPoolRecord& record = pool.records[pool.handle_to_dense[old]];
            --record.references;
            if (record.references == 0) {
                old = value;
                UiPoolSingleton* singleton = ui_resource_singleton_get();
                singleton->pool.remove(old);
            }
        }
        int32_t next = source.value;
        value = next;
        if (next >= 0) {
            UiResourcePool& pool = ui_resource_singleton_get()->pool;
            ++pool.records[pool.handle_to_dense[next]].references;
        }
    }
    return *this;
}
