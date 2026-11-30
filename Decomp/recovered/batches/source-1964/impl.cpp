#include "impl.hpp"

// VA 0x41dde0: reference points at an object with a displacement table at
// +4. Its second table word locates the reference-counted subobject relative
// to reference+4. The first virtual method is called with deleting flag 1.
void WorkerRecord12::destroy_one() {
    if (reference) {
        char* base = static_cast<char*>(reference);
        const int32_t* offsets = *reinterpret_cast<const int32_t**>(base + 4);
        char* counted = base + 4 + offsets[1];
        uint32_t* count = reinterpret_cast<uint32_t*>(counted + 4);
        --*count;
        if (*count == 0) {
            typedef void (RECORD_THISCALL *Destroy)(void*, int);
            Destroy* table = *reinterpret_cast<Destroy**>(counted);
            table[0](counted, 1);
        }
    }
    int32_t index = handle;
    if (index >= 0) {
        WorkerPool* pool = worker_record_pool_get();
        int16_t dense = pool->handle_to_index[index];
        if (--pool->entries[dense].references == 0) {
            index = handle;
            pool = worker_record_pool_get();
            reinterpret_cast<WorkerResourceManager*>(reinterpret_cast<char*>(pool) + 4)->remove(index);
        }
        handle = -1;
    }
}
