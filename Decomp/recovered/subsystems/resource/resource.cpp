#include "resource.hpp"

#include <cmath>
#include <cstddef>
#include <cstring>

namespace rr::recovered::resource {
namespace {

std::uint32_t arithmetic_shift_right(std::uint32_t value, unsigned shift) {
    const std::uint32_t shifted = value >> shift;
    const std::uint32_t sign_mask =
        (value & 0x80000000u) != 0u ? (~0u << (32u - shift)) : 0u;
    return shifted | sign_mask;
}

std::uint32_t arithmetic_shift_right_3(std::uint32_t value) {
    return arithmetic_shift_right(value, 3u);
}

std::uint32_t ptr_byte_diff32(const void* end_ptr, const void* begin_ptr) {
    return static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(end_ptr) -
        reinterpret_cast<std::uintptr_t>(begin_ptr));
}

std::int32_t signed_div32(std::uint32_t difference, std::uint32_t divisor) {
    if (difference <= 0x7fffffffu) {
        return static_cast<std::int32_t>(difference / divisor);
    }
    return -static_cast<std::int32_t>((0u - difference) / divisor);
}

void copy_group_ordered(const std::uint8_t* source,
                        std::uint8_t* destination,
                        std::size_t count) {
    volatile std::uint8_t staged[16];
    for (std::size_t i = 0; i != count; ++i) {
        staged[i] = source[i];
    }
    for (std::size_t i = 0; i != count; ++i) {
        destination[i] = staged[i];
    }
}

VirtualRefBase* resolve_virtual_base(VirtualBaseRefObject* obj,
                                     const VirtualBaseRefHooks& hooks) {
    if (hooks.resolve_base != nullptr) {
        return hooks.resolve_base(obj, hooks.user_data);
    }
    if (obj->vbtable == nullptr) {
        return nullptr;
    }
    auto* const addr = reinterpret_cast<std::uint8_t*>(&obj->vbtable) + obj->vbtable[1];
    return reinterpret_cast<VirtualRefBase*>(addr);
}

std::int32_t record_vector_count(const PoolRecordVector& vec) {
    return static_cast<std::int32_t>(
        arithmetic_shift_right_3(ptr_byte_diff32(vec.end, vec.begin)));
}

std::int32_t int16_vector_count(const Int16Vector& vec) {
    return static_cast<std::int32_t>(
        arithmetic_shift_right(ptr_byte_diff32(vec.end, vec.begin), 1u));
}

std::int32_t rounded_growth_capacity(std::int32_t index) {
    return static_cast<std::int32_t>(
        (static_cast<std::uint32_t>(index) + 8u) & 0xfffffff8u);
}

VirtualRefBase* resolve_slot_base(SlotRefObject* obj,
                                  ResolveSlotBaseFn resolve_fn,
                                  void* user_data) {
    if (resolve_fn != nullptr) {
        return resolve_fn(obj, user_data);
    }
    if (obj->vbtable == nullptr) {
        return nullptr;
    }
    auto* const addr = reinterpret_cast<std::uint8_t*>(obj) + obj->vbtable[1];
    return reinterpret_cast<VirtualRefBase*>(addr);
}

void release_slot_ref(SlotRefObject* obj,
                      ResolveSlotBaseFn resolve_fn,
                      DestroyVirtualBaseFn destroy_fn,
                      void* user_data) {
    if (obj == nullptr) {
        return;
    }
    VirtualRefBase* const base = resolve_slot_base(obj, resolve_fn, user_data);
    if (base == nullptr) {
        return;
    }
    --base->ref_count;
    if (base->ref_count == 0u && destroy_fn != nullptr) {
        destroy_fn(base, 1u, user_data);
    }
}

void retain_slot_ref(SlotRefObject* obj, ResolveSlotBaseFn resolve_fn, void* user_data) {
    if (obj == nullptr) {
        return;
    }
    VirtualRefBase* const base = resolve_slot_base(obj, resolve_fn, user_data);
    if (base != nullptr) {
        ++base->ref_count;
    }
}

void release_slot_ref(SlotRefObject* obj, const SlotRefVectorHooks& hooks) {
    release_slot_ref(obj, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
}

void retain_slot_ref(SlotRefObject* obj, const SlotRefVectorHooks& hooks) {
    retain_slot_ref(obj, hooks.resolve_base, hooks.user_data);
}

SlotRefObject** acquire_slot_ref(SlotRefObject* obj, SlotRefObject** out) {
    if (out == nullptr) {
        return nullptr;
    }
    *out = obj;
    retain_slot_ref(obj, nullptr, nullptr);
    return out;
}

void update_bitmap_bit(const ResourceBitmap& bitmap, std::uint32_t bit, bool value) {
    if (bit < bitmap.bit_count && bitmap.words != nullptr) {
        const std::uint32_t word = bit >> 5;
        const std::uint32_t mask = 1u << (bit & 31u);
        bitmap.words[word] &= ~mask;
        if (value) {
            bitmap.words[word] |= mask;
        }
    }
}

std::uint32_t resource_base_even_bit(const ResourceBase& object,
                                     const ResourceBitmap& bitmap) {
    const std::uint32_t address =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&object));
    return ((address - bitmap.pool_base) >> 5) * 2u;
}

std::int32_t insert_pooled_resource_name_impl(const char* name,
                                              const ResourceNamePoolInsertHooks& hooks) {
    PoolRecord temporary{0, 0};
    if (hooks.arena_slot != nullptr && *hooks.arena_slot == nullptr &&
        hooks.allocate_arena != nullptr) {
        auto* const arena = static_cast<std::uint8_t*>(
            hooks.allocate_arena(kPoolArenaSize, hooks.user_data));
        *hooks.arena_slot = arena;
        if (arena != nullptr) {
            if (hooks.zero_arena != nullptr) {
                hooks.zero_arena(arena, kPoolArenaSize, hooks.user_data);
            } else {
                std::memset(arena, 0, kPoolArenaSize);
            }
            std::memcpy(arena, &kPoolArenaInitialHeader0, sizeof(kPoolArenaInitialHeader0));
            std::memcpy(arena + 8u, &kPoolArenaInitialHeader8, sizeof(kPoolArenaInitialHeader8));
        }
    }
    if (hooks.allocate_pool_string != nullptr) {
        hooks.allocate_pool_string(temporary, name, hooks.user_data);
    }
    ResourceManager* const manager =
        hooks.get_manager != nullptr ? hooks.get_manager(hooks.user_data) : nullptr;
    std::int32_t result = -1;
    if (manager != nullptr && hooks.insert_record != nullptr) {
        result = hooks.insert_record(*manager, &temporary, hooks.user_data);
    }
    if (hooks.release_pool_slot != nullptr) {
        hooks.release_pool_slot(temporary, hooks.user_data);
    }
    return result;
}

struct PoolSlotGuard {
    PoolRecord& slot;
    const ResourceNameFindHooks& hooks;
    bool armed = true;

    ~PoolSlotGuard() {
        if (armed && hooks.release_pool_slot != nullptr) {
            hooks.release_pool_slot(slot, hooks.user_data);
        }
    }
};

std::int32_t find_resource_name_impl(const char* name,
                                     const ResourceNameFindHooks& hooks,
                                     bool use_raii_cleanup) {
    PoolRecord temporary{0, 0};
    PoolSlotGuard guard{temporary, hooks, use_raii_cleanup};
    if (hooks.allocate_pool_string != nullptr) {
        hooks.allocate_pool_string(temporary, name, hooks.user_data);
    }
    temporary.references = 0u;

    ResourceManagerSingleton* const manager =
        hooks.get_singleton != nullptr ? hooks.get_singleton(hooks.user_data) : nullptr;
    const std::int32_t count =
        manager != nullptr ? static_cast<std::int16_t>(manager->pool.live_records) : 0;
    std::int32_t result = -1;

    if (count != 0) {
        ResourceManagerSingleton* current =
            hooks.get_current_singleton != nullptr
                ? hooks.get_current_singleton(hooks.user_data)
                : manager;
        const std::uint8_t* arena =
            hooks.get_arena != nullptr ? hooks.get_arena(hooks.user_data) : nullptr;
        const std::uint32_t limit = static_cast<std::uint32_t>(count);

        for (std::uint32_t i = 0u; i < limit; ++i) {
            if (current == nullptr) {
                current = hooks.get_singleton != nullptr
                              ? hooks.get_singleton(hooks.user_data)
                              : nullptr;
                arena = hooks.get_arena != nullptr
                            ? hooks.get_arena(hooks.user_data)
                            : nullptr;
            }
            const std::uint32_t available =
                static_cast<std::uint32_t>(record_vector_count(current->pool.records));
            if (i >= available) {
                if (hooks.bounds_failure != nullptr) {
                    hooks.bounds_failure(hooks.user_data);
                }
                break;
            }
            const std::uint8_t* a =
                arena + 4u + static_cast<std::uint32_t>(current->pool.records.begin[i].name_offset);
            const std::uint8_t* b =
                arena + 4u + static_cast<std::uint32_t>(temporary.name_offset);
            while (*a != 0u && *a == *b) {
                ++a;
                ++b;
            }
            if (*a == *b) {
                if (current == nullptr && hooks.get_singleton != nullptr) {
                    current = hooks.get_singleton(hooks.user_data);
                }
                result = current->pool.slot_to_handle.begin[i];
                break;
            }
        }
    }

    if (!use_raii_cleanup && hooks.release_pool_slot != nullptr) {
        hooks.release_pool_slot(temporary, hooks.user_data);
    }
    return result;
}

char* narrow_text_data(InlineNarrowText& text) {
    if (text.capacity < 16u) {
        return reinterpret_cast<char*>(text.buffer);
    }
    char* heap_ptr = nullptr;
    std::memcpy(&heap_ptr, text.buffer, sizeof(heap_ptr));
    return heap_ptr;
}

std::uint32_t slot_vector_size(const SlotRefVector& vec) {
    return static_cast<std::uint32_t>(vec.end - vec.begin);
}

