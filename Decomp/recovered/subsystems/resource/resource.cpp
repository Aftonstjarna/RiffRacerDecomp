#include "resource.hpp"

#include <cstddef>

namespace rr::recovered::resource {
namespace {

std::uint32_t arithmetic_shift_right_3(std::uint32_t value) {
    const std::uint32_t shifted = value >> 3;
    return (value & 0x80000000u) != 0u ? (shifted | 0xe0000000u) : shifted;
}

VirtualRefBase* resolve_slot_base(SlotRefObject* obj, const SlotRefVectorHooks& hooks) {
    if (hooks.resolve_base != nullptr) {
        return hooks.resolve_base(obj, hooks.user_data);
    }
    if (obj->vbtable == nullptr) {
        return nullptr;
    }
    auto* const addr = reinterpret_cast<std::uint8_t*>(obj) + obj->vbtable[1];
    return reinterpret_cast<VirtualRefBase*>(addr);
}

void release_slot_ref(SlotRefObject* obj, const SlotRefVectorHooks& hooks) {
    if (obj == nullptr) {
        return;
    }
    VirtualRefBase* const base = resolve_slot_base(obj, hooks);
    if (base == nullptr) {
        return;
    }
    --base->ref_count;
    if (base->ref_count == 0u && hooks.destroy_base != nullptr) {
        hooks.destroy_base(base, 1u, hooks.user_data);
    }
}

void retain_slot_ref(SlotRefObject* obj, const SlotRefVectorHooks& hooks) {
    if (obj == nullptr) {
        return;
    }
    VirtualRefBase* const base = resolve_slot_base(obj, hooks);
    if (base != nullptr) {
        ++base->ref_count;
    }
}

SlotRefObject** acquire_slot_ref(SlotRefObject* obj, SlotRefObject** out) {
    if (out == nullptr) {
        return nullptr;
    }
    *out = obj;
    retain_slot_ref(obj, SlotRefVectorHooks{});
    return out;
}

std::uint32_t slot_vector_size(const SlotRefVector& vec) {
    return static_cast<std::uint32_t>(vec.end - vec.begin);
}

void remove_tail_slots(SlotRefVector& vec,
                       std::uint32_t count,
                       const SlotRefVectorHooks& hooks) {
    SlotRefObject** const old_end = vec.end;
    SlotRefObject** const new_end = old_end - count;
    for (SlotRefObject** slot = new_end; slot != old_end; ++slot) {
        release_slot_ref(*slot, hooks);
    }
    vec.end = new_end;
}

void ensure_spare_slots(SlotRefVector& vec,
                        std::uint32_t count,
                        const SlotRefVectorHooks& hooks) {
    const std::uint32_t spare = static_cast<std::uint32_t>(vec.capacity_end - vec.end);
    if (spare >= count) {
        return;
    }

    const std::uint32_t size = slot_vector_size(vec);
    if (kMaxSlotRefs - size < count && hooks.length_error != nullptr) {
        hooks.length_error(kVectorTooLongMessage, hooks.user_data);
    }

    const std::uint32_t required = size + count;
    const std::uint32_t capacity = static_cast<std::uint32_t>(vec.capacity_end - vec.begin);
    const std::uint32_t half = capacity >> 1;

    std::uint32_t grown = (kMaxSlotRefs - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate != nullptr) {
        hooks.reallocate(vec, grown, hooks.user_data);
    }
}

void zero_initialize_slots(SlotRefObject** first, std::uint32_t count) {
    if (first == nullptr) {
        return;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        first[i] = nullptr;
    }
}

void release_storage_on_unwind(SlotRefVector& vec, const SlotRefVectorHooks& hooks) {
    if (vec.begin == nullptr) {
        return;
    }
    for (SlotRefObject** slot = vec.begin; slot != vec.end; ++slot) {
        release_slot_ref(*slot, hooks);
    }
    if (hooks.delete_storage != nullptr) {
        hooks.delete_storage(vec.begin, hooks.user_data);
    }
    vec.begin = nullptr;
    vec.end = nullptr;
    vec.capacity_end = nullptr;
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

void acquire_table_resource(const ResourceTable& table,
                            RefCountedResource** out,
                            std::uint32_t index) {
    RefCountedResource* const item = table.entries[index];
    *out = item;
    if (item != nullptr) {
        ++item->ref_count;
    }
}

void release_resource_reference(RefCountedResource* const* slot,
                                const RefCountHooks& hooks) {
    if (slot == nullptr || *slot == nullptr) {
        return;
    }
    RefCountedResource* const obj = *slot;
    --obj->ref_count;
    if (obj->ref_count == 0u && hooks.destroy != nullptr) {
        hooks.destroy(obj, 1u, hooks.user_data);
    }
}

void release_virtual_base_reference_slot(VirtualBaseRefObject* const* slot,
                                         const VirtualBaseRefHooks& hooks) {
    if (slot == nullptr || *slot == nullptr) {
        return;
    }
    VirtualBaseRefObject* const obj = *slot;
    VirtualRefBase* base = nullptr;
    if (hooks.resolve_base != nullptr) {
        base = hooks.resolve_base(obj, hooks.user_data);
    } else if (obj->vbtable != nullptr) {
        auto* const addr = reinterpret_cast<std::uint8_t*>(&obj->vbtable) + obj->vbtable[1];
        base = reinterpret_cast<VirtualRefBase*>(addr);
    }
    if (base == nullptr) {
        return;
    }
    --base->ref_count;
    if (base->ref_count == 0u && hooks.destroy != nullptr) {
        hooks.destroy(base, 1u, hooks.user_data);
    }
}

void resize_reference_vector(SlotRefVector& vec,
                             std::uint32_t new_size,
                             const SlotRefVectorHooks& hooks) {
    const std::uint32_t current_size = slot_vector_size(vec);
    if (current_size > new_size) {
        remove_tail_slots(vec, current_size - new_size, hooks);
        return;
    }
    if (current_size == new_size) {
        return;
    }

    ensure_spare_slots(vec, new_size - current_size, hooks);

    try {
        const std::uint32_t current_after_reserve = slot_vector_size(vec);
        const std::uint32_t zero_count = new_size - current_after_reserve;
        if (hooks.zero_initialize != nullptr) {
            hooks.zero_initialize(vec.end, zero_count, hooks.user_data);
        } else {
            zero_initialize_slots(vec.end, zero_count);
        }

        // Reload begin/end after zero-initialization before advancing end.
        const std::uint32_t current_after_zero = slot_vector_size(vec);
        vec.end = vec.end + (new_size - current_after_zero);
    } catch (...) {
        release_storage_on_unwind(vec, hooks);
        throw;
    }
}

void remove_worker_slot(WorkerSlotOwner& owner,
                        SlotRefObject* target,
                        const WorkerSlotRemoveHooks& hooks) {
    if ((owner.flags & kWorkerFlagExternalNotify) != 0u && hooks.notify_flag_1000 != nullptr) {
        hooks.notify_flag_1000(hooks.vector_hooks.user_data);
    }

    std::uint32_t count = slot_vector_size(owner.slots);
    if (count == 0u) {
        return;
    }

    std::uint32_t last = count - 1u;
    for (std::uint32_t i = 0u; i < count; ++i) {
        SlotRefObject** const slot_ptr = owner.slots.begin + i;
        if (*slot_ptr != target) {
            continue;
        }

        SlotRefObject* const matched = *slot_ptr;
        if (matched != nullptr) {
            release_slot_ref(matched, hooks.vector_hooks);
            *slot_ptr = nullptr;
        }

        for (std::uint32_t j = i; j < last; ++j) {
            SlotRefObject** const cur_ptr = owner.slots.begin + j;
            SlotRefObject* const cur = *cur_ptr;
            SlotRefObject* const next = cur_ptr[1];
            if (cur != next) {
                if (cur != nullptr) {
                    release_slot_ref(cur, hooks.vector_hooks);
                }
                *cur_ptr = next;
                if (next != nullptr) {
                    retain_slot_ref(next, hooks.vector_hooks);
                }
            }

            // Reload begin from owner before reading and clearing slot j + 1.
            SlotRefObject** const reloaded_next_ptr = owner.slots.begin + j + 1u;
            SlotRefObject* const reloaded_next = *reloaded_next_ptr;
            if (reloaded_next != nullptr) {
                release_slot_ref(reloaded_next, hooks.vector_hooks);
                *reloaded_next_ptr = nullptr;
            }
        }

        resize_reference_vector(owner.slots, last, hooks.vector_hooks);
        --count;
        --last;
    }
}

WorkerGlobalRecord* construct_worker_global_record(WorkerGlobalRecord& record,
                                                   const WorkerGlobalRecordHooks& hooks) {
    record.field_00 = -1;
    record.field_04 = 0u;
    record.field_08 = -1;
    record.field_0c = 0u;
    for (auto& field : record.fields_30_through_64) {
        field = 0u;
    }
    record.field_468 = 0u;
    record.name[0] = '\0';

    for (std::size_t i = 0; i < 0x100; ++i) {
        record.table_a[i] = 0u;
        record.table_b[i] = 0u;
    }

    if (hooks.format != nullptr) {
        hooks.format(record.name,
                     sizeof(record.name),
                     hooks.format_literal,
                     hooks.value_literal,
                     hooks.user_data);
    }
    return &record;
}

SlotRefObject** acquire_owner_handle5c(const OwnerHandle5c& owner, SlotRefObject** out) {
    return acquire_slot_ref(owner.handle_5c, out);
}

SlotRefObject** acquire_owner_slot58(const OwnerSlot58& owner, SlotRefObject** out) {
    return acquire_slot_ref(owner.slot_58, out);
}

} // namespace rr::recovered::resource
