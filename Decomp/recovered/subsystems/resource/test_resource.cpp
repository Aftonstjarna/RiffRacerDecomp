#include "resource.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace rr::recovered;
using namespace rr::recovered::resource;

struct ResourceEnv {
    IndexPool pool;
    int get_pool_calls = 0;
    std::vector<std::int32_t> removed_handles;
    std::vector<void*> deleted_objects;
    std::vector<std::string> order;
};

IndexPool* hook_get_pool(void* user_data) {
    auto* env = static_cast<ResourceEnv*>(user_data);
    ++env->get_pool_calls;
    env->order.push_back("get_pool");
    return &env->pool;
}

void hook_remove_handle(IndexPool&, std::int32_t handle, void* user_data) {
    auto* env = static_cast<ResourceEnv*>(user_data);
    env->removed_handles.push_back(handle);
    env->order.push_back("remove");
}

void hook_delete_object(void* object, void* user_data) {
    auto* env = static_cast<ResourceEnv*>(user_data);
    env->deleted_objects.push_back(object);
    env->order.push_back("delete");
}

struct VectorEnv {
    std::vector<std::int32_t> released_offsets;
    std::vector<void*> deleted_blocks;
    std::vector<std::string> order;
    PoolRecordVector* vec = nullptr;
    PoolRecord* replacement_begin = nullptr;

    std::vector<std::string> length_errors;
    std::vector<std::uint32_t> realloc_capacities;
};

void hook_release_slot(PoolRecord& rec, void* user_data) {
    auto* env = static_cast<VectorEnv*>(user_data);
    env->released_offsets.push_back(rec.name_offset);
    env->order.push_back("release");
    rec.name_offset = 0;
    if (env->replacement_begin != nullptr && env->vec != nullptr) {
        env->vec->begin = env->replacement_begin;
    }
}

void hook_delete_storage(void* block, void* user_data) {
    auto* env = static_cast<VectorEnv*>(user_data);
    env->deleted_blocks.push_back(block);
    env->order.push_back("delete_storage");
}

void hook_length_error(const char* message, void* user_data) {
    auto* env = static_cast<VectorEnv*>(user_data);
    env->length_errors.push_back(message);
}

void hook_reallocate(VectorHeader32&, std::uint32_t capacity, void* user_data) {
    auto* env = static_cast<VectorEnv*>(user_data);
    env->realloc_capacities.push_back(capacity);
}

void test_destroy_and_thunk() {
    ResourceEnv env{};
    env.pool.handle_to_dense = {1, 0};
    env.pool.records = {{10, 1u}, {20, 3u}};
    ResourceHooks hooks{&hook_get_pool, &hook_remove_handle, &hook_delete_object, &env};

    // 1. Negative slot: skips pool, updates vtables only.
    ResourceInstance neg{};
    neg.slot = -1;
    std::uint32_t custom_vb = 0;
    neg.virtual_base_vtable_slot = &custom_vb;
    ResourceInstance* ret = scalar_deleting_destructor_thunk(&neg.secondary, 0xfeu, hooks);
    assert(ret == &neg);
    assert(neg.primary_vtable_address == kPrimaryDestructorVtable);
    assert(custom_vb == kSecondaryDestructorVtable);
    assert(neg.secondary.vtable_address == kSecondaryBaseVtable);
    assert(neg.slot == -1);
    assert(env.get_pool_calls == 0);
    assert(env.deleted_objects.empty());

    // 2. Positive slot decrementing to nonzero + delete bit set.
    ResourceInstance nonzero{};
    nonzero.slot = 0;
    nonzero.unknown_0c = 0x1111u;
    nonzero.unknown_10 = 0x2222u;
    ret = scalar_deleting_destructor_thunk(&nonzero.secondary, 1u, hooks);
    assert(ret == &nonzero);
    assert(nonzero.slot == -1);
    assert(nonzero.unknown_0c == 0x1111u);
    assert(nonzero.unknown_10 == 0x2222u);
    assert(env.pool.records[1].references == 2u);
    assert(env.get_pool_calls == 1);
    assert(env.removed_handles.empty());
    assert(env.deleted_objects.size() == 1 && env.deleted_objects[0] == &nonzero);

    // 3. Positive slot decrementing to zero calls get_pool twice and removes handle before delete.
    env.get_pool_calls = 0;
    env.order.clear();
    env.deleted_objects.clear();
    ResourceInstance zero{};
    zero.slot = 1;
    ret = scalar_deleting_destructor_thunk(&zero.secondary, 0xffu, hooks);
    assert(ret == &zero);
    assert(zero.slot == -1);
    assert(env.pool.records[0].references == 0u);
    assert(env.get_pool_calls == 2);
    assert(env.removed_handles.size() == 1 && env.removed_handles[0] == 1);
    assert(env.order == (std::vector<std::string>{"get_pool", "get_pool", "remove", "delete"}));

    // 4. Wrapping 0 -> 0xffffffff does not trigger removal.
    env.removed_handles.clear();
    env.order.clear();
    ResourceInstance wrap{};
    wrap.slot = 1;
    destroy_instance(wrap, hooks);
    assert(env.pool.records[0].references == 0xffffffffu);
    assert(env.removed_handles.empty());
}