void ensure_spare_slots(SlotRefVector& vec,
                        std::uint32_t count,
                        const SlotRefVectorHooks& hooks) {
    ensure_resource_pointer_vector_spare(vec, count, hooks);
}

void zero_initialize_slots(SlotRefObject** first, std::uint32_t count) {
    zero_initialize_pointer_slot_range(first, count);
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

void assign_narrow_text(InlineNarrowText& dst,
                        const char* src,
                        AssignNarrowRangeFn assign_range,
                        void* user_data) {
    dst.capacity = 15u;
    dst.length = 0u;
    dst.buffer[0] = 0u;

    std::uint32_t length = 0u;
    if (src != nullptr) {
        while (src[length] != '\0') {
            ++length;
        }
    }

    if (assign_range != nullptr) {
        assign_range(dst, src, length, user_data);
    } else if (length < 16u) {
        if (length > 0u) {
            std::memcpy(dst.buffer, src, length);
        }
        dst.buffer[length] = 0u;
        dst.length = length;
        dst.capacity = 15u;
    }
}

void write_identity_matrix3x4(Matrix3x4& matrix) {
    matrix.values[0] = 1.0f;
    matrix.values[1] = 0.0f;
    matrix.values[2] = 0.0f;
    matrix.values[3] = 0.0f;
    matrix.values[4] = 1.0f;
    matrix.values[5] = 0.0f;
    matrix.values[6] = 0.0f;
    matrix.values[7] = 0.0f;
    matrix.values[8] = 1.0f;
    matrix.values[9] = 0.0f;
    matrix.values[10] = 0.0f;
    matrix.values[11] = 0.0f;
}

ResourceManagerSingleton* get_resource_manager_singleton_impl(
    const ResourceManagerSingletonHooks& hooks,
    const char* default_name,
    std::uint8_t case_flag,
    std::uint8_t slash_flag,
    std::uint8_t slash) {
    if (hooks.singleton_slot == nullptr) {
        return nullptr;
    }
    if (*hooks.singleton_slot != nullptr) {
        return *hooks.singleton_slot;
    }

    ResourceManagerSingleton* singleton = nullptr;
    if (hooks.allocate_singleton != nullptr) {
        singleton = hooks.allocate_singleton(sizeof(ResourceManagerSingleton), hooks.user_data);
    }
    if (singleton != nullptr) {
        singleton->initial_case_flag = case_flag;
        singleton->initial_slash_flag = slash_flag;
        singleton->initial_slash = slash;
        const char* const name =
            hooks.metadata_name != nullptr ? hooks.metadata_name : default_name;
        if (hooks.construct_manager != nullptr) {
            hooks.construct_manager(singleton->pool, name, hooks.user_data);
        } else {
            construct_resource_manager(
                singleton->pool,
                name,
                ResourceManagerConstructHooks{hooks.assign_range, hooks.user_data});
        }
        singleton->case_flag = case_flag;
        singleton->slash_flag = slash_flag;
        singleton->slash = slash;
    }

    *hooks.singleton_slot = singleton;
    return singleton;
}

struct RemovePoolSlotGuard {
    PoolRecord& slot;
    const ResourceHandleRemoveHooks& hooks;
    bool armed = true;

    ~RemovePoolSlotGuard() {
        if (armed && hooks.release_slot != nullptr) {
            hooks.release_slot(slot, hooks.user_data);
        }
    }
};

InlineNarrowText* normalize_resource_name_impl(InlineNarrowText& output,
                                               const char* input,
                                               const char* manager_name,
                                               const ResourceNameNormalizeHooks& hooks) {
    assign_narrow_text(output, input, hooks.assign_range, hooks.user_data);

    const std::uint32_t count = output.length;
    for (std::uint32_t i = 0u; i < count; ++i) {
        char* const data = narrow_text_data(output);
        std::uint8_t ch = static_cast<std::uint8_t>(data[i]);

        ResourceManagerSingleton* manager =
            hooks.singleton_slot != nullptr ? *hooks.singleton_slot : nullptr;
        if (manager == nullptr) {
            if (hooks.allocate_singleton != nullptr) {
                manager = hooks.allocate_singleton(sizeof(ResourceManagerSingleton),
                                                   hooks.user_data);
            }
            if (manager != nullptr) {
                manager->initial_case_flag = 0u;
                manager->initial_slash_flag = 1u;
                manager->initial_slash = static_cast<std::uint8_t>('\\');
                if (hooks.construct_manager != nullptr) {
                    hooks.construct_manager(manager->pool, manager_name, hooks.user_data);
                }
                manager->case_flag = 0u;
                manager->slash_flag = 1u;
                manager->slash = static_cast<std::uint8_t>('\\');
            }
            if (hooks.singleton_slot != nullptr) {
                *hooks.singleton_slot = manager;
            }
        }

        if (manager != nullptr) {
            if (manager->case_flag == 0u && ch >= 'A' && ch <= 'Z') {
                ch = static_cast<std::uint8_t>(ch + ('a' - 'A'));
            }
            if (manager->slash_flag != 0u && ch == '\\') {
                ch = manager->slash;
            }
        }
        data[i] = static_cast<char>(ch);
    }

    return &output;
}

struct HeapNarrowTextGuard {
    InlineNarrowText& text;
    DeleteStorageFn deleter;
    void* user_data;
    bool armed = false;

    ~HeapNarrowTextGuard() {
        if (armed && text.capacity >= 16u && deleter != nullptr) {
            void* heap_ptr = nullptr;
            std::memcpy(&heap_ptr, text.buffer, sizeof(heap_ptr));
            deleter(heap_ptr, user_data);
        }
    }
};

std::int32_t* construct_resource_name_handle_impl(
    std::int32_t& handle_out,
    const char* name,
    const char* manager_name,
    const ResourceNameHandleConstructHooks& hooks) {
    handle_out = -1;
    if (name == nullptr || name[0] == '\0') {
        return &handle_out;
    }

    InlineNarrowText temporary{};
    HeapNarrowTextGuard guard{temporary, hooks.delete_string_buffer, hooks.user_data, false};
    if (hooks.normalize != nullptr) {
        hooks.normalize(temporary, name, hooks.user_data);
    } else {
        normalize_resource_name_impl(temporary, name, manager_name, hooks.normalize_hooks);
    }
    guard.armed = true;

    const char* normalized = narrow_text_data(temporary);
    std::int32_t handle =
        hooks.find != nullptr ? hooks.find(normalized, hooks.user_data) : -1;
    if (handle < 0 && hooks.insert != nullptr) {
        normalized = narrow_text_data(temporary);
        handle = hooks.insert(normalized, hooks.user_data);
    }

    handle_out = handle;
    ResourceManagerSingleton* const singleton =
        hooks.get_singleton != nullptr ? hooks.get_singleton(hooks.user_data) : nullptr;
    if (singleton != nullptr && handle >= 0 &&
        singleton->pool.handle_to_slot.begin != nullptr &&
        singleton->pool.records.begin != nullptr) {
        const std::int16_t dense = singleton->pool.handle_to_slot.begin[handle];
        ++singleton->pool.records.begin[dense].references;
    }

    return &handle_out;
}

const std::ptrdiff_t kResourceObjectVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(ResourceObject, virtual_base) -
                                offsetof(ResourceObject, base)),
};

const std::ptrdiff_t kResourceAuxiliaryVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(ResourceAuxiliary, virtual_base) -
                                offsetof(ResourceAuxiliary, vbtable)),
};

const std::ptrdiff_t kResourceRecordVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(ResourceRecord, virtual_base) -
                                offsetof(ResourceRecord, slot)),
};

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
    VirtualRefBase* const base = resolve_virtual_base(obj, hooks);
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
        remove_reference_slot_tail(
            vec,
            current_size - new_size,
            SlotRefHooks{hooks.resolve_base, hooks.destroy_base, hooks.user_data});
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

ResourceRecord24* construct_record24(ResourceRecord24& record) {
    record.fields[0] = 0u;
    record.fields[1] = 0u;
    record.fields[2] = 0u;
    record.fields[3] = 0xffffffffu;
    record.fields[4] = 0u;
    record.fields[5] = 0u;
    return &record;
}

std::uint32_t acquire_indexed_resource(ResourceIndex& table, std::uint32_t index) {
    const std::uint32_t bytes = ptr_byte_diff32(table.entries_end, table.entries_begin);
    const std::uint32_t count = arithmetic_shift_right(bytes, 2u);
    if (index >= count) {
        return 0u;
    }
    ++table.counters[index];
    // Reload entries_begin after increment in case counters aliases entries or table fields.
    return table.entries_begin[index];
}

