#include "resource.hpp"

#include <cstddef>

namespace rr::recovered::resource {
namespace {

std::uint32_t arithmetic_shift_right_3(std::uint32_t value) {
    const std::uint32_t shifted = value >> 3;
    return (value & 0x80000000u) != 0u ? (shifted | 0xe0000000u) : shifted;
}

} // namespace

void destroy_instance(ResourceInstance& instance, const ResourceHooks& hooks) {
    instance.primary_vtable_address = kPrimaryDestructorVtable;

    std::uint32_t* const vb_slot = instance.virtual_base_vtable_slot != nullptr
                                       ? instance.virtual_base_vtable_slot
                                       : &instance.secondary.vtable_address;
    *vb_slot = kSecondaryDestructorVtable;

    const std::int32_t handle = instance.slot;
    if (handle >= 0) {
        IndexPool* pool = hooks.get_pool(hooks.user_data);
        const std::int16_t dense = pool->handle_to_dense[static_cast<std::size_t>(handle)];
        PoolRecord& record = pool->records[static_cast<std::size_t>(dense)];
        --record.references;
        if (record.references == 0u) {
            // Reload slot and pool before invoking the handle-removal helper.
            const std::int32_t released = instance.slot;
            pool = hooks.get_pool(hooks.user_data);
            hooks.remove_handle(*pool, released, hooks.user_data);
        }
        instance.slot = -1;
    }

    instance.secondary.vtable_address = kSecondaryBaseVtable;
}

ResourceInstance* scalar_deleting_destructor_thunk(ResourceInstanceSecondary* secondary,
                                                   std::uint32_t flags,
                                                   const ResourceHooks& hooks) {
    auto* const self = reinterpret_cast<ResourceInstance*>(
        reinterpret_cast<std::uint8_t*>(secondary) - offsetof(ResourceInstance, secondary));
    destroy_instance(*self, hooks);
    if ((flags & 1u) != 0u && hooks.delete_object != nullptr) {
        hooks.delete_object(self, hooks.user_data);
    }
    return self;
}

void dispose_record_vector(PoolRecordVector& vector, const PoolVectorHooks& hooks) {
    PoolRecord* const first = vector.begin;
    if (first == nullptr) {
        return;
    }

    PoolRecord* const finish = vector.end;
    for (PoolRecord* current = first; current != finish; ++current) {
        if (hooks.release_slot != nullptr) {
            hooks.release_slot(*current, hooks.user_data);
        }
    }

    if (hooks.delete_storage != nullptr) {
        hooks.delete_storage(vector.begin, hooks.user_data);
    }
    vector.begin = nullptr;
    vector.end = nullptr;
    vector.capacity_end = nullptr;
}

void ensure_spare_32(VectorHeader32& header,
                     std::uint32_t count,
                     const VectorReserveHooks& hooks) {
    const std::uint32_t spare = arithmetic_shift_right_3(header.capacity_end - header.end);
    if (spare >= count) {
        return;
    }

    const std::uint32_t size = arithmetic_shift_right_3(header.end - header.begin);
    if (kMaxPoolRecords - size < count && hooks.length_error != nullptr) {
        hooks.length_error(kVectorTooLongMessage, hooks.user_data);
    }

    const std::uint32_t required = size + count;
    const std::uint32_t capacity = arithmetic_shift_right_3(header.capacity_end - header.begin);
    const std::uint32_t half = capacity >> 1;

    std::uint32_t grown = (kMaxPoolRecords - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate != nullptr) {
        hooks.reallocate(header, grown, hooks.user_data);
    }
}

} // namespace rr::recovered::resource
