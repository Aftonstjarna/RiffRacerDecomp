#include "impl.hpp"

// VA 0x41db40, called by vector operations including 0x41dab9. The object
// pointer has a vbtable pointer at +4; its signed entry at +4 gives the
// displacement from object+4 to the refcounted virtual base. A zero count
// calls vtable slot zero with deleting flag 1. Neither object nor opaque is
// cleared. The object callback precedes the handle load and may mutate it.
void worker_record12_range_destroy(WorkerRecord12* first, WorkerRecord12* last) {
    for (; first != last; ++first) {
        if (first->object) {
            unsigned char* p = static_cast<unsigned char*>(first->object);
            int32_t* vbtable = *reinterpret_cast<int32_t**>(p + 4);
            WorkerRefBase* base = reinterpret_cast<WorkerRefBase*>(p + 4 + vbtable[1]);
            --base->references;
            if (base->references == 0)
                base->vtable->deleting_destructor(base, 1);
        }
        int32_t handle = first->handle;
        if (handle >= 0) {
            WorkerResourcePool& pool = worker_resource_pool_get()->pool;
            WorkerPoolRecord& record = pool.records[pool.handle_to_dense[handle]];
            --record.references;
            if (record.references == 0) {
                handle = first->handle;
                WorkerPoolSingleton* singleton = worker_resource_pool_get();
                singleton->pool.remove(handle);
            }
            first->handle = -1;
        }
    }
}