std::int32_t insert_resource_manager_record(ResourceManager& manager,
                                            const PoolRecord* source,
                                            const ResourceManagerInsertHooks& hooks) {
    const std::uint16_t old_record_count = manager.live_records;
    const std::int16_t slot = static_cast<std::int16_t>(old_record_count);
    const std::uint16_t new_record_count =
        static_cast<std::uint16_t>(static_cast<std::uint32_t>(old_record_count) + 1u);

    manager.live_records = new_record_count;
    if (static_cast<std::int16_t>(new_record_count) >
        static_cast<std::int16_t>(manager.max_records)) {
        manager.max_records = new_record_count;
    }

    if (!(static_cast<std::int32_t>(slot) < record_vector_count(manager.records))) {
        const std::int32_t new_capacity = rounded_growth_capacity(slot);
        if (hooks.resize_records != nullptr) {
            hooks.resize_records(manager.records, new_capacity, hooks.user_data);
        }
        if (hooks.resize_int16 != nullptr) {
            hooks.resize_int16(manager.slot_to_handle,
                               new_capacity,
                               static_cast<std::int16_t>(-1),
                               hooks.user_data);
        }
    }

    if (!(static_cast<std::uint32_t>(record_vector_count(manager.records)) >
          static_cast<std::uint32_t>(static_cast<std::int32_t>(slot)))) {
        if (hooks.bounds_failure != nullptr) {
            hooks.bounds_failure(hooks.user_data);
        }
        return -1;
    }

    PoolRecord* const destination =
        &manager.records.begin[static_cast<std::uint32_t>(static_cast<std::int32_t>(slot))];

    if (source != destination) {
        if (destination->name_offset != 0 && hooks.release_pool_slot != nullptr) {
            hooks.release_pool_slot(*destination, hooks.user_data);
        }
        const std::uint8_t* const arena =
            hooks.get_arena != nullptr ? hooks.get_arena(hooks.user_data) : hooks.arena_base;
        const char* const text = reinterpret_cast<const char*>(
            arena + 4u + static_cast<std::uint32_t>(source->name_offset));
        if (hooks.allocate_pool_string != nullptr) {
            hooks.allocate_pool_string(*destination, text, hooks.user_data);
        }
    }

    // Re-read source->references after pool string helper calls.
    destination->references = source->references;

    std::int32_t handle = 0;
    if (int16_vector_count(manager.free_handles) != 0) {
        std::int16_t* const new_end = manager.free_handles.end - 1;
        handle = static_cast<std::int32_t>(*new_end);
        manager.free_handles.end = new_end;
    } else {
        const std::uint16_t fresh_bits = manager.next_fresh_handle;
        handle = static_cast<std::int32_t>(static_cast<std::int16_t>(fresh_bits));
        manager.next_fresh_handle =
            static_cast<std::uint16_t>(static_cast<std::uint32_t>(fresh_bits) + 1u);

        if (!(handle < int16_vector_count(manager.handle_to_slot))) {
            const std::int32_t new_capacity = rounded_growth_capacity(handle);
            if (hooks.resize_int16 != nullptr) {
                hooks.resize_int16(manager.handle_to_slot,
                                   new_capacity,
                                   static_cast<std::int16_t>(-1),
                                   hooks.user_data);
            }
        }
    }

    if (!(static_cast<std::uint32_t>(int16_vector_count(manager.handle_to_slot)) >
          static_cast<std::uint32_t>(handle))) {
        if (hooks.bounds_failure != nullptr) {
            hooks.bounds_failure(hooks.user_data);
        }
        return -1;
    }
    manager.handle_to_slot.begin[static_cast<std::uint32_t>(handle)] = slot;

    if (!(static_cast<std::uint32_t>(int16_vector_count(manager.slot_to_handle)) >
          static_cast<std::uint32_t>(static_cast<std::int32_t>(slot)))) {
        if (hooks.bounds_failure != nullptr) {
            hooks.bounds_failure(hooks.user_data);
        }
        return -1;
    }
    manager.slot_to_handle.begin[static_cast<std::uint32_t>(static_cast<std::int32_t>(slot))] =
        static_cast<std::int16_t>(handle);

    return handle;
}

const char* get_resource_name_handle_text(std::int32_t handle,
                                          const ResourceNameHandleTextHooks& hooks) {
    if (handle < 0) {
        return hooks.empty_text;
    }
    const ResourceManagerSingleton* const singleton =
        hooks.get_singleton != nullptr ? hooks.get_singleton(hooks.user_data) : nullptr;
    const std::int16_t entry_index = singleton->pool.handle_to_slot.begin[handle];
    const std::uint32_t offset =
        static_cast<std::uint32_t>(singleton->pool.records.begin[entry_index].name_offset);
    return reinterpret_cast<const char*>(hooks.arena_base + 4u + offset);
}

void update_resource_flag_bitmap(ResourceBase& object,
                                 std::uint8_t value,
                                 const ResourceBitmap& bitmap) {
    object.active = value;
    const std::uint32_t odd_bit = resource_base_even_bit(object, bitmap) + 1u;
    update_bitmap_bit(bitmap, odd_bit, value != 0u);
}

void assign_consume_owner_handle5c(OwnerHandle5c& owner,
                                   SlotRefObject* incoming,
                                   const SlotRefHooks& hooks) {
    if (owner.handle_5c != incoming) {
        if (owner.handle_5c != nullptr) {
            release_slot_ref(owner.handle_5c, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
        }
        owner.handle_5c = incoming;
        if (incoming != nullptr) {
            retain_slot_ref(incoming, hooks.resolve_base, hooks.user_data);
        }
    }
    if (incoming != nullptr) {
        release_slot_ref(incoming, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
    }
}

std::int32_t insert_model_resource_name(const char* name,
                                        const ResourceNamePoolInsertHooks& hooks) {
    return insert_pooled_resource_name_impl(name, hooks);
}

ResourceBase* construct_resource_base(ResourceBase& object,
                                      std::uint32_t unused,
                                      const ResourceBitmap& bitmap) {
    (void)unused;
    if (object.vbtable != nullptr) {
        auto* const vtable_slot =
            reinterpret_cast<std::uint8_t*>(&object) + object.vbtable[1];
        std::memcpy(vtable_slot, &kResourceBaseVirtualVtable, sizeof(kResourceBaseVirtualVtable));
    }
    object.field_04 = 0u;
    object.field_08 = 0u;
    object.next = nullptr;
    object.field_10 = 0u;
    object.active = 1u;

    const std::uint32_t even_bit = resource_base_even_bit(object, bitmap);
    update_bitmap_bit(bitmap, even_bit, true);
    update_bitmap_bit(bitmap, even_bit + 1u, true);
    return &object;
}

void append_reference_slot(SlotRefVector& vec,
                           SlotRefObject* const* source,
                           const SlotRefAppendHooks& hooks) {
    const std::uintptr_t source_addr = reinterpret_cast<std::uintptr_t>(source);
    const std::uintptr_t begin_addr = reinterpret_cast<std::uintptr_t>(vec.begin);
    const std::uintptr_t end_addr = reinterpret_cast<std::uintptr_t>(vec.end);
    const bool internal = source_addr < end_addr && source_addr >= begin_addr;
    std::size_t index = 0u;
    if (internal) {
        index = static_cast<std::size_t>(source_addr - begin_addr) / sizeof(SlotRefObject*);
    }

    if (vec.end == vec.capacity_end && hooks.ensure_spare != nullptr) {
        hooks.ensure_spare(vec, hooks.user_data);
    }

    if (vec.end != nullptr) {
        SlotRefObject* const value = internal ? vec.begin[index] : *source;
        *vec.end = value;
        retain_slot_ref(value, hooks.resolve_base, hooks.user_data);
    }

    // Advance even when end is null, matching the original 32-bit pointer increment.
    vec.end = reinterpret_cast<SlotRefObject**>(
        reinterpret_cast<std::uintptr_t>(vec.end) + sizeof(SlotRefObject*));
}

std::int32_t find_worker_resource_name(const char* name,
                                       const ResourceNameFindHooks& hooks) {
    return find_resource_name_impl(name, hooks, false);
}

void assign_resource_index(ResourceIndexObject& object,
                           const std::int32_t* source,
                           std::uint32_t unused,
                           const ResourceIndexAssignHooks& hooks) {
    (void)unused;
    std::int32_t old = object.index;
    if (old != *source) {
        if (old >= 0) {
            ResourceManagerSingleton* const singleton = hooks.get_singleton(hooks.user_data);
            const std::int16_t dense = singleton->pool.handle_to_slot.begin[old];
            PoolRecord& record = singleton->pool.records.begin[dense];
            --record.references;
            if (record.references == 0u) {
                old = object.index;
                ResourceManagerSingleton* const remove_singleton =
                    hooks.get_singleton(hooks.user_data);
                if (hooks.remove_handle != nullptr) {
                    hooks.remove_handle(remove_singleton->pool, old, hooks.user_data);
                }
            }
        }
        const std::int32_t next = *source;
        object.index = next;
        if (next >= 0) {
            ResourceManagerSingleton* const singleton = hooks.get_singleton(hooks.user_data);
            const std::int16_t dense = singleton->pool.handle_to_slot.begin[next];
            ++singleton->pool.records.begin[dense].references;
        }
    }
    object.dirty = 1u;
}

std::int32_t insert_animation_resource_key(const char* name,
                                           const ResourceNamePoolInsertHooks& hooks) {
    return insert_pooled_resource_name_impl(name, hooks);
}

InlineNarrowText* normalize_resource_name(InlineNarrowText& output,
                                          const char* input,
                                          const ResourceNameNormalizeHooks& hooks) {
    return normalize_resource_name_impl(output, input, kAnimationResourceName, hooks);
}

std::int32_t find_animation_resource_name(const char* name,
                                          const ResourceNameFindHooks& hooks) {
    return find_resource_name_impl(name, hooks, false);
}

std::int32_t lookup_resource_name(const char* name,
                                  const ResourceNameFindHooks& hooks) {
    return find_resource_name_impl(name, hooks, true);
}

bool cleanup_request_resources(RequestOwner& owner, const RequestCleanupHooks& hooks) {
    void* current = owner.resource_440;
    if (current != nullptr && hooks.release != nullptr) {
        (void)hooks.release(current, hooks.user_data);
    }

    // Fetch next field before clearing previous: callbacks may mutate any field.
    current = owner.resource_43c;
    owner.resource_440 = nullptr;
    if (current != nullptr && hooks.release != nullptr) {
        (void)hooks.release(current, hooks.user_data);
    }

    current = owner.resource_448;
    owner.resource_43c = nullptr;
    if (current != nullptr && hooks.release != nullptr) {
        (void)hooks.release(current, hooks.user_data);
    }

    current = owner.resource_444;
    owner.resource_448 = nullptr;
    if (current != nullptr && hooks.release != nullptr) {
        (void)hooks.release(current, hooks.user_data);
    }

    owner.resource_444 = nullptr;
    return true;
}

RequestRecord40* copy_request_record40_range(const RequestRecord40* first,
                                             const RequestRecord40* last,
                                             RequestRecord40* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t target = reinterpret_cast<std::uintptr_t>(destination);

    while (source != finish) {
        if (target != 0u) {
            const auto* const from = reinterpret_cast<const std::uint8_t*>(source);
            auto* const to = reinterpret_cast<std::uint8_t*>(target);
            copy_group_ordered(from, to, 16u);
            copy_group_ordered(from + 16u, to + 16u, 16u);
            copy_group_ordered(from + 32u, to + 32u, 8u);
        }
        source += kRequestRecord40Bytes;
        target += kRequestRecord40Bytes;
    }
    return reinterpret_cast<RequestRecord40*>(target);
}

void reallocate_request_resource_vector(VectorHeader32& header,
                                        std::uint32_t capacity,
                                        const RequestResourceVectorHooks& hooks) {
    std::uint32_t new_begin = 0u;
    if (capacity != 0u) {
        if (capacity > kMaxRequestRecord40Capacity) {
            if (hooks.bad_alloc != nullptr) {
                hooks.bad_alloc(hooks.user_data);
            }
        } else {
            if (hooks.allocate != nullptr) {
                new_begin = hooks.allocate(capacity * kRequestRecord40Bytes, hooks.user_data);
            }
            if (new_begin == 0u && hooks.bad_alloc != nullptr) {
                hooks.bad_alloc(hooks.user_data);
            }
        }
    }

    if (hooks.move_range != nullptr) {
        (void)hooks.move_range(header.begin, header.end, new_begin, hooks.user_data);
    }

    // Reload header fields after move_range, matching original VA 0x52c880.
    const std::uint32_t old_begin = header.begin;
    const std::uint32_t old_size =
        static_cast<std::uint32_t>(signed_div32(header.end - header.begin, kRequestRecord40Bytes));

    if (old_begin != 0u && hooks.deallocate != nullptr) {
        hooks.deallocate(old_begin, hooks.user_data);
    }

    header.begin = new_begin;
    header.capacity_end = new_begin + capacity * kRequestRecord40Bytes;
    header.end = new_begin + old_size * kRequestRecord40Bytes;
}

void ensure_request_resource_vector_spare(VectorHeader32& header,
                                          std::uint32_t unused_end_argument,
                                          const RequestResourceVectorHooks& hooks) {
    (void)unused_end_argument;

    const std::int32_t spare =
        signed_div32(header.capacity_end - header.end, kRequestRecord40Bytes);
    if (static_cast<std::uint32_t>(spare) >= 1u) {
        return;
    }

    const std::uint32_t size =
        static_cast<std::uint32_t>(signed_div32(header.end - header.begin, kRequestRecord40Bytes));
    if (kMaxRequestRecord40Capacity - size < 1u && hooks.length_error != nullptr) {
        hooks.length_error(kVectorTooLongMessage, hooks.user_data);
    }

    const std::uint32_t required = size + 1u;
    const std::uint32_t capacity = static_cast<std::uint32_t>(
        signed_div32(header.capacity_end - header.begin, kRequestRecord40Bytes));
    const std::uint32_t half = capacity >> 1u;

    std::uint32_t grown =
        (kMaxRequestRecord40Capacity - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    reallocate_request_resource_vector(header, grown, hooks);
}

void* copy_record20_range(const void* begin, const void* end, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t limit = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t target = reinterpret_cast<std::uintptr_t>(destination);

    while (source != limit) {
        if (target != 0u) {
            const auto* const from = reinterpret_cast<const std::uint8_t*>(source);
            auto* const to = reinterpret_cast<std::uint8_t*>(target);
            copy_group_ordered(from, to, 16u);
            copy_group_ordered(from + 16u, to + 16u, 4u);
        }
        source += kRecord20Bytes;
        target += kRecord20Bytes;
    }
    return reinterpret_cast<void*>(target);
}

void reallocate_record20_vector(Record20Vector& vec,
                                std::uint32_t capacity,
                                const Record20VectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kMaxRecord20Capacity && hooks.allocate != nullptr) {
            replacement = static_cast<std::uint8_t*>(
                hooks.allocate(capacity * kRecord20Bytes, hooks.user_data));
        }
        if (replacement == nullptr && hooks.bad_alloc != nullptr) {
            hooks.bad_alloc(hooks.user_data);
        }
    }

    (void)copy_record20_range(vec.begin, vec.end, replacement);

    const std::int32_t count =
        signed_div32(ptr_byte_diff32(vec.end, vec.begin), kRecord20Bytes);
    if (vec.begin != nullptr && hooks.deallocate != nullptr) {
        hooks.deallocate(vec.begin, hooks.user_data);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vec.begin = replacement;
    vec.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(capacity * kRecord20Bytes));
    const std::intptr_t used_bytes =
        static_cast<std::intptr_t>(count) * static_cast<std::intptr_t>(kRecord20Bytes);
    vec.end = reinterpret_cast<std::uint8_t*>(base + static_cast<std::uintptr_t>(used_bytes));
}

void ensure_record20_spare(Record20Vector& vec,
                           const void* unused_position,
                           const Record20VectorHooks& hooks) {
    (void)unused_position;

    const std::int32_t spare =
        signed_div32(ptr_byte_diff32(vec.capacity_end, vec.end), kRecord20Bytes);
    if (static_cast<std::uint32_t>(spare) >= 1u) {
        return;
    }

    const std::uint32_t size =
        static_cast<std::uint32_t>(signed_div32(ptr_byte_diff32(vec.end, vec.begin), kRecord20Bytes));
    if (kMaxRecord20Capacity - size < 1u && hooks.length_error != nullptr) {
        hooks.length_error(kVectorTooLongMessage, hooks.user_data);
    }

    const std::uint32_t capacity = static_cast<std::uint32_t>(
        signed_div32(ptr_byte_diff32(vec.capacity_end, vec.begin), kRecord20Bytes));
    const std::uint32_t required = size + 1u;
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kMaxRecord20Capacity - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate_override != nullptr) {
        hooks.reallocate_override(vec, grown, hooks.user_data);
    } else {
        reallocate_record20_vector(vec, grown, hooks);
    }
}