void test_dispose_record_vector() {
    VectorEnv env{};
    PoolVectorHooks hooks{&hook_release_slot, &hook_delete_storage, &env};

    // Null begin: leaves end and capacity_end untouched.
    PoolRecord dummy[2]{};
    PoolRecordVector null_vec{nullptr, dummy, dummy + 1};
    dispose_record_vector(null_vec, hooks);
    assert(null_vec.end == dummy);
    assert(null_vec.capacity_end == dummy + 1);
    assert(env.order.empty());

    // Nonnull empty: skips slot release, still calls delete_storage and zeroes fields.
    PoolRecordVector empty_vec{dummy, dummy, dummy + 2};
    dispose_record_vector(empty_vec, hooks);
    assert(empty_vec.begin == nullptr && empty_vec.end == nullptr &&
           empty_vec.capacity_end == nullptr);
    assert(env.order == (std::vector<std::string>{"delete_storage"}));
    assert(env.deleted_blocks.size() == 1 && env.deleted_blocks[0] == dummy);

    // Nonempty + begin reload check.
    env.order.clear();
    env.deleted_blocks.clear();
    PoolRecord items[5] = {{100, 1u}, {200, 2u}, {300, 3u}, {}, {}};
    PoolRecord alt_block{};
    PoolRecordVector vec{items, items + 3, items + 5};
    env.vec = &vec;
    env.replacement_begin = &alt_block;
    dispose_record_vector(vec, hooks);
    assert(env.released_offsets == (std::vector<std::int32_t>{100, 200, 300}));
    assert(items[0].name_offset == 0 && items[0].references == 1u);
    assert(items[2].name_offset == 0 && items[2].references == 3u);
    assert(env.deleted_blocks.size() == 1 && env.deleted_blocks[0] == &alt_block);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
}

void test_ensure_spare_32() {
    VectorEnv env{};
    VectorReserveHooks hooks{&hook_length_error, &hook_reallocate, &env};

    // Sufficient spare: no reallocate.
    VectorHeader32 h{0x1000u, 0x1010u, 0x1020u}; // size=2, cap=4, spare=2
    ensure_spare_32(h, 2u, hooks);
    assert(env.realloc_capacities.empty() && env.length_errors.empty());

    // Geometric 1.5x growth (cap=4 -> 6, required=2+3=5).
    ensure_spare_32(h, 3u, hooks);
    assert(env.realloc_capacities == (std::vector<std::uint32_t>{6u}));

    // Required clamp when required > 1.5x (cap=4 -> 6, required=2+10=12).
    env.realloc_capacities.clear();
    ensure_spare_32(h, 10u, hooks);
    assert(env.realloc_capacities == (std::vector<std::uint32_t>{12u}));

    // Max-size length error (size = 0x0fffffff, spare = 0, count = 0x10000001).
    env.realloc_capacities.clear();
    VectorHeader32 huge{0x00000000u, 0x7ffffff8u, 0x7ffffff8u};
    ensure_spare_32(huge, 0x10000001u, hooks);
    assert(env.length_errors.size() == 1);
    assert(std::strcmp(env.length_errors[0].c_str(), kVectorTooLongMessage) == 0);
    assert(env.realloc_capacities == (std::vector<std::uint32_t>{0x20000000u}));

    // Negative sar3 / wrapping addresses where spare >= count triggers no growth.
    env.length_errors.clear();
    env.realloc_capacities.clear();
    VectorHeader32 wrapped{0xfffffff0u, 0xfffffff0u, 0xffffffe8u}; // spare = (-8)>>3 = 0xffffffff
    ensure_spare_32(wrapped, 4u, hooks);
    assert(env.realloc_capacities.empty());
}

