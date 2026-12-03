#include "impl.hpp"

namespace rr {
namespace resource {

// Original VA 0x4533a0, 87 bytes, thiscall, no stack arguments.
//
// The routine is the non-deleting destructor body for the resource instance.
// It installs the primary vtable, stores the virtual-base vtable through the
// vbtable displacement, releases a nonnegative pool handle (decrementing the
// mapped record and calling the 0x41c090 removal helper when the count reaches
// zero), clears the handle only on that nonnegative path, and finally installs
// the base vtable at object+0x14.  Negative handle values take only the vtable
// stores; the handle word is left unchanged.
void RIFF_THISCALL ResourceInstance::destroy() {
    // The original loads the vbtable pointer before overwriting the primary
    // vptr, then loads displacement +4 from that table.  Its store address is
    // (object + 0x14) + displacement - 0x10, i.e. object + 4 + displacement.
    int32_t* const offsets = virtual_base_offsets;
    primary_vtable_address = 0x009fa558u;

    const uint32_t displacement = static_cast<uint32_t>(offsets[1]);
    const uintptr_t virtual_base_address =
        reinterpret_cast<uintptr_t>(this) + 4u + displacement;
    *reinterpret_cast<uint32_t*>(virtual_base_address) = 0x009fa50cu;

    const int32_t handle = slot;
    if (handle >= 0) {
        PoolSingleton* singleton = worker_resource_pool_get();
        IndexPool& pool = singleton->pool;
        const int16_t dense = pool.handle_to_dense[handle];
        PoolRecord& record = pool.records[dense];
        --record.references;
        if (record.references == 0u) {
            // The original reloads the handle word for the removal call.
            const int32_t released = slot;
            singleton = worker_resource_pool_get();
            singleton->pool.remove(released);
        }
        slot = -1;
    }

    secondary_vtable_address = 0x00ba20bcu;
}

} // namespace resource
} // namespace rr