void append_record20(Record20Vector& vec,
                     const void* source,
                     const Record20VectorHooks& hooks) {
    const std::uintptr_t src_initial = reinterpret_cast<std::uintptr_t>(source);
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(vec.begin);
    const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(vec.end);
    const bool internal = (src_initial >= first && src_initial < last);
    std::int32_t index = 0;
    if (internal) {
        index = signed_div32(ptr_byte_diff32(source, vec.begin), kRecord20Bytes);
    }

    if (vec.end == vec.capacity_end) {
        if (hooks.ensure_spare_override != nullptr) {
            hooks.ensure_spare_override(vec, vec.end, hooks.user_data);
        } else {
            ensure_record20_spare(vec, vec.end, hooks);
        }
    }

    std::uintptr_t src = src_initial;
    if (internal) {
        src = reinterpret_cast<std::uintptr_t>(vec.begin) +
              static_cast<std::uintptr_t>(static_cast<std::uint32_t>(index) * kRecord20Bytes);
    }

    const std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(vec.end);
    if (dst != 0u) {
        const auto* const from = reinterpret_cast<const std::uint8_t*>(src);
        auto* const to = reinterpret_cast<std::uint8_t*>(dst);
        copy_group_ordered(from, to, 16u);
        copy_group_ordered(from + 16u, to + 16u, 4u);
    }
    vec.end = reinterpret_cast<std::uint8_t*>(dst + kRecord20Bytes);
}

void assign_owner_slot214(OwnerSlot214& owner,
                          VirtualBaseRefObject* incoming,
                          const VirtualBaseRefHooks& hooks) {
    VirtualBaseRefObject* const previous = owner.slot_214;
    if (previous == incoming) {
        return;
    }
    if (previous != nullptr) {
        VirtualRefBase* const base = resolve_virtual_base(previous, hooks);
        if (base != nullptr) {
            --base->ref_count;
            if (base->ref_count == 0u && hooks.destroy != nullptr) {
                hooks.destroy(base, 1u, hooks.user_data);
            }
        }
    }
    // Preserve original ordering: release callback observes old slot_214;
    // incoming's vbtable is read only after storing incoming.
    owner.slot_214 = incoming;
    if (incoming != nullptr) {
        VirtualRefBase* const base = resolve_virtual_base(incoming, hooks);
        if (base != nullptr) {
            ++base->ref_count;
        }
    }
}

SlotRefVector* find_terminal_slot_vector(SlotChainNode& head) {
    SlotChainNode* terminal = &head;
    while (terminal->next != nullptr) {
        terminal = terminal->next;
    }
    return &terminal->slots;
}