void test_table_acquire_and_ref_release() {
    struct RefEnv {
        std::vector<std::pair<RefCountedResource*, std::uint32_t>> destroyed;
    } env{};

    RefCountedResource r0{0x1111u, 2u};
    RefCountedResource r1{0x2222u, 0u};
    RefCountedResource* entries[3] = {&r0, nullptr, &r1};
    ResourceTable table{entries};

    RefCountedResource* out = &r0;
    acquire_table_resource(table, &out, 1u);
    assert(out == nullptr);

    acquire_table_resource(table, &out, 0u);
    assert(out == &r0 && r0.ref_count == 3u);

    acquire_table_resource(table, &out, 2u);
    assert(out == &r1 && r1.ref_count == 1u);

    RefCountHooks hooks{
        [](RefCountedResource* obj, std::uint32_t flags, void* user_data) {
            static_cast<RefEnv*>(user_data)->destroyed.emplace_back(obj, flags);
        },
        &env,
    };

    // Null slot pointer and pointer-to-null are no-ops.
    release_resource_reference(nullptr, hooks);
    RefCountedResource* null_slot = nullptr;
    release_resource_reference(&null_slot, hooks);
    assert(env.destroyed.empty());

    // Nonzero after decrement does not destroy and preserves slot pointer.
    RefCountedResource* slot0 = &r0;
    release_resource_reference(&slot0, hooks);
    assert(slot0 == &r0 && r0.ref_count == 2u);
    assert(env.destroyed.empty());

    // Decrement to zero invokes destroy(obj, 1) and does not clear slot.
    RefCountedResource* slot1 = &r1;
    release_resource_reference(&slot1, hooks);
    assert(slot1 == &r1 && r1.ref_count == 0u);
    assert(env.destroyed.size() == 1 && env.destroyed[0].first == &r1 &&
           env.destroyed[0].second == 1u);

    // Underflow 0 -> 0xffffffff does not invoke destroy.
    release_resource_reference(&slot1, hooks);
    assert(r1.ref_count == 0xffffffffu);
    assert(env.destroyed.size() == 1);
}

void test_virtual_base_reference_slot_release() {
    struct EmbeddedVirtualObject {
        VirtualBaseRefObject header;
        std::uint32_t payload = 0x55aa55aau;
        VirtualRefBase base;
    };

    struct VbEnv {
        std::vector<std::pair<VirtualRefBase*, std::uint32_t>> destroyed;
    } env{};

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(EmbeddedVirtualObject, base) -
                                    offsetof(EmbeddedVirtualObject, header.vbtable)),
    };

    EmbeddedVirtualObject obj{};
    obj.header.primary_vtable_address = 0x10101010u;
    obj.header.vbtable = vbtable;
    obj.base.vtable_address = 0x20202020u;
    obj.base.ref_count = 2u;

    VirtualBaseRefHooks hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            static_cast<VbEnv*>(user_data)->destroyed.emplace_back(base, flags);
        },
        &env,
    };

    VirtualBaseRefObject* null_slot = nullptr;
    release_virtual_base_reference_slot(&null_slot, hooks);
    assert(env.destroyed.empty());

    VirtualBaseRefObject* slot = &obj.header;
    release_virtual_base_reference_slot(&slot, hooks);
    assert(slot == &obj.header);
    assert(obj.base.ref_count == 1u);
    assert(env.destroyed.empty());

    release_virtual_base_reference_slot(&slot, hooks);
    assert(slot == &obj.header);
    assert(obj.base.ref_count == 0u);
    assert(env.destroyed.size() == 1 && env.destroyed[0].first == &obj.base &&
           env.destroyed[0].second == 1u);

    // Underflow 0 -> 0xffffffff does not invoke destroy.
    release_virtual_base_reference_slot(&slot, hooks);
    assert(obj.base.ref_count == 0xffffffffu);
    assert(env.destroyed.size() == 1);
}

