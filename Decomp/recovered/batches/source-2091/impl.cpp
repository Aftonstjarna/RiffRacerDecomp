#include "impl.hpp"

// Game.exe VA 0x43f070. A caller at 0x44046e passes the address of
// a stack index and a second, unobserved argument. The original returns no
// established value. Negative indices are treated as absent.
void ResourceIndexObject::assign_index(const int32_t* source, uint32_t unused) {
    (void)unused;
    int32_t old = index;
    if (old != *source) {
        if (old >= 0) {
            ResourcePool& pool = animation_resource_singleton_get()->pool;
            ResourceRecord& record = pool.records[pool.handle_to_dense[old]];
            --record.references;
            if (record.references == 0) {
                old = index;
                animation_resource_singleton_get()->pool.remove(old);
            }
        }
        int32_t next = *source;
        index = next;
        if (next >= 0) {
            ResourcePool& pool = animation_resource_singleton_get()->pool;
            ++pool.records[pool.handle_to_dense[next]].references;
        }
    }
    dirty = 1;
}