void remove_reference_slot_tail(SlotRefVector& vec,
                                std::uint32_t count,
                                const SlotRefHooks& hooks) {
    SlotRefObject** const old_end = vec.end;
    const std::uint32_t slot_distance = (count << 2u) >> 2u;
    SlotRefObject** const new_end = reinterpret_cast<SlotRefObject**>(
        reinterpret_cast<std::uintptr_t>(old_end) -
        static_cast<std::uintptr_t>(slot_distance) * sizeof(SlotRefObject*));
    for (SlotRefObject** slot = new_end; slot != old_end; ++slot) {
        release_slot_ref(*slot, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
    }
    // Commit captured new_end even if a release callback mutated vec or slots.
    vec.end = new_end;
}

SlotRefObject** assign_reference_slot_range(SlotRefObject* const* first,
                                            SlotRefObject* const* last,
                                            SlotRefObject** output,
                                            const SlotRefHooks& hooks) {
    for (; first != last; ++first, ++output) {
        if (*output != *first) {
            if (*output != nullptr) {
                release_slot_ref(*output, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
            }
            // Reload *first after release callback in case destruction mutated the source.
            SlotRefObject* const incoming = *first;
            *output = incoming;
            if (incoming != nullptr) {
                retain_slot_ref(incoming, hooks.resolve_base, hooks.user_data);
            }
        }
    }
    return output;
}

void copy_retain_pointer_slot_range(RefCountedResource* const* begin,
                                    RefCountedResource* const* end,
                                    RefCountedResource** destination) {
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    while (begin != end) {
        if (output != 0u) {
            RefCountedResource* const object = *begin;
            *reinterpret_cast<RefCountedResource**>(output) = object;
            if (object != nullptr) {
                ++object->ref_count;
            }
        }
        ++begin;
        output += sizeof(RefCountedResource*);
    }
}

ResourceManager* construct_resource_manager(ResourceManager& manager,
                                            const char* name,
                                            const ResourceManagerConstructHooks& hooks) {
    manager.handle_to_slot.begin = nullptr;
    manager.handle_to_slot.end = nullptr;
    manager.handle_to_slot.capacity_end = nullptr;
    manager.slot_to_handle.begin = nullptr;
    manager.slot_to_handle.end = nullptr;
    manager.slot_to_handle.capacity_end = nullptr;
    manager.free_handles.begin = nullptr;
    manager.free_handles.end = nullptr;
    manager.free_handles.capacity_end = nullptr;
    manager.records.begin = nullptr;
    manager.records.end = nullptr;
    manager.records.capacity_end = nullptr;
    manager.live_records = 0u;
    manager.max_records = 0u;
    manager.next_fresh_handle = 0u;
    manager.unused_36 = 0u;

    assign_narrow_text(manager.name, name, hooks.assign_range, hooks.user_data);
    return &manager;
}

ResourceManagerSingleton* get_texture_resource_manager(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, kTextureResourceName, 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_manager_resource_singleton_ec(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_pool_resource_singleton_f4(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_resource_singleton_d8(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_instance_resource_manager(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, kInstanceResourceName, 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_resource_singleton_400(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_resource_singleton_e4(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_model_resource_manager(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, kModelResourceName, 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_animation_resource_manager(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, kAnimationResourceName, 0u, 1u, static_cast<std::uint8_t>('\\'));
}

ResourceManagerSingleton* get_resource_singleton_d0(
    const ResourceManagerSingletonHooks& hooks) {
    return get_resource_manager_singleton_impl(
        hooks, "", 1u, 0u, static_cast<std::uint8_t>('/'));
}

std::int32_t insert_instance_resource_name(const char* name,
                                           const ResourceNamePoolInsertHooks& hooks) {
    return insert_pooled_resource_name_impl(name, hooks);
}

InlineNarrowText* normalize_instance_resource_name(InlineNarrowText& output,
                                                   const char* input,
                                                   const ResourceNameNormalizeHooks& hooks) {
    return normalize_resource_name_impl(output, input, kInstanceResourceName, hooks);
}

InlineNarrowText* normalize_model_resource_name(InlineNarrowText& output,
                                                const char* input,
                                                const ResourceNameNormalizeHooks& hooks) {
    return normalize_resource_name_impl(output, input, kModelResourceName, hooks);
}

std::int32_t* construct_model_resource_name_handle(
    std::int32_t& handle_out,
    const char* name,
    const ResourceNameHandleConstructHooks& hooks) {
    return construct_resource_name_handle_impl(handle_out, name, kModelResourceName, hooks);
}

std::int32_t* construct_animation_resource_name_handle(
    std::int32_t& handle_out,
    const char* name,
    const ResourceNameHandleConstructHooks& hooks) {
    return construct_resource_name_handle_impl(handle_out, name, kAnimationResourceName, hooks);
}

void resize_pool_record_vector(PoolRecordVector& vec,
                               std::uint32_t new_size,
                               const PoolRecordVectorResizeHooks& hooks) {
    PoolRecord* const old_end = vec.end;
    const std::uint32_t current_size =
        arithmetic_shift_right_3(ptr_byte_diff32(old_end, vec.begin));
    if (current_size > new_size) {
        const std::ptrdiff_t delta =
            static_cast<std::ptrdiff_t>(static_cast<std::int32_t>(new_size - current_size));
        PoolRecord* const new_end = old_end + delta;
        for (PoolRecord* cur = new_end; cur != old_end; ++cur) {
            if (hooks.release_slot != nullptr) {
                hooks.release_slot(*cur, hooks.user_data);
            }
        }
        vec.end = new_end;
        return;
    }
    if (current_size == new_size) {
        return;
    }

    if (hooks.ensure_spare != nullptr) {
        hooks.ensure_spare(vec, new_size - current_size, hooks.user_data);
    }

    try {
        const std::uint32_t size_after_reserve =
            arithmetic_shift_right_3(ptr_byte_diff32(vec.end, vec.begin));
        const std::uint32_t fill_count = new_size - size_after_reserve;
        if (hooks.fill_initialize != nullptr) {
            hooks.fill_initialize(vec.end, fill_count, hooks.user_data);
        } else if (vec.end != nullptr) {
            for (std::uint32_t i = 0u; i < fill_count; ++i) {
                vec.end[i] = PoolRecord{0, 0u};
            }
        }

        const std::uint32_t size_after_fill =
            arithmetic_shift_right_3(ptr_byte_diff32(vec.end, vec.begin));
        const std::ptrdiff_t advance =
            static_cast<std::ptrdiff_t>(static_cast<std::int32_t>(new_size - size_after_fill));
        vec.end = vec.end + advance;
    } catch (...) {
        dispose_record_vector(
            vec, PoolVectorHooks{hooks.release_slot, hooks.delete_storage, hooks.user_data});
        throw;
    }
}

ResourceObject* construct_resource_object(ResourceObject& object,
                                          std::uint32_t construct_virtual_base,
                                          const ResourceObjectConstructHooks& hooks) {
    if (construct_virtual_base != 0u) {
        object.vbtable_va = kResourceObjectVbtableVa;
        object.base.vbtable = kResourceObjectVbtable;
        object.virtual_base.vtable_address = kSecondaryBaseVtable;
        object.virtual_base.ref_count = 0u;
    }

    if (hooks.construct_base != nullptr) {
        hooks.construct_base(object.base, 0u, hooks.user_data);
    } else {
        construct_resource_base(object.base, 0u, hooks.bitmap);
    }

    if (object.base.vbtable != nullptr) {
        auto* const vtable_slot =
            reinterpret_cast<std::uint8_t*>(&object.base) + object.base.vbtable[1];
        std::memcpy(vtable_slot, &kResourceObjectVirtualVtable, sizeof(kResourceObjectVirtualVtable));
    }

    object.field_18 = 0u;
    object.field_1c = 0u;
    object.field_20 = 0u;
    object.field_24 = -1;

    if (hooks.construct_matrix != nullptr) {
        hooks.construct_matrix(object.matrix, hooks.user_data);
    } else {
        write_identity_matrix3x4(object.matrix);
    }

    object.scale = Vec3{1.0f, 1.0f, 1.0f};
    object.field_58 = 0u;
    object.field_5c = 0u;
    object.field_6c = 0u;
    object.field_70 = 0u;
    object.flags_89 = static_cast<std::uint8_t>((object.flags_89 & 0xfdu) | 0x3du);
    object.field_74 = 0u;
    object.field_78 = 0u;
    object.field_7c = 1.0f;
    object.field_80 = -1;
    object.field_84 = 0u;
    object.byte_88 = 0xffu;
    object.base.field_04 = 1u;
    write_identity_matrix3x4(object.matrix);
    object.base.field_08 = 0x12u;

    return &object;
}

ResourceAuxiliary* construct_resource_auxiliary(ResourceAuxiliary& object, std::uint32_t unused) {
    (void)unused;
    object.vbtable_va = kResourceAuxiliaryVbtableVa;
    object.vbtable = kResourceAuxiliaryVbtable;
    object.virtual_base.vtable_address = kSecondaryBaseVtable;
    object.virtual_base.ref_count = 0u;

    auto* const vtable_slot = reinterpret_cast<std::uint8_t*>(&object) + object.vbtable[1];
    std::memcpy(
        vtable_slot, &kResourceAuxiliaryVirtualVtable, sizeof(kResourceAuxiliaryVirtualVtable));

    object.field_04 = 0u;
    object.field_08 = 0u;
    object.field_0c = 0u;
    object.field_10 = 0u;
    object.byte_14 = 0u;
    return &object;
}

ResourceRecord* initialize_resource_record(ResourceRecord& record, std::uint32_t unused) {
    (void)unused;
    record.vbtable_va = kResourceRecordVbtableVa;
    record.slot.vbtable = kResourceRecordVbtable;
    record.virtual_base.vtable_address = kSecondaryBaseVtable;
    record.virtual_base.ref_count = 0u;

    auto* const vtable_slot = reinterpret_cast<std::uint8_t*>(&record) + record.slot.vbtable[1];
    std::memcpy(vtable_slot, &kResourceRecordVirtualVtable, sizeof(kResourceRecordVirtualVtable));

    record.field_04 = 0u;
    record.field_08 = -1;
    record.field_0c = 0u;
    record.field_10 = 0u;
    record.field_14 = 0u;
    record.field_28 = 0u;
    record.field_2a = 0u;
    record.field_24 = 0u;
    record.field_20 = 0u;
    record.field_1c = 0u;
    record.field_18 = 0u;
    return &record;
}

SlotRefObject** create_resource_record(ResourceRecordOwner& owner,
                                       SlotRefObject** out_slot,
                                       const ResourceRecordCreateHooks& hooks) {
    ResourceRecord* record = nullptr;
    if (hooks.allocate != nullptr) {
        record = hooks.allocate(kResourceRecordBytes, kResourceRecordBytes, hooks.user_data);
    }
    if (record != nullptr) {
        if (hooks.initialize != nullptr) {
            record = hooks.initialize(*record, 1u, hooks.user_data);
        } else {
            record = initialize_resource_record(*record, 1u);
        }
    }

    SlotRefObject* const slot_ptr = record != nullptr ? &record->slot : nullptr;
    *out_slot = slot_ptr;
    if (slot_ptr != nullptr) {
        retain_slot_ref(slot_ptr, hooks.append_hooks.resolve_base, hooks.append_hooks.user_data);
    }

    if (hooks.append_override != nullptr) {
        hooks.append_override(owner.records, out_slot, hooks.user_data);
    } else {
        append_reference_slot(owner.records, out_slot, hooks.append_hooks);
    }
    return out_slot;
}

void remove_resource_handle(ResourceManager& manager,
                            std::int32_t handle,
                            const ResourceHandleRemoveHooks& hooks) {
    if (!(static_cast<std::uint32_t>(int16_vector_count(manager.handle_to_slot)) >
          static_cast<std::uint32_t>(handle))) {
        if (hooks.bounds_failure != nullptr) {
            hooks.bounds_failure(hooks.user_data);
        }
        return;
    }

    const std::int32_t hole_index =
        static_cast<std::int32_t>(manager.handle_to_slot.begin[static_cast<std::uint32_t>(handle)]);
    manager.live_records = static_cast<std::uint16_t>(manager.live_records - 1u);
    const std::int32_t last_index =
        static_cast<std::int32_t>(static_cast<std::int16_t>(manager.live_records));

    if (hole_index != last_index) {
        if (!(static_cast<std::uint32_t>(int16_vector_count(manager.slot_to_handle)) >
              static_cast<std::uint32_t>(last_index))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        const std::int32_t moved_handle = static_cast<std::int32_t>(
            manager.slot_to_handle.begin[static_cast<std::uint32_t>(last_index)]);

        if (!(static_cast<std::uint32_t>(record_vector_count(manager.records)) >
              static_cast<std::uint32_t>(last_index))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        PoolRecord* const src_record =
            &manager.records.begin[static_cast<std::uint32_t>(last_index)];

        if (!(static_cast<std::uint32_t>(record_vector_count(manager.records)) >
              static_cast<std::uint32_t>(hole_index))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        PoolRecord* const dst_record =
            &manager.records.begin[static_cast<std::uint32_t>(hole_index)];

        if (src_record != dst_record) {
            if (dst_record->name_offset != 0 && hooks.release_slot != nullptr) {
                hooks.release_slot(*dst_record, hooks.user_data);
            }
            const std::uint8_t* const arena =
                hooks.arena_slot != nullptr ? *hooks.arena_slot : nullptr;
            const char* const src_text =
                arena != nullptr
                    ? reinterpret_cast<const char*>(
                          arena + 4u + static_cast<std::uint32_t>(src_record->name_offset))
                    : nullptr;
            if (hooks.allocate_pool_string != nullptr) {
                hooks.allocate_pool_string(*dst_record, src_text, hooks.user_data);
            }
        }
        dst_record->references = src_record->references;

        if (!(static_cast<std::uint32_t>(int16_vector_count(manager.handle_to_slot)) >
              static_cast<std::uint32_t>(moved_handle))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        manager.handle_to_slot.begin[static_cast<std::uint32_t>(moved_handle)] =
            static_cast<std::int16_t>(hole_index);

        if (!(static_cast<std::uint32_t>(int16_vector_count(manager.slot_to_handle)) >
              static_cast<std::uint32_t>(hole_index))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        manager.slot_to_handle.begin[static_cast<std::uint32_t>(hole_index)] =
            static_cast<std::int16_t>(moved_handle);
    }

    PoolRecord empty_record{0, 0u};
    if (hooks.arena_slot != nullptr && *hooks.arena_slot == nullptr &&
        hooks.allocate_arena != nullptr) {
        auto* const arena = static_cast<std::uint8_t*>(
            hooks.allocate_arena(kPoolArenaSize, hooks.user_data));
        *hooks.arena_slot = arena;
        if (arena != nullptr) {
            if (hooks.zero_arena != nullptr) {
                hooks.zero_arena(arena, kPoolArenaSize, hooks.user_data);
            } else {
                std::memset(arena, 0, kPoolArenaSize);
            }
            std::memcpy(arena, &kPoolArenaInitialHeader0, sizeof(kPoolArenaInitialHeader0));
            std::memcpy(arena + 8u, &kPoolArenaInitialHeader8, sizeof(kPoolArenaInitialHeader8));
        }
    }

    {
        RemovePoolSlotGuard guard{empty_record, hooks, true};

        const std::int32_t tail_index =
            static_cast<std::int32_t>(static_cast<std::int16_t>(manager.live_records));
        if (!(static_cast<std::uint32_t>(record_vector_count(manager.records)) >
              static_cast<std::uint32_t>(tail_index))) {
            if (hooks.bounds_failure != nullptr) {
                hooks.bounds_failure(hooks.user_data);
            }
            return;
        }
        PoolRecord* const tail_record =
            &manager.records.begin[static_cast<std::uint32_t>(tail_index)];

        if (&empty_record != tail_record) {
            if (tail_record->name_offset != 0 && hooks.release_slot != nullptr) {
                hooks.release_slot(*tail_record, hooks.user_data);
            }
            const std::uint8_t* const arena =
                hooks.arena_slot != nullptr ? *hooks.arena_slot : nullptr;
            const char* const empty_text =
                arena != nullptr ? reinterpret_cast<const char*>(arena + 4u) : nullptr;
            if (hooks.allocate_pool_string != nullptr) {
                hooks.allocate_pool_string(*tail_record, empty_text, hooks.user_data);
            }
        }
        tail_record->references = 0u;

        guard.armed = false;
        if (hooks.release_slot != nullptr) {
            hooks.release_slot(empty_record, hooks.user_data);
        }
    }

    const std::int16_t recycled_handle =
        static_cast<std::int16_t>(static_cast<std::uint16_t>(handle));
    if (hooks.append_free_handle != nullptr) {
        hooks.append_free_handle(manager.free_handles, recycled_handle, hooks.user_data);
    } else if (manager.free_handles.end != nullptr &&
               manager.free_handles.end < manager.free_handles.capacity_end) {
        *manager.free_handles.end = recycled_handle;
        ++manager.free_handles.end;
    }
}

void release_pointer_slot(SlotRefObject* const* slot, const SlotRefHooks& hooks) {
    if (slot == nullptr) {
        return;
    }
    release_slot_ref(*slot, hooks.resolve_base, hooks.destroy_base, hooks.user_data);
}

SlotRefObject** zero_construct_pointer_slot(SlotRefObject** slot) {
    if (slot != nullptr) {
        *slot = nullptr;
    }
    return slot;
}

void ensure_resource_pointer_vector_spare(SlotRefVector& vec,
                                          std::uint32_t count,
                                          const SlotRefVectorHooks& hooks) {
    // Original VA [0x43ef50, 0x43efc3), Decomp/native/resource_pointer_vector_ensure_spare.S.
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

void zero_initialize_pointer_slot_range(SlotRefObject** first, std::uint32_t count) {
    // Original VA [0x458100, 0x458115), Decomp/native/pointer_slot_range_zero_initialize.S.
    if (count == 0u || first == nullptr) {
        return;
    }
    for (std::uint32_t i = 0u; i < count; ++i) {
        first[i] = nullptr;
    }
}

namespace {

const char* narrow_text_cstr(const InlineNarrowText& text) {
    if (text.capacity < 16u) {
        return reinterpret_cast<const char*>(text.buffer);
    }
    const char* heap_ptr = nullptr;
    std::memcpy(&heap_ptr, text.buffer, sizeof(heap_ptr));
    return heap_ptr;
}

void assign_core_model_slot(ResourceCoreModel*& slot,
                            ResourceCoreModel* incoming,
                            DestroyVirtualBaseFn destroy_base,
                            void* user_data) {
    if (slot == incoming) {
        return;
    }
    if (slot != nullptr) {
        auto* const old_ref = reinterpret_cast<SlotRefObject*>(slot);
        release_slot_ref(old_ref, nullptr, destroy_base, user_data);
    }
    slot = incoming;
    if (incoming != nullptr) {
        auto* const new_ref = reinterpret_cast<SlotRefObject*>(incoming);
        retain_slot_ref(new_ref, nullptr, user_data);
    }
}

void release_core_name_handle(std::int32_t handle,
                              GetResourceSingletonFn get_manager,
                              RemoveResourceHandleFn remove_override,
                              const ResourceHandleRemoveHooks& remove_hooks,
                              void* user_data) {
    if (handle < 0 || get_manager == nullptr) {
        return;
    }
    ResourceManagerSingleton* const manager = get_manager(user_data);
    if (manager == nullptr || manager->pool.handle_to_slot.begin == nullptr ||
        manager->pool.records.begin == nullptr) {
        return;
    }
    const std::int16_t slot = manager->pool.handle_to_slot.begin[handle];
    if (slot < 0) {
        return;
    }
    --manager->pool.records.begin[slot].references;
    if (manager->pool.records.begin[slot].references == 0u) {
        ResourceManagerSingleton* const remove_mgr = get_manager(user_data);
        if (remove_mgr != nullptr) {
            if (remove_override != nullptr) {
                remove_override(remove_mgr->pool, handle, user_data);
            } else {
                remove_resource_handle(remove_mgr->pool, handle, remove_hooks);
            }
        }
    }
}

float invoke_core_sqrt_float(float value, const ResourceCoreInitializeHooks& hooks) {
    if (hooks.sqrt_float != nullptr) {
        return hooks.sqrt_float(value, hooks.user_data);
    }
    return static_cast<float>(std::sqrt(static_cast<double>(value)));
}

double invoke_core_sqrt_double(double value, const ResourceCoreInitializeHooks& hooks) {
    if (hooks.sqrt_double != nullptr) {
        return hooks.sqrt_double(value, hooks.user_data);
    }
    return std::sqrt(value);
}

void default_normalize_core_vec3(Vec3& vec, const ResourceCoreInitializeHooks& hooks) {
    constexpr float kEpsilon = 1.0e-6f;
    const bool non_degenerate = !(kEpsilon >= std::fabs(vec.x - 0.0f)) ||
                                !(kEpsilon >= std::fabs(vec.y - 0.0f)) ||
                                !(kEpsilon >= std::fabs(vec.z - 0.0f));
    if (!non_degenerate) {
        vec = Vec3{0.0f, 0.0f, 1.0f};
        return;
    }
    const float sum_sq = ((vec.y * vec.y) + (vec.x * vec.x)) + (vec.z * vec.z);
    const float inv_len = 1.0f / invoke_core_sqrt_float(sum_sq, hooks);
    vec.x *= inv_len;
    vec.y *= inv_len;
    vec.z *= inv_len;
}

void default_build_core_matrix_basis(Matrix3x4& dst,
                                     const Vec3& forward,
                                     const Vec3& up,
                                     const ResourceCoreInitializeHooks& hooks) {
    // Matches VA 0x4582A0 (matrix_basis_from_vectors.S).
    Vec3 z_axis = forward;
    default_normalize_core_vec3(z_axis, hooks);
    dst.values[6] = z_axis.x;
    dst.values[7] = z_axis.y;
    dst.values[8] = z_axis.z;

    Vec3 x_axis{
        (up.y * z_axis.z) - (up.z * z_axis.y),
        (up.z * z_axis.x) - (up.x * z_axis.z),
        (up.x * z_axis.y) - (up.y * z_axis.x),
    };
    default_normalize_core_vec3(x_axis, hooks);
    dst.values[0] = x_axis.x;
    dst.values[1] = x_axis.y;
    dst.values[2] = x_axis.z;

    dst.values[3] = (x_axis.z * z_axis.y) - (x_axis.y * z_axis.z);
    dst.values[4] = (x_axis.x * z_axis.z) - (x_axis.z * z_axis.x);
    dst.values[5] = (x_axis.y * z_axis.x) - (x_axis.x * z_axis.y);
}

int default_format_script_path(char* buffer,
                               std::size_t capacity,
                               const char* format,
                               const char* name,
                               const char* extension) {
    if (buffer == nullptr || capacity == 0u) {
        return 0;
    }
    const char* const fmt = format != nullptr ? format : "";
    const char* const args[2] = {
        name != nullptr ? name : "",
        extension != nullptr ? extension : "",
    };
    std::size_t out_index = 0u;
    std::size_t total = 0u;
    std::size_t arg_index = 0u;

    auto emit_char = [&](char ch) {
        if (out_index + 1u < capacity) {
            buffer[out_index] = ch;
            ++out_index;
        }
        ++total;
    };

    for (std::size_t i = 0u; fmt[i] != '\0'; ++i) {
        if (fmt[i] == '%' && fmt[i + 1u] == 's' && arg_index < 2u) {
            const char* const piece = args[arg_index++];
            for (std::size_t j = 0u; piece[j] != '\0'; ++j) {
                emit_char(piece[j]);
            }
            ++i;
            continue;
        }
        if (fmt[i] == '%' && fmt[i + 1u] == '%') {
            emit_char('%');
            ++i;
            continue;
        }
        emit_char(fmt[i]);
    }
    buffer[out_index] = '\0';
    return static_cast<int>(total);
}

} // namespace

void initialize_resource_core(ResourceCoreState& state,
                              const ResourceCoreInitializeHooks& hooks) {
    // Original VA [0x440120, 0x4408e3), Decomp/native/resource_initialize_core.S.
    const SlotRefHooks ref_hooks{nullptr, hooks.destroy_virtual_base, hooks.user_data};

    // 1. Allocate and construct primary model (0x94 bytes, VA 0x442bd0 + VA 0x423b70(1)),
    //    assign into state.primary_model_04 with virtual-base ref-count swap.
    ResourceCoreModel* primary_model = nullptr;
    if (hooks.allocate_model != nullptr) {
        primary_model = hooks.allocate_model(
            kResourceCoreModelBytes, kResourceCoreModelBytes, hooks.user_data);
    }
    if (primary_model != nullptr) {
        if (hooks.construct_model != nullptr) {
            primary_model = hooks.construct_model(primary_model, 1u, hooks.user_data);
        } else {
            construct_resource_object(primary_model->object, 1u, hooks.model_construct_hooks);
        }
    }
    assign_core_model_slot(
        state.primary_model_04, primary_model, hooks.destroy_virtual_base, hooks.user_data);

    // 2. Construct temporary model name handle (VA 0x418460, literal VA 0x9f9b80),
    //    bind to primary_model (VA 0x43f140), then release temporary handle.
    std::int32_t primary_name_handle = -1;
    if (hooks.construct_model_name_handle != nullptr) {
        hooks.construct_model_name_handle(
            primary_name_handle, hooks.primary_model_name, hooks.user_data);
    } else {
        construct_model_resource_name_handle(
            primary_name_handle, hooks.primary_model_name, hooks.model_name_hooks);
    }
    if (hooks.set_model_handle != nullptr) {
        hooks.set_model_handle(state.primary_model_04, &primary_name_handle, hooks.user_data);
    }
    release_core_name_handle(primary_name_handle,
                             hooks.get_model_manager,
                             hooks.remove_model_handle,
                             hooks.model_remove_hooks,
                             hooks.user_data);

    // 3. Select subject model name (state.model_name_88 if non-empty, else default VA 0x9f9a24)
    //    and construct model name handle (VA 0x418460).
    const char* const subject_model_name =
        state.model_name_88.length != 0u ? narrow_text_cstr(state.model_name_88)
                                         : hooks.default_model_name;
    std::int32_t model_name_handle = -1;
    if (hooks.construct_model_name_handle != nullptr) {
        hooks.construct_model_name_handle(model_name_handle, subject_model_name, hooks.user_data);
    } else {
        construct_model_resource_name_handle(
            model_name_handle, subject_model_name, hooks.model_name_hooks);
    }

    // 4. Allocate and construct subject model (0x94 bytes, VA 0x442bd0 + VA 0x423b70(1)),
    //    assign into state.subject_model_08, bind model_name_handle, attach 4-byte tag
    //    object (vtable 0x9f9bc8) at +0x18, and register subject_model into view (VA 0x457bb0).
    ResourceCoreModel* subject_model = nullptr;
    if (hooks.allocate_model != nullptr) {
        subject_model = hooks.allocate_model(
            kResourceCoreModelBytes, kResourceCoreModelBytes, hooks.user_data);
    }
    if (subject_model != nullptr) {
        if (hooks.construct_model != nullptr) {
            subject_model = hooks.construct_model(subject_model, 1u, hooks.user_data);
        } else {
            construct_resource_object(subject_model->object, 1u, hooks.model_construct_hooks);
        }
    }
    assign_core_model_slot(
        state.subject_model_08, subject_model, hooks.destroy_virtual_base, hooks.user_data);

    if (hooks.set_model_handle != nullptr) {
        hooks.set_model_handle(state.subject_model_08, &model_name_handle, hooks.user_data);
    }

    ResourceCoreTagObject* tag_object = nullptr;
    if (hooks.allocate_tag_object != nullptr) {
        tag_object = hooks.allocate_tag_object(sizeof(std::uint32_t), hooks.user_data);
    }
    if (tag_object != nullptr) {
        tag_object->vtable_address = kResourceCoreTagObjectVtable;
    }
    if (state.subject_model_08 != nullptr) {
        state.subject_model_08->tag_18 = tag_object;
    }
    if (hooks.attach_view_model != nullptr) {
        hooks.attach_view_model(state.view_00, state.subject_model_08, hooks.user_data);
    }

    // 5. Select animation name (state.animation_name_a0 if non-empty, else default VA 0x9f9a38)
    //    and construct animation name handle (VA 0x418790).
    const char* const animation_name =
        state.animation_name_a0.length != 0u ? narrow_text_cstr(state.animation_name_a0)
                                             : hooks.default_animation_name;
    std::int32_t animation_name_handle = -1;
    if (hooks.construct_animation_name_handle != nullptr) {
        hooks.construct_animation_name_handle(
            animation_name_handle, animation_name, hooks.user_data);
    } else {
        construct_animation_resource_name_handle(
            animation_name_handle, animation_name, hooks.animation_name_hooks);
    }

    // 6. Optional animation controller setup (entered iff animation_name_a0 is non-empty
    //    OR model_name_88 is empty; original lines 316..326).
    if ((state.animation_name_a0.length != 0u || state.model_name_88.length == 0u) &&
        state.subject_model_08 != nullptr) {
        ResourceCoreAnimator* animator = nullptr;
        if (hooks.allocate_animator != nullptr) {
            animator = hooks.allocate_animator(
                kResourceCoreAnimatorBytes, kResourceCoreAnimatorBytes, hooks.user_data);
        }
        if (animator != nullptr) {
            if (hooks.construct_animator != nullptr) {
                animator = hooks.construct_animator(animator, 0u, hooks.user_data);
            } else {
                construct_resource_auxiliary(animator->auxiliary, 0u);
                animator->listener_04 = nullptr;
                animator->records = SlotRefVector{};
            }
        }

        // Caller retains animator before passing to assign_consume_owner_handle5c (VA 0x43f1b0).
        auto* const animator_ref =
            animator != nullptr ? reinterpret_cast<SlotRefObject*>(&animator->auxiliary) : nullptr;
        retain_slot_ref(animator_ref, nullptr, hooks.user_data);
        assign_consume_owner_handle5c(state.subject_model_08->owner_5c, animator_ref, ref_hooks);

        auto acquire_animator = [&]() -> ResourceCoreAnimator* {
            SlotRefObject* acquired = nullptr;
            acquire_owner_handle5c(state.subject_model_08->owner_5c, &acquired);
            return reinterpret_cast<ResourceCoreAnimator*>(acquired);
        };
        auto release_animator = [&](ResourceCoreAnimator* acquired) {
            auto* const slot_ptr = reinterpret_cast<SlotRefObject*>(acquired);
            release_slot_ref(slot_ptr, nullptr, hooks.destroy_virtual_base, hooks.user_data);
        };

        // 6a. Create initial animation record via VA 0x4427e0, then release temporary handle.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            SlotRefObject* created_slot = nullptr;
            if (hooks.create_record != nullptr) {
                hooks.create_record(*acquired, &created_slot, hooks.user_data);
            } else {
                ResourceRecordOwner proxy{};
                proxy.records = acquired->records;
                create_resource_record(proxy, &created_slot, hooks.record_create_hooks);
                acquired->records = proxy.records;
            }
            release_slot_ref(created_slot, nullptr, hooks.destroy_virtual_base, hooks.user_data);
            release_animator(acquired);
        }

        auto first_record = [](ResourceCoreAnimator* anim) -> ResourceRecord* {
            if (anim == nullptr || anim->records.begin == nullptr) {
                return nullptr;
            }
            return reinterpret_cast<ResourceRecord*>(anim->records.begin[0]);
        };

        // 6b. Set record byte +0x28 = 1.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            if (ResourceRecord* const rec = first_record(acquired); rec != nullptr) {
                rec->field_28 = static_cast<std::uint16_t>((rec->field_28 & 0xff00u) | 0x0001u);
            }
            release_animator(acquired);
        }

        // 6c. Set record float +0x0c = 1.0f (0x3f800000).
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            if (ResourceRecord* const rec = first_record(acquired); rec != nullptr) {
                rec->field_0c = 0x3f800000u;
            }
            release_animator(acquired);
        }

        // 6d. Assign animation_name_handle into record via VA 0x43f070.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            if (ResourceRecord* const rec = first_record(acquired); rec != nullptr) {
                if (hooks.assign_record_index != nullptr) {
                    hooks.assign_record_index(*rec, &animation_name_handle, hooks.user_data);
                } else {
                    ResourceIndexObject proxy{};
                    proxy.index = rec->field_08;
                    proxy.dirty = static_cast<std::uint8_t>((rec->field_28 >> 8) & 0xffu);
                    assign_resource_index(proxy, &animation_name_handle, 0u, hooks.animation_index_hooks);
                    rec->field_08 = proxy.index;
                    rec->field_28 = static_cast<std::uint16_t>(
                        (rec->field_28 & 0x00ffu) | (static_cast<std::uint16_t>(proxy.dirty) << 8));
                }
            }
            release_animator(acquired);
        }

        // 6e. Set record byte +0x2a = 1.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            if (ResourceRecord* const rec = first_record(acquired); rec != nullptr) {
                rec->field_2a = 1u;
            }
            release_animator(acquired);
        }

        // 6f. Set record byte +0x29 = 1.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            if (ResourceRecord* const rec = first_record(acquired); rec != nullptr) {
                rec->field_28 = static_cast<std::uint16_t>((rec->field_28 & 0x00ffu) | 0x0100u);
            }
            release_animator(acquired);
        }

        // 6g. Bind animator listener (+0x04) to &state.listener_128.
        if (ResourceCoreAnimator* const acquired = acquire_animator(); acquired != nullptr) {
            acquired->listener_04 = &state.listener_128;
            release_animator(acquired);
        }
    }

    // 7. Query model bounds via [0xc0d408] vtable +0x40 and configure view camera framing.
    Vec3 bounds_extents{0.0f, 0.0f, 0.0f};
    Vec3 bounds_center{0.0f, 0.0f, 0.0f};
    const bool has_bounds = hooks.query_bounds != nullptr &&
                            hooks.query_bounds(
                                state.subject_model_08, bounds_extents, bounds_center, 1u, hooks.user_data);

    const Vec3 up{0.0f, 1.0f, 0.0f};
    Matrix3x4 cam_matrix{};
    write_identity_matrix3x4(cam_matrix);

    if (has_bounds) {
        const float ext_sq = ((bounds_extents.y * bounds_extents.y) +
                              (bounds_extents.x * bounds_extents.x)) +
                             (bounds_extents.z * bounds_extents.z);
        const float radius = invoke_core_sqrt_float(ext_sq, hooks) * hooks.bounds_radius_scale;

        const Vec3 eye{
            (radius + bounds_center.x) + hooks.camera_offset.x,
            (radius + bounds_center.y) + hooks.camera_offset.y,
            (radius + bounds_center.z) + hooks.camera_offset.z,
        };
        const Vec3 dir{
            bounds_center.x - eye.x,
            bounds_center.y - eye.y,
            bounds_center.z - eye.z,
        };

        if (hooks.build_matrix_basis != nullptr) {
            hooks.build_matrix_basis(cam_matrix, dir, up, hooks.user_data);
        } else {
            default_build_core_matrix_basis(cam_matrix, dir, up, hooks);
        }
        cam_matrix.values[9] = eye.x;
        cam_matrix.values[10] = eye.y;
        cam_matrix.values[11] = eye.z;

        if (state.view_00 != nullptr && state.view_00->camera_1ac != nullptr) {
            state.view_00->camera_1ac->transform_44 = cam_matrix;
        }
        if (state.primary_model_04 != nullptr) {
            state.primary_model_04->object.matrix.values[9] = bounds_center.x;
            state.primary_model_04->object.matrix.values[10] = bounds_center.y;
            state.primary_model_04->object.matrix.values[11] = bounds_center.z;
        }

        const float dx = bounds_center.x - eye.x;
        const float dy = bounds_center.y - eye.y;
        const float dz = bounds_center.z - eye.z;
        const float dist_sq = ((dy * dy) + (dx * dx)) + (dz * dz);
        const float dist = static_cast<float>(
            invoke_core_sqrt_double(static_cast<double>(dist_sq), hooks));

        const float r_sq_x = radius * radius;
        const float r_sq_y = radius * radius;
        const float r_sq_z = radius * radius;
        const float diag = invoke_core_sqrt_float((r_sq_y + r_sq_x) + r_sq_z, hooks);

        if (state.view_00 != nullptr && state.view_00->camera_1ac != nullptr) {
            const float far_clip = dist + diag;
            state.view_00->camera_1ac->far_clip_0c = far_clip;
            if (hooks.min_far_clip > state.view_00->camera_1ac->far_clip_0c) {
                state.view_00->camera_1ac->far_clip_0c = hooks.min_far_clip;
            }
        }
    } else {
        const Vec3 eye{
            hooks.camera_offset.x + 0.0f,
            hooks.camera_offset.y + 0.0f,
            hooks.camera_offset.z + 0.0f,
        };
        const Vec3 dir{
            0.0f - eye.x,
            0.0f - eye.y,
            0.0f - eye.z,
        };

        if (hooks.build_matrix_basis != nullptr) {
            hooks.build_matrix_basis(cam_matrix, dir, up, hooks.user_data);
        } else {
            default_build_core_matrix_basis(cam_matrix, dir, up, hooks);
        }
        cam_matrix.values[9] = eye.x;
        cam_matrix.values[10] = eye.y;
        cam_matrix.values[11] = eye.z;

        if (state.view_00 != nullptr && state.view_00->camera_1ac != nullptr) {
            state.view_00->camera_1ac->transform_44 = cam_matrix;
        }
    }

    // 8. Release animation_name_handle first, then model_name_handle (reverse stack order).
    release_core_name_handle(animation_name_handle,
                             hooks.get_animation_manager,
                             hooks.remove_animation_handle,
                             hooks.animation_remove_hooks,
                             hooks.user_data);
    release_core_name_handle(model_name_handle,
                             hooks.get_model_manager,
                             hooks.remove_model_handle,
                             hooks.model_remove_hooks,
                             hooks.user_data);
}

bool load_script_resource(ScriptResource& resource,
                          const char* name,
                          const ScriptResourceLoadHooks& hooks) {
    // Original VA [0x453150, 0x4532d4], Decomp/native/script_resource_load.S.
    char path[kScriptResourcePathCapacity]{};

    auto format_into_path = [&](const char* format) {
        if (hooks.format_path != nullptr) {
            hooks.format_path(path, sizeof(path), format, name, hooks.extension, hooks.user_data);
        } else {
            default_format_script_path(path, sizeof(path), format, name, hooks.extension);
        }
    };

    format_into_path(hooks.primary_format);
    bool exists = hooks.vfs_exists != nullptr && hooks.vfs_exists(path, hooks.user_data);
    if (!exists) {
        format_into_path(hooks.fallback_format);
        exists = hooks.vfs_exists != nullptr && hooks.vfs_exists(path, hooks.user_data);
        if (!exists) {
            // Original jumps straight to .Lexit without modifying resource.size or resource.data.
            return false;
        }
    }

    ScriptFileHandle* file_handle = nullptr;
    if (hooks.vfs_open != nullptr) {
        hooks.vfs_open(&file_handle, path, 1u, hooks.user_data);
    }

    bool succeeded = false;
    if (file_handle != nullptr) {
        const bool is_open =
            hooks.file_is_open != nullptr && hooks.file_is_open(file_handle, hooks.user_data);
        if (is_open) {
            const std::uint32_t file_size =
                hooks.file_size != nullptr ? hooks.file_size(file_handle, hooks.user_data) : 0u;
            resource.size = file_size;

            std::uint8_t* const buffer =
                hooks.allocate_buffer != nullptr
                    ? hooks.allocate_buffer(file_size + 1u, hooks.user_data)
                    : nullptr;
            resource.data = buffer;

            if (buffer != nullptr) {
                const std::uint32_t bytes_read =
                    hooks.file_read != nullptr
                        ? hooks.file_read(file_handle, buffer, file_size, hooks.user_data)
                        : 0u;
                if (bytes_read == file_size) {
                    const bool is_lua_bytecode =
                        file_size >= 4u && buffer[0] == 0x1bu && buffer[1] == 0x4cu &&
                        buffer[2] == 0x75u && buffer[3] == 0x61u;
                    if (!is_lua_bytecode) {
                        buffer[file_size] = 0u;
                        ++resource.size;
                    }
                    succeeded = true;
                }
            }
        }
    }

    if (!succeeded) {
        resource.size = 0u;
    }

    if (file_handle != nullptr) {
        --file_handle->ref_count;
        if (file_handle->ref_count == 0u && hooks.file_destroy != nullptr) {
            hooks.file_destroy(file_handle, 1u, hooks.user_data);
        }
    }

    return succeeded;
}

} // namespace rr::recovered::resource