struct TestSlotTarget {
    SlotRefObject header{};
    std::uint32_t id = 0;
    VirtualRefBase base{};
};

void init_slot_target(TestSlotTarget& target,
                      std::uint32_t id,
                      std::uint32_t ref_count,
                      const std::ptrdiff_t* vbtable) {
    target.header.vbtable = vbtable;
    target.id = id;
    target.base.vtable_address = 0x9000u + id;
    target.base.ref_count = ref_count;
}

void test_resize_reference_vector() {
    struct ResizeEnv {
        std::vector<SlotRefObject*> backing;
        std::vector<VirtualRefBase*> destroyed;
        std::vector<std::uint32_t> realloc_caps;
        std::vector<std::string> length_errors;
        std::vector<void*> deleted_blocks;
        int notify_calls = 0;
        bool throw_on_zero_init = false;
    } env{};

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotTarget, base)),
    };

    SlotRefVectorHooks hooks{};
    hooks.destroy_base = [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
        assert(flags == 1u);
        static_cast<ResizeEnv*>(user_data)->destroyed.push_back(base);
    };
    hooks.length_error = [](const char* msg, void* user_data) {
        static_cast<ResizeEnv*>(user_data)->length_errors.push_back(msg);
    };
    hooks.reallocate = [](SlotRefVector& vec, std::uint32_t cap, void* user_data) {
        auto* e = static_cast<ResizeEnv*>(user_data);
        e->realloc_caps.push_back(cap);
        const std::size_t cur_size = static_cast<std::size_t>(vec.end - vec.begin);
        std::vector<SlotRefObject*> next(cap, nullptr);
        for (std::size_t i = 0; i < cur_size; ++i) {
            next[i] = vec.begin[i];
        }
        e->backing = std::move(next);
        vec.begin = e->backing.data();
        vec.end = e->backing.data() + cur_size;
        vec.capacity_end = e->backing.data() + cap;
    };
    hooks.delete_storage = [](void* block, void* user_data) {
        static_cast<ResizeEnv*>(user_data)->deleted_blocks.push_back(block);
    };
    hooks.user_data = &env;

    // 1. Grow from empty to 4, then 1.5x growth to 6 when requesting 5.
    SlotRefVector vec{};
    resize_reference_vector(vec, 0u, hooks);
    assert(env.realloc_caps.empty());

    resize_reference_vector(vec, 4u, hooks);
    assert(env.realloc_caps == (std::vector<std::uint32_t>{4u}));
    assert(vec.end - vec.begin == 4);
    for (int i = 0; i < 4; ++i) {
        assert(vec.begin[i] == nullptr);
    }

    TestSlotTarget t0{};
    TestSlotTarget t1{};
    init_slot_target(t0, 0u, 1u, vbtable);
    init_slot_target(t1, 1u, 2u, vbtable);
    vec.begin[2] = &t0.header;
    vec.begin[3] = &t1.header;

    resize_reference_vector(vec, 5u, hooks);
    assert((env.realloc_caps == std::vector<std::uint32_t>{4u, 6u}));
    assert(vec.end - vec.begin == 5);
    assert(vec.capacity_end - vec.begin == 6);
    assert(vec.begin[4] == nullptr);

    // 2. Shrink from 5 to 2 releases [2..4]: t0 destroyed, t1 decremented to 1.
    resize_reference_vector(vec, 2u, hooks);
    assert(vec.end - vec.begin == 2);
    assert(t0.base.ref_count == 0u && t1.base.ref_count == 1u);
    assert(env.destroyed == (std::vector<VirtualRefBase*>{&t0.base}));

    // 3. Exception during zero_initialize invokes unwind storage release and rethrows.
    env.destroyed.clear();
    vec.begin[0] = &t1.header; // ref_count = 1
    vec.begin[1] = nullptr;
    hooks.zero_initialize = [](SlotRefObject**, std::uint32_t, void* user_data) {
        if (static_cast<ResizeEnv*>(user_data)->throw_on_zero_init) {
            throw 42;
        }
    };
    env.throw_on_zero_init = true;
    bool caught = false;
    try {
        resize_reference_vector(vec, 8u, hooks);
    } catch (int code) {
        caught = (code == 42);
    }
    assert(caught);
    assert(t1.base.ref_count == 0u);
    assert(env.destroyed == (std::vector<VirtualRefBase*>{&t1.base}));
    assert(env.deleted_blocks == (std::vector<void*>{env.backing.data()}));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
}

void test_worker_slot_remove() {
    struct RemoveEnv {
        std::vector<VirtualRefBase*> destroyed;
        std::vector<std::string> events;
    } env{};

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotTarget, base)),
    };

    WorkerSlotRemoveHooks hooks{};
    hooks.notify_flag_1000 = [](void* user_data) {
        static_cast<RemoveEnv*>(user_data)->events.push_back("notify");
    };
    hooks.vector_hooks.destroy_base = [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
        assert(flags == 1u);
        auto* e = static_cast<RemoveEnv*>(user_data);
        e->destroyed.push_back(base);
        e->events.push_back("destroy");
    };
    hooks.vector_hooks.user_data = &env;

    TestSlotTarget a{}, b{}, c{};
    init_slot_target(a, 1u, 1u, vbtable);
    init_slot_target(b, 2u, 1u, vbtable);
    init_slot_target(c, 3u, 1u, vbtable);

    // 1. Flag 0x1000 notifies, then removes matched slots [A, B, A] -> [B].
    SlotRefObject* storage[4] = {&a.header, &b.header, &a.header, nullptr};
    WorkerSlotOwner owner{};
    owner.flags = kWorkerFlagExternalNotify;
    owner.slots = {storage, storage + 3, storage + 4};
    a.base.ref_count = 2u;

    remove_worker_slot(owner, &a.header, hooks);
    assert(!env.events.empty() && env.events[0] == "notify");
    assert(owner.slots.end - owner.slots.begin == 1);
    assert(owner.slots.begin[0] == &b.header);
    assert(a.base.ref_count == 0u && b.base.ref_count == 1u);
    assert(env.destroyed == (std::vector<VirtualRefBase*>{&a.base}));

    // 2. Adjacent duplicates [A, A, B] skip the shifted duplicate on the single pass.
    env.events.clear();
    env.destroyed.clear();
    init_slot_target(a, 1u, 2u, vbtable);
    init_slot_target(b, 2u, 1u, vbtable);
    SlotRefObject* dup_storage[3] = {&a.header, &a.header, &b.header};
    owner.flags = 0u;
    owner.slots = {dup_storage, dup_storage + 3, dup_storage + 3};

    remove_worker_slot(owner, &a.header, hooks);
    assert(env.events.empty());
    assert(owner.slots.end - owner.slots.begin == 2);
    assert(owner.slots.begin[0] == &a.header && owner.slots.begin[1] == &b.header);
    assert(a.base.ref_count == 1u && b.base.ref_count == 1u);
}

void test_worker_global_record_construct() {
    struct FormatEnv {
        int calls = 0;
        char* dst = nullptr;
        std::size_t size = 0;
        const char* fmt = nullptr;
        const char* val = nullptr;
        char first_byte_before_format = 0x7f;
    } env{};

    WorkerGlobalRecord rec{};
    std::memset(static_cast<void*>(&rec), 0xa5, sizeof(rec));

    WorkerGlobalRecordHooks hooks{
        [](char* dst, std::size_t size, const char* fmt, const char* val, void* user_data) -> int {
            auto* e = static_cast<FormatEnv*>(user_data);
            ++e->calls;
            e->dst = dst;
            e->size = size;
            e->fmt = fmt;
            e->val = val;
            e->first_byte_before_format = dst[0];
            return std::snprintf(dst, size, fmt, val);
        },
        "%s",
        "worker",
        &env,
    };

    WorkerGlobalRecord* ret = construct_worker_global_record(rec, hooks);
    assert(ret == &rec);
    assert(rec.field_00 == -1);
    assert(rec.field_04 == 0u);
    assert(rec.field_08 == -1);
    assert(rec.field_0c == 0u);
    for (std::uint32_t v : rec.fields_30_through_64) {
        assert(v == 0u);
    }
    for (std::size_t i = 0; i < 0x100; ++i) {
        assert(rec.table_a[i] == 0u);
        assert(rec.table_b[i] == 0u);
    }
    assert(rec.field_468 == 0u);

    assert(env.calls == 1);
    assert(env.dst == rec.name);
    assert(env.size == 0x20u);
    assert(env.first_byte_before_format == '\0');
    assert(std::strcmp(rec.name, "worker") == 0);
    // Bytes after formatted NUL in name[7..31] were not pre-cleared by the constructor.
    assert(static_cast<unsigned char>(rec.name[0x1f]) == 0xa5u);
}

void test_acquire_owner_slots() {
    struct NegativeOffsetTarget {
        VirtualRefBase base{};
        std::uint32_t padding = 0x12345678u;
        SlotRefObject header{};
    };

    const std::ptrdiff_t pos_vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotTarget, base)),
    };
    const std::ptrdiff_t neg_vbtable[2] = {
        0,
        -static_cast<std::ptrdiff_t>(offsetof(NegativeOffsetTarget, header)),
    };

    TestSlotTarget target_pos{};
    init_slot_target(target_pos, 10u, 2u, pos_vbtable);

    NegativeOffsetTarget target_neg{};
    target_neg.base.vtable_address = 0xa000u;
    target_neg.base.ref_count = 5u;
    target_neg.header.vbtable = neg_vbtable;

    // 1. owner_handle5c_acquire: null slot writes nullptr and returns out.
    OwnerHandle5c owner5c{};
    std::memset(owner5c.unknown_00, 0x5a, sizeof(owner5c.unknown_00));
    owner5c.handle_5c = nullptr;
    SlotRefObject* out = &target_pos.header;
    assert(acquire_owner_handle5c(owner5c, &out) == &out);
    assert(out == nullptr);
    assert(target_pos.base.ref_count == 2u);
    assert(owner5c.unknown_00[0] == 0x5au);

    // 2. owner_handle5c_acquire: non-null slot stores *out, increments base->ref_count, returns out.
    owner5c.handle_5c = &target_pos.header;
    assert(acquire_owner_handle5c(owner5c, &out) == &out);
    assert(out == &target_pos.header);
    assert(target_pos.base.ref_count == 3u);
    assert(target_pos.base.vtable_address == 0x900au);

    // 3. owner_slot58_acquire: null slot writes nullptr and returns out.
    OwnerSlot58 owner58{};
    std::memset(owner58.unknown_00, 0x7c, sizeof(owner58.unknown_00));
    owner58.slot_58 = nullptr;
    out = &target_neg.header;
    assert(acquire_owner_slot58(owner58, &out) == &out);
    assert(out == nullptr);
    assert(target_neg.base.ref_count == 5u);
    assert(owner58.unknown_00[0] == 0x7cu);

    // 4. owner_slot58_acquire: negative vbtable[1] offset increments base->ref_count.
    owner58.slot_58 = &target_neg.header;
    assert(acquire_owner_slot58(owner58, &out) == &out);
    assert(out == &target_neg.header);
    assert(target_neg.base.ref_count == 6u);
    assert(target_neg.base.vtable_address == 0xa000u);

    // 5. Aliased out == &owner.handle_5c / &owner.slot_58 and null out / null vbtable.
    assert(acquire_owner_handle5c(owner5c, &owner5c.handle_5c) == &owner5c.handle_5c);
    assert(owner5c.handle_5c == &target_pos.header);
    assert(target_pos.base.ref_count == 4u);

    assert(acquire_owner_slot58(owner58, &owner58.slot_58) == &owner58.slot_58);
    assert(owner58.slot_58 == &target_neg.header);
    assert(target_neg.base.ref_count == 7u);

    assert(acquire_owner_handle5c(owner5c, nullptr) == nullptr);
    assert(acquire_owner_slot58(owner58, nullptr) == nullptr);
    assert(target_pos.base.ref_count == 4u);
    assert(target_neg.base.ref_count == 7u);

    SlotRefObject no_vbtable{};
    owner5c.handle_5c = &no_vbtable;
    out = nullptr;
    assert(acquire_owner_handle5c(owner5c, &out) == &out);
    assert(out == &no_vbtable);
}

} // namespace

int main() {
    test_destroy_and_thunk();
    test_dispose_record_vector();
    test_ensure_spare_32();
    test_table_acquire_and_ref_release();
    test_virtual_base_reference_slot_release();
    test_resize_reference_vector();
    test_worker_slot_remove();
    test_worker_global_record_construct();
    test_acquire_owner_slots();
    std::printf("PASS: test-resource\n");
    return 0;
}
