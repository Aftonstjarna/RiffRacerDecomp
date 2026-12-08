#include "resource.hpp"

#include <cassert>
#include <cmath>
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

void test_construct_record24() {
    ResourceRecord24 rec{};
    const std::uint32_t patterns[4] = {0u, 0xffffffffu, 0x80000000u, 0xa5a55a5au};
    for (std::uint32_t pat : patterns) {
        for (std::uint32_t& f : rec.fields) {
            f = pat;
        }
        ResourceRecord24* const ret = construct_record24(rec);
        assert(ret == &rec);
        assert(rec.fields[0] == 0u);
        assert(rec.fields[1] == 0u);
        assert(rec.fields[2] == 0u);
        assert(rec.fields[3] == 0xffffffffu);
        assert(rec.fields[4] == 0u);
        assert(rec.fields[5] == 0u);
    }
    // Idempotence on repeated call.
    assert(construct_record24(rec) == &rec);
    assert(rec.fields[3] == 0xffffffffu);
}

void test_acquire_indexed_resource() {
    // 1. Empty and null span reject index 0.
    ResourceIndex empty{};
    assert(acquire_indexed_resource(empty, 0u) == 0u);

    std::uint32_t entries[4] = {0x11u, 0u, 0x33u, 0x44u};
    std::uint32_t counters[4] = {10u, 0xffffffffu, 5u, 0x7fffffffu};

    // Short span (< 4 bytes) rejects index 0.
    empty.entries_begin = entries;
    empty.entries_end = reinterpret_cast<std::uint32_t*>(
        reinterpret_cast<std::uint8_t*>(entries) + 3u);
    empty.counters = counters;
    assert(acquire_indexed_resource(empty, 0u) == 0u);
    assert(counters[0] == 10u);

    // 2. Unaligned 11-byte span exposes 2 entries; index 2 and 0xffffffff rejected.
    ResourceIndex idx{};
    idx.entries_begin = entries;
    idx.entries_end = reinterpret_cast<std::uint32_t*>(
        reinterpret_cast<std::uint8_t*>(entries) + 11u);
    idx.counters = counters;
    assert(acquire_indexed_resource(idx, 2u) == 0u);
    assert(acquire_indexed_resource(idx, 0xffffffffu) == 0u);
    assert(counters[2] == 5u);

    // Valid index 0 increments counter and returns entry; index 1 wraps counter 0xffffffff -> 0 and returns 0.
    assert(acquire_indexed_resource(idx, 0u) == 0x11u);
    assert(counters[0] == 11u);
    assert(acquire_indexed_resource(idx, 1u) == 0u);
    assert(counters[1] == 0u);

    // 3. Full 4-entry span with signed counter wrap 0x7fffffff -> 0x80000000.
    idx.entries_end = entries + 4;
    assert(acquire_indexed_resource(idx, 3u) == 0x44u);
    assert(counters[3] == 0x80000000u);
    assert(acquire_indexed_resource(idx, 4u) == 0u);

    // 4. Reversed span (SAR-by-2 sign extends): index 0xffffffffu >= 0xffffffffu rejected.
    ResourceIndex rev{};
    rev.entries_begin = entries + 1;
    rev.entries_end = entries;
    rev.counters = counters;
    assert(acquire_indexed_resource(rev, 0xffffffffu) == 0u);

    // 5. Counters aliasing entries: reload observes incremented value.
    std::uint32_t aliased[2] = {0x100u, 0x200u};
    ResourceIndex alias_idx{};
    alias_idx.entries_begin = aliased;
    alias_idx.entries_end = aliased + 2;
    alias_idx.counters = aliased;
    assert(acquire_indexed_resource(alias_idx, 1u) == 0x201u);
    assert(aliased[1] == 0x201u);
}

struct ManagerTestEnv {
    std::vector<std::int16_t> handle_to_slot_buf;
    std::vector<std::int16_t> slot_to_handle_buf;
    std::vector<std::int16_t> free_handles_buf;
    std::vector<PoolRecord> records_buf;
    std::vector<std::uint8_t> arena;
    std::vector<std::string> events;
    bool allow_resize = true;
    int bounds_failures = 0;

    std::uint32_t append_arena_string(const char* text) {
        if (arena.size() < 4u) {
            arena.assign(4u, 0u);
        }
        const std::uint32_t offset = static_cast<std::uint32_t>(arena.size() - 4u);
        const std::size_t len = std::strlen(text) + 1u;
        arena.insert(arena.end(), text, text + len);
        return offset;
    }
};

void sync_int16_vec(Int16Vector& vec, std::vector<std::int16_t>& buf, std::size_t count) {
    vec.begin = buf.data();
    vec.end = buf.data() + count;
    vec.capacity_end = buf.data() + buf.size();
}

void sync_record_vec(PoolRecordVector& vec, std::vector<PoolRecord>& buf, std::size_t count) {
    vec.begin = buf.data();
    vec.end = buf.data() + count;
    vec.capacity_end = buf.data() + buf.size();
}

void test_insert_resource_manager_record() {
    ManagerTestEnv env{};
    env.arena.assign(4u, 0u);
    const std::uint32_t off_alpha = env.append_arena_string("alpha");
    const std::uint32_t off_beta = env.append_arena_string("beta");

    ResourceManager mgr{};
    ResourceManagerInsertHooks hooks{};
    hooks.resize_records = [](PoolRecordVector& vec, std::int32_t new_size, void* user_data) {
        auto* e = static_cast<ManagerTestEnv*>(user_data);
        e->events.push_back("resize_records:" + std::to_string(new_size));
        if (!e->allow_resize) {
            return;
        }
        e->records_buf.resize(static_cast<std::size_t>(new_size));
        sync_record_vec(vec, e->records_buf, static_cast<std::size_t>(new_size));
    };
    hooks.resize_int16 = [](Int16Vector& vec,
                            std::int32_t new_size,
                            std::int16_t fill_value,
                            void* user_data) {
        auto* e = static_cast<ManagerTestEnv*>(user_data);
        e->events.push_back("resize_int16:" + std::to_string(new_size));
        if (!e->allow_resize) {
            return;
        }
        auto* target = static_cast<std::vector<std::int16_t>*>(nullptr);
        if (vec.begin == e->handle_to_slot_buf.data()) {
            target = &e->handle_to_slot_buf;
        } else {
            target = &e->slot_to_handle_buf;
        }
        target->resize(static_cast<std::size_t>(new_size), fill_value);
        sync_int16_vec(vec, *target, static_cast<std::size_t>(new_size));
    };
    hooks.release_pool_slot = [](PoolRecord& slot, void* user_data) {
        auto* e = static_cast<ManagerTestEnv*>(user_data);
        e->events.push_back("release:" + std::to_string(slot.name_offset));
        slot.name_offset = 0;
    };
    hooks.allocate_pool_string = [](PoolRecord& slot, const char* text, void* user_data) {
        auto* e = static_cast<ManagerTestEnv*>(user_data);
        e->events.push_back(std::string("alloc:") + text);
        slot.name_offset = static_cast<std::int32_t>(e->append_arena_string(text));
    };
    hooks.get_arena = [](void* user_data) -> const std::uint8_t* {
        return static_cast<ManagerTestEnv*>(user_data)->arena.data();
    };
    hooks.bounds_failure = [](void* user_data) {
        ++static_cast<ManagerTestEnv*>(user_data)->bounds_failures;
    };
    hooks.user_data = &env;

    // Give each vector distinct backing so pointer disambiguation is unambiguous.
    env.handle_to_slot_buf.assign(1, -1);
    env.slot_to_handle_buf.assign(1, -1);
    env.records_buf.resize(1);
    sync_int16_vec(mgr.handle_to_slot, env.handle_to_slot_buf, 0u);
    sync_int16_vec(mgr.slot_to_handle, env.slot_to_handle_buf, 0u);
    sync_record_vec(mgr.records, env.records_buf, 0u);

    // 1. Insert slot 0 with growth (round_up(0+8, 8) = 8) and copy from external source.
    PoolRecord src_alpha{static_cast<std::int32_t>(off_alpha), 3u};
    const std::int32_t h0 = insert_resource_manager_record(mgr, &src_alpha, hooks);
    assert(h0 == 0);
    assert(mgr.live_records == 1u && mgr.max_records == 1u && mgr.next_fresh_handle == 1u);
    assert(env.records_buf.size() == 8u && env.slot_to_handle_buf.size() == 8u &&
           env.handle_to_slot_buf.size() == 8u);
    assert(env.handle_to_slot_buf[0] == 0 && env.slot_to_handle_buf[0] == 0);
    assert(env.slot_to_handle_buf[1] == -1 && env.handle_to_slot_buf[1] == -1);
    assert(env.records_buf[0].references == 3u);
    assert(std::strcmp(reinterpret_cast<const char*>(env.arena.data() + 4u +
                                                  env.records_buf[0].name_offset),
                       "alpha") == 0);
    assert(env.events == (std::vector<std::string>{
                             "resize_records:8", "resize_int16:8", "alloc:alpha", "resize_int16:8"}));

    // 2. Insert slot 1 with non-zero pre-existing destination name_offset: releases old before alloc.
    env.events.clear();
    env.records_buf[1].name_offset = 999;
    PoolRecord src_beta{static_cast<std::int32_t>(off_beta), 5u};
    const std::int32_t h1 = insert_resource_manager_record(mgr, &src_beta, hooks);
    assert(h1 == 1);
    assert(mgr.live_records == 2u && mgr.max_records == 2u && mgr.next_fresh_handle == 2u);
    assert(env.events == (std::vector<std::string>{"release:999", "alloc:beta"}));
    assert(env.handle_to_slot_buf[1] == 1 && env.slot_to_handle_buf[1] == 1);

    // 3. Free-handle stack pop bypasses next_fresh_handle and source == destination skips copy/release.
    env.events.clear();
    env.free_handles_buf = {7};
    sync_int16_vec(mgr.free_handles, env.free_handles_buf, 1u);
    env.records_buf[2].name_offset = 777;
    PoolRecord* const dest2 = &mgr.records.begin[2];
    dest2->references = 9u;
    const std::int32_t h2 = insert_resource_manager_record(mgr, dest2, hooks);
    assert(h2 == 7);
    assert(mgr.live_records == 3u && mgr.max_records == 3u && mgr.next_fresh_handle == 2u);
    assert(mgr.free_handles.end == mgr.free_handles.begin);
    assert(env.records_buf[2].name_offset == 777 && env.records_buf[2].references == 9u);
    assert(env.handle_to_slot_buf[7] == 2 && env.slot_to_handle_buf[2] == 7);
    assert(env.events.empty());

    // 4. Signed 16-bit high-water mark boundary: 0x7fff -> 0x8000 does not raise max_records.
    mgr.live_records = 0x7fffu;
    mgr.max_records = 0x7fffu;
    env.records_buf.resize(0x8001u);
    env.slot_to_handle_buf.resize(0x8001u, -1);
    env.handle_to_slot_buf.resize(8u, -1);
    sync_record_vec(mgr.records, env.records_buf, 0x8000u);
    sync_int16_vec(mgr.slot_to_handle, env.slot_to_handle_buf, 0x8000u);
    sync_int16_vec(mgr.handle_to_slot, env.handle_to_slot_buf, 8u);
    PoolRecord* const dest_max = &mgr.records.begin[0x7fff];
    dest_max->references = 1u;
    const std::int32_t h_max = insert_resource_manager_record(mgr, dest_max, hooks);
    assert(h_max == 2);
    assert(mgr.live_records == 0x8000u);
    assert(mgr.max_records == 0x7fffu);

    // 5. Bounds failure hook invoked when resize fails to provide slot.
    env.allow_resize = false;
    mgr.live_records = 0x8000u;
    assert(insert_resource_manager_record(mgr, &src_alpha, hooks) == -1);
    assert(env.bounds_failures == 1);
}

void test_get_resource_name_handle_text() {
    struct TextEnv {
        ResourceManagerSingleton singleton{};
        std::vector<std::uint8_t> arena;
        int get_calls = 0;
    } env{};

    env.arena.assign(4u, 0u);
    const std::string s0 = "first";
    const std::string s1 = "second";
    const std::uint32_t off0 = static_cast<std::uint32_t>(env.arena.size() - 4u);
    env.arena.insert(env.arena.end(), s0.c_str(), s0.c_str() + s0.size() + 1u);
    const std::uint32_t off1 = static_cast<std::uint32_t>(env.arena.size() - 4u);
    env.arena.insert(env.arena.end(), s1.c_str(), s1.c_str() + s1.size() + 1u);

    // Include negative signed int16 remapping index (-1) pointing before records_storage[1].
    PoolRecord records_storage[2] = {
        {static_cast<std::int32_t>(off1), 1u},
        {static_cast<std::int32_t>(off0), 2u},
    };
    std::int16_t handle_map[3] = {0, -1, 1};
    env.singleton.pool.handle_to_slot.begin = handle_map;
    env.singleton.pool.records.begin = &records_storage[1];

    const char* const empty_literal = "<empty>";
    ResourceNameHandleTextHooks hooks{
        [](void* user_data) -> ResourceManagerSingleton* {
            auto* e = static_cast<TextEnv*>(user_data);
            ++e->get_calls;
            return &e->singleton;
        },
        env.arena.data(),
        empty_literal,
        &env,
    };

    assert(get_resource_name_handle_text(-1, hooks) == empty_literal);
    assert(get_resource_name_handle_text(-2, hooks) == empty_literal);
    assert(get_resource_name_handle_text(INT32_MIN, hooks) == empty_literal);
    assert(env.get_calls == 0);

    assert(std::strcmp(get_resource_name_handle_text(0, hooks), "first") == 0);
    assert(std::strcmp(get_resource_name_handle_text(1, hooks), "second") == 0);
    assert(env.get_calls == 2);
}

void test_resource_base_and_flag_bitmap() {
    struct DerivedBase {
        ResourceBase base{};
        std::uint32_t guard = 0x12345678u;
        VirtualRefBase vbase{};
    };

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(DerivedBase, vbase)),
    };

    alignas(32) std::uint8_t pool_mem[128]{};
    auto* const d0 = reinterpret_cast<DerivedBase*>(pool_mem);
    auto* const d1 = reinterpret_cast<DerivedBase*>(pool_mem + 64u);
    d0->base.vbtable = vbtable;
    d0->base.field_04 = 1u;
    d0->base.field_08 = 2u;
    d0->base.next = &d1->base;
    d0->base.field_10 = 3u;
    d0->base.active = 0u;
    d0->guard = 0x12345678u;

    d1->base.vbtable = vbtable;
    d1->base.active = 0u;

    std::uint32_t words[2] = {0u, 0u};
    ResourceBitmap bitmap{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(pool_mem)),
        words,
        6u,
    };

    // 1. Construct d0 (even=0, odd=1) and verify fields, virtual base vtable, and bits 0..1.
    assert(construct_resource_base(d0->base, 0xdeadbeefu, bitmap) == &d0->base);
    assert(d0->vbase.vtable_address == kResourceBaseVirtualVtable);
    assert(d0->base.field_04 == 0u && d0->base.field_08 == 0u && d0->base.next == nullptr &&
           d0->base.field_10 == 0u && d0->base.active == 1u);
    assert(d0->guard == 0x12345678u);
    assert(words[0] == 0x00000003u);

    // 2. Construct d1 (offset 64 -> even=4, odd=5) with bit_count == 5 (even=4 set, odd=5 out of range).
    bitmap.bit_count = 5u;
    assert(construct_resource_base(d1->base, 0u, bitmap) == &d1->base);
    assert(words[0] == 0x00000013u);

    // 3. update_resource_flag_bitmap clears odd bit 1 on 0, sets on 0x80, ignores out-of-range bit 5.
    bitmap.bit_count = 6u;
    update_resource_flag_bitmap(d0->base, 0u, bitmap);
    assert(d0->base.active == 0u);
    assert(words[0] == 0x00000011u); // bit 0 and bit 4 remain set

    update_resource_flag_bitmap(d0->base, 0x80u, bitmap);
    assert(d0->base.active == 0x80u);
    assert(words[0] == 0x00000013u);

    bitmap.bit_count = 5u;
    update_resource_flag_bitmap(d1->base, 1u, bitmap);
    assert(d1->base.active == 1u);
    assert(words[0] == 0x00000013u);

    // 4. Wrapped 32-bit pool_base > &object produces huge bit index and does not write bitmap.
    ResourceBitmap wrapped_bitmap{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&d0->base)) + 32u,
        words,
        64u,
    };
    update_resource_flag_bitmap(d0->base, 0u, wrapped_bitmap);
    assert(words[0] == 0x00000013u);
}

void test_assign_consume_owner_handle5c() {
    struct AssignEnv {
        std::vector<std::pair<VirtualRefBase*, SlotRefObject*>> destroyed;
        OwnerHandle5c* owner = nullptr;
    } env{};

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotTarget, base)),
    };

    TestSlotTarget a{}, b{};
    init_slot_target(a, 1u, 1u, vbtable);
    init_slot_target(b, 2u, 2u, vbtable);

    OwnerHandle5c owner{};
    env.owner = &owner;
    SlotRefHooks hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            assert(flags == 1u);
            auto* e = static_cast<AssignEnv*>(user_data);
            e->destroyed.emplace_back(base, e->owner->handle_5c);
        },
        &env,
    };

    // 1. null -> null
    assign_consume_owner_handle5c(owner, nullptr, hooks);
    assert(owner.handle_5c == nullptr && env.destroyed.empty());

    // 2. null -> A (A starts at ref 1: retain -> 2, consume -> 1)
    assign_consume_owner_handle5c(owner, &a.header, hooks);
    assert(owner.handle_5c == &a.header && a.base.ref_count == 1u && env.destroyed.empty());

    // 3. A -> B (A destroyed while owner.handle_5c == &a.header; B ref 2 -> 3 -> 2)
    assign_consume_owner_handle5c(owner, &b.header, hooks);
    assert(owner.handle_5c == &b.header);
    assert(a.base.ref_count == 0u && b.base.ref_count == 2u);
    assert(env.destroyed.size() == 1u && env.destroyed[0].first == &a.base &&
           env.destroyed[0].second == &a.header);

    // 4. Self-assignment B -> B consumes incoming (ref 2 -> 1)
    env.destroyed.clear();
    assign_consume_owner_handle5c(owner, &b.header, hooks);
    assert(owner.handle_5c == &b.header && b.base.ref_count == 1u && env.destroyed.empty());

    // 5. B -> null destroys B (ref 1 -> 0) and clears slot.
    assign_consume_owner_handle5c(owner, nullptr, hooks);
    assert(owner.handle_5c == nullptr && b.base.ref_count == 0u);
    assert(env.destroyed.size() == 1u && env.destroyed[0].first == &b.base &&
           env.destroyed[0].second == &b.header);
}

void test_insert_model_and_animation_name() {
    struct PoolInsertEnv {
        std::uint8_t* arena = nullptr;
        std::vector<std::uint8_t> backing;
        ResourceManager manager{};
        std::vector<std::string> order;
        std::size_t allocated_bytes = 0;
        std::size_t zeroed_bytes = 0;
        std::string last_name;
        std::int32_t next_handle = 11;
    } env{};

    ResourceNamePoolInsertHooks hooks{
        &env.arena,
        [](std::size_t bytes, void* user_data) -> void* {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            e->order.push_back("allocate");
            e->allocated_bytes = bytes;
            e->backing.assign(bytes, 0xa5u);
            return e->backing.data();
        },
        [](void* dst, std::size_t bytes, void* user_data) {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            e->order.push_back("zero");
            e->zeroed_bytes = bytes;
            std::memset(dst, 0, bytes);
        },
        [](PoolRecord& slot, const char* text, void* user_data) {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            assert(slot.name_offset == 0 && slot.references == 0u);
            e->order.push_back("make");
            e->last_name = text;
            slot.name_offset = 16;
            slot.references = 1u;
        },
        [](void* user_data) -> ResourceManager* {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            e->order.push_back("get_manager");
            return &e->manager;
        },
        [](ResourceManager& mgr, const PoolRecord* src, void* user_data) -> std::int32_t {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            assert(&mgr == &e->manager);
            assert(src->name_offset == 16 && src->references == 1u);
            e->order.push_back("insert");
            return e->next_handle++;
        },
        [](PoolRecord& slot, void* user_data) {
            auto* e = static_cast<PoolInsertEnv*>(user_data);
            e->order.push_back("release");
            slot.name_offset = 0;
            slot.references = 0u;
        },
        &env,
    };

    // 1. Lazy arena init for model resource name.
    assert(insert_model_resource_name("hero.mdl", hooks) == 11);
    assert(env.arena == env.backing.data());
    assert(env.allocated_bytes == kPoolArenaSize && env.zeroed_bytes == kPoolArenaSize);
    std::uint32_t h0 = 0u;
    std::uint32_t h8 = 0u;
    std::memcpy(&h0, env.arena, 4u);
    std::memcpy(&h8, env.arena + 8u, 4u);
    assert(h0 == kPoolArenaInitialHeader0 && h8 == kPoolArenaInitialHeader8);
    assert(env.arena[4] == 0u && env.arena[12] == 0u);
    assert(env.last_name == "hero.mdl");
    assert(env.order == (std::vector<std::string>{
                             "allocate", "zero", "make", "get_manager", "insert", "release"}));

    // 2. Preinitialized arena skips allocate/zero for animation key.
    env.order.clear();
    assert(insert_animation_resource_key("run.anim", hooks) == 12);
    assert(env.last_name == "run.anim");
    assert(env.order == (std::vector<std::string>{"make", "get_manager", "insert", "release"}));
}

void test_append_reference_slot() {
    struct AppendEnv {
        std::vector<SlotRefObject*> backing;
        int spare_calls = 0;
    } env{};

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotTarget, base)),
    };

    TestSlotTarget t0{}, t1{};
    init_slot_target(t0, 1u, 1u, vbtable);
    init_slot_target(t1, 2u, 2u, vbtable);

    SlotRefAppendHooks hooks{
        [](SlotRefVector& vec, void* user_data) {
            auto* e = static_cast<AppendEnv*>(user_data);
            ++e->spare_calls;
            const std::size_t size = static_cast<std::size_t>(vec.end - vec.begin);
            std::size_t new_cap = size == 0u ? 2u : size * 2u;
            std::vector<SlotRefObject*> next(new_cap, nullptr);
            for (std::size_t i = 0; i < size; ++i) {
                next[i] = vec.begin[i];
            }
            e->backing = std::move(next);
            vec.begin = e->backing.data();
            vec.end = e->backing.data() + size;
            vec.capacity_end = e->backing.data() + new_cap;
        },
        nullptr,
        &env,
    };

    // 1. Empty vector grows and appends external non-null and null slots.
    SlotRefVector vec{};
    SlotRefObject* src0 = &t0.header;
    append_reference_slot(vec, &src0, hooks);
    assert(env.spare_calls == 1);
    assert(vec.end - vec.begin == 1);
    assert(vec.begin[0] == &t0.header && t0.base.ref_count == 2u);

    SlotRefObject* null_src = nullptr;
    append_reference_slot(vec, &null_src, hooks);
    assert(env.spare_calls == 1);
    assert(vec.end - vec.begin == 2 && vec.begin[1] == nullptr);

    // 2. Internal source at vec.begin[0] across reallocation.
    SlotRefObject** const old_internal = &vec.begin[0];
    append_reference_slot(vec, old_internal, hooks);
    assert(env.spare_calls == 2);
    assert(vec.end - vec.begin == 3);
    assert(vec.begin[2] == &t0.header && t0.base.ref_count == 3u);

    // 3. External source pointing at vec.end is NOT internal; reads *vec.end before overwriting.
    *vec.end = &t1.header;
    append_reference_slot(vec, vec.end, hooks);
    assert(vec.end - vec.begin == 4);
    assert(vec.begin[3] == &t1.header && t1.base.ref_count == 3u);

    // 4. Synthetic null destination with non-null capacity_end advances without reading source.
    SlotRefVector null_dest{nullptr, nullptr, vec.capacity_end};
    append_reference_slot(null_dest, nullptr, hooks);
    assert(reinterpret_cast<std::uintptr_t>(null_dest.end) == sizeof(SlotRefObject*));
}

void test_find_and_lookup_resource_name() {
    struct FindEnv {
        ResourceManagerSingleton singleton{};
        std::vector<std::uint8_t> arena;
        std::vector<PoolRecord> records;
        std::vector<std::int16_t> handles;
        bool current_is_null = false;
        int get_singleton_calls = 0;
        int get_arena_calls = 0;
        int make_calls = 0;
        int release_calls = 0;
        int bounds_calls = 0;
        bool throw_on_bounds = false;
    } env{};

    auto add_entry = [&](const char* str, std::int16_t handle) {
        if (env.arena.size() < 4u) {
            env.arena.assign(4u, 0u);
        }
        const std::uint32_t off = static_cast<std::uint32_t>(env.arena.size() - 4u);
        env.arena.insert(env.arena.end(), str, str + std::strlen(str) + 1u);
        env.records.push_back({static_cast<std::int32_t>(off), 1u});
        env.handles.push_back(handle);
    };

    add_entry("", -32768);
    add_entry("Alpha", -1);
    add_entry("alpha", 42);
    add_entry("ab", 10);
    add_entry("abc", 11);
    add_entry("alpha", 99); // duplicate should return first match 42
    const char high_bytes[] = {'h', static_cast<char>(0x80), static_cast<char>(0xff), '\0'};
    add_entry(high_bytes, 32767);

    auto sync_mgr = [&]() {
        env.singleton.pool.records.begin = env.records.data();
        env.singleton.pool.records.end = env.records.data() + env.records.size();
        env.singleton.pool.records.capacity_end = env.singleton.pool.records.end;
        env.singleton.pool.slot_to_handle.begin = env.handles.data();
        env.singleton.pool.live_records = static_cast<std::uint16_t>(env.records.size());
    };
    sync_mgr();

    ResourceNameFindHooks hooks{};
    hooks.allocate_pool_string = [](PoolRecord& slot, const char* name, void* user_data) {
        auto* e = static_cast<FindEnv*>(user_data);
        ++e->make_calls;
        const std::uint32_t off = static_cast<std::uint32_t>(e->arena.size() - 4u);
        e->arena.insert(e->arena.end(), name, name + std::strlen(name) + 1u);
        slot.name_offset = static_cast<std::int32_t>(off);
        slot.references = 0xdeadbeefu;
    };
    hooks.release_pool_slot = [](PoolRecord& slot, void* user_data) {
        auto* e = static_cast<FindEnv*>(user_data);
        ++e->release_calls;
        slot.name_offset = 0;
        slot.references = 0u;
    };
    hooks.get_singleton = [](void* user_data) -> ResourceManagerSingleton* {
        auto* e = static_cast<FindEnv*>(user_data);
        ++e->get_singleton_calls;
        return &e->singleton;
    };
    hooks.get_current_singleton = [](void* user_data) -> ResourceManagerSingleton* {
        auto* e = static_cast<FindEnv*>(user_data);
        return e->current_is_null ? nullptr : &e->singleton;
    };
    hooks.get_arena = [](void* user_data) -> const std::uint8_t* {
        auto* e = static_cast<FindEnv*>(user_data);
        ++e->get_arena_calls;
        return e->arena.data();
    };
    hooks.bounds_failure = [](void* user_data) {
        auto* e = static_cast<FindEnv*>(user_data);
        ++e->bounds_calls;
        if (e->throw_on_bounds) {
            throw 99;
        }
    };
    hooks.user_data = &env;

    // 1. Matches, case sensitivity, prefix, duplicates, high-bit bytes, and misses across all 3 functions.
    assert(find_worker_resource_name("", hooks) == -32768);
    assert(find_animation_resource_name("Alpha", hooks) == -1);
    assert(lookup_resource_name("alpha", hooks) == 42);
    assert(find_worker_resource_name("ab", hooks) == 10);
    assert(find_animation_resource_name("abc", hooks) == 11);
    assert(lookup_resource_name(high_bytes, hooks) == 32767);
    assert(find_worker_resource_name("missing", hooks) == -1);
    assert(find_animation_resource_name("missing", hooks) == -1);
    assert(lookup_resource_name("missing", hooks) == -1);
    assert(env.make_calls == 9 && env.release_calls == 9);

    // 2. Zero live_records skips get_arena and returns -1 while releasing temporary.
    env.singleton.pool.live_records = 0u;
    env.get_arena_calls = 0;
    assert(lookup_resource_name("alpha", hooks) == -1);
    assert(env.get_arena_calls == 0);
    assert(env.make_calls == 10 && env.release_calls == 10);

    // 3. Lazy current_singleton == nullptr triggers reload of singleton and arena inside loop.
    sync_mgr();
    env.current_is_null = true;
    env.get_singleton_calls = 0;
    env.get_arena_calls = 0;
    assert(find_worker_resource_name("Alpha", hooks) == -1);
    assert(env.get_singleton_calls == 2);
    assert(env.get_arena_calls == 2);

    // 4. Negative live_records sign-extends to unsigned >= available and triggers bounds_failure + RAII cleanup.
    env.current_is_null = false;
    env.singleton.pool.live_records = 0xffffu;
    env.records.clear();
    sync_mgr();
    env.singleton.pool.live_records = 0xffffu;
    env.throw_on_bounds = true;
    env.release_calls = 0;
    bool caught = false;
    try {
        lookup_resource_name("alpha", hooks);
    } catch (int code) {
        caught = (code == 99);
    }
    assert(caught && env.bounds_calls == 1 && env.release_calls == 1);
}

void test_assign_resource_index() {
    struct AssignIdxEnv {
        ResourceManagerSingleton singleton{};
        std::vector<std::int16_t> handle_to_slot{0, 1};
        std::vector<PoolRecord> records{{100, 1u}, {200, 2u}};
        int get_calls = 0;
        std::vector<std::int32_t> removed;
    } env{};

    env.singleton.pool.handle_to_slot.begin = env.handle_to_slot.data();
    env.singleton.pool.records.begin = env.records.data();

    ResourceIndexAssignHooks hooks{
        [](void* user_data) -> ResourceManagerSingleton* {
            auto* e = static_cast<AssignIdxEnv*>(user_data);
            ++e->get_calls;
            return &e->singleton;
        },
        [](ResourceManager& pool, std::int32_t handle, void* user_data) {
            auto* e = static_cast<AssignIdxEnv*>(user_data);
            assert(&pool == &e->singleton.pool);
            e->removed.push_back(handle);
        },
        &env,
    };

    // 1. Equal negative index: no pool access, sets dirty = 1.
    ResourceIndexObject obj{};
    obj.index = -1;
    obj.dirty = 0u;
    std::int32_t neg = -1;
    assign_resource_index(obj, &neg, 0x1234u, hooks);
    assert(obj.index == -1 && obj.dirty == 1u && env.get_calls == 0);

    // 2. -1 -> 0 increments record 0 (1 -> 2).
    obj.dirty = 0u;
    std::int32_t h0 = 0;
    assign_resource_index(obj, &h0, 0u, hooks);
    assert(obj.index == 0 && obj.dirty == 1u && env.records[0].references == 2u && env.get_calls == 1);

    // 3. Aliased source == &obj.index is a no-op except dirty = 1.
    obj.dirty = 0u;
    assign_resource_index(obj, &obj.index, 0u, hooks);
    assert(obj.dirty == 1u && env.records[0].references == 2u && env.get_calls == 1);

    // 4. 0 -> 1 decrements 0 (2 -> 1, no remove) and increments 1 (2 -> 3).
    std::int32_t h1 = 1;
    assign_resource_index(obj, &h1, 0u, hooks);
    assert(obj.index == 1 && env.records[0].references == 1u && env.records[1].references == 3u);
    assert(env.removed.empty());

    // 5. Swap 1 -> 0, then 0 -> -1 hits zero ref count on 0 and calls get_singleton twice + remove.
    assign_resource_index(obj, &h0, 0u, hooks);
    assert(obj.index == 0 && env.records[0].references == 2u && env.records[1].references == 2u);
    env.records[0].references = 1u;
    env.get_calls = 0;
    assign_resource_index(obj, &neg, 0u, hooks);
    assert(obj.index == -1 && obj.dirty == 1u && env.records[0].references == 0u);
    assert(env.get_calls == 2 && env.removed == (std::vector<std::int32_t>{0}));

    // 6. Underflow 0 -> 0xffffffff does not trigger remove_handle.
    env.removed.clear();
    obj.index = 0;
    assign_resource_index(obj, &neg, 0u, hooks);
    assert(env.records[0].references == 0xffffffffu && env.removed.empty());
}

void test_normalize_resource_name() {
    struct NormEnv {
        ResourceManagerSingleton* singleton = nullptr;
        std::string heap_buf;
        std::vector<std::string> constructed_names;
        int alloc_calls = 0;
    } env{};

    ResourceNameNormalizeHooks hooks{};
    hooks.assign_range = [](InlineNarrowText& dst,
                            const char* src,
                            std::uint32_t length,
                            void* user_data) {
        auto* e = static_cast<NormEnv*>(user_data);
        if (length < 16u) {
            if (length > 0u) {
                std::memcpy(dst.buffer, src, length);
            }
            dst.buffer[length] = 0u;
            dst.length = length;
            dst.capacity = 15u;
        } else {
            e->heap_buf.assign(src, length);
            char* const ptr = &e->heap_buf[0];
            std::memcpy(dst.buffer, &ptr, sizeof(ptr));
            dst.length = length;
            dst.capacity = length;
        }
    };
    hooks.allocate_singleton = [](std::size_t bytes, void* user_data) -> ResourceManagerSingleton* {
        assert(bytes == sizeof(ResourceManagerSingleton));
        auto* e = static_cast<NormEnv*>(user_data);
        ++e->alloc_calls;
        return new ResourceManagerSingleton{};
    };
    hooks.construct_manager = [](ResourceManager&, const char* name, void* user_data) {
        static_cast<NormEnv*>(user_data)->constructed_names.push_back(name);
    };
    hooks.singleton_slot = &env.singleton;
    hooks.user_data = &env;

    // 1. Empty input does not allocate singleton and preserves buffer[1..15].
    InlineNarrowText out{};
    std::memset(out.buffer, 0x55, sizeof(out.buffer));
    assert(normalize_resource_name(out, "", hooks) == &out);
    assert(out.length == 0u && out.capacity == 15u && out.buffer[0] == 0u &&
           out.buffer[1] == 0x55u);
    assert(env.singleton == nullptr && env.alloc_calls == 0);

    // 2. Non-empty inline input lazily constructs singleton with elAnimationResource and lowercases A-Z.
    assert(normalize_resource_name(out, "Mdl\\Car_01.BIN", hooks) == &out);
    assert(env.alloc_calls == 1 && env.singleton != nullptr);
    assert(env.constructed_names == (std::vector<std::string>{kAnimationResourceName}));
    assert(env.singleton->case_flag == 0u && env.singleton->slash_flag == 1u &&
           env.singleton->slash == '\\');
    assert(out.capacity == 15u && out.length == 14u);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "mdl\\car_01.bin") == 0);

    // 3. Custom slash '/' and NUL replacement + case_flag=1.
    env.singleton->slash = '/';
    assert(normalize_resource_name(out, "A\\B\\C", hooks) == &out);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "a/b/c") == 0);

    env.singleton->case_flag = 1u;
    env.singleton->slash = '\0';
    assert(normalize_resource_name(out, "A\\B\\C", hooks) == &out);
    assert(out.length == 5u);
    assert(std::memcmp(out.buffer, "A\0B\0C", 5u) == 0);

    env.singleton->slash_flag = 0u;
    assert(normalize_resource_name(out, "A\\B", hooks) == &out);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "A\\B") == 0);

    // 4. Long heap-allocated path (>= 16 chars) normalizes through heap pointer.
    env.singleton->case_flag = 0u;
    env.singleton->slash_flag = 1u;
    env.singleton->slash = '/';
    assert(normalize_resource_name(out, "TRACKS\\CITY_NIGHT\\MESH.DAT", hooks) == &out);
    assert(out.capacity >= 16u && out.length == 26u);
    assert(env.heap_buf == "tracks/city_night/mesh.dat");

    delete env.singleton;
}

void test_cleanup_request_resources() {
    struct CleanupEnv {
        RequestOwner* owner = nullptr;
        void* replacement_43c = nullptr;
        std::vector<void*> released;
        std::vector<std::string> observations;
    } env{};

    int r43c = 1, r43c_alt = 2, r440 = 3, r444 = 4, r448 = 5;
    RequestOwner owner{};
    env.owner = &owner;
    env.replacement_43c = &r43c_alt;

    RequestCleanupHooks hooks{
        [](void* res, void* user_data) -> std::uint32_t {
            auto* e = static_cast<CleanupEnv*>(user_data);
            e->released.push_back(res);
            if (e->owner->resource_440 == res) {
                e->observations.push_back("440_still_set");
                // Mutating resource_43c during 440's release must be observed
                // because resource_43c is fetched after 440's callback returns.
                e->owner->resource_43c = e->replacement_43c;
            } else if (e->owner->resource_43c == res) {
                assert(e->owner->resource_440 == nullptr);
                e->observations.push_back("43c_after_440_cleared");
            } else if (e->owner->resource_448 == res) {
                assert(e->owner->resource_43c == nullptr);
                e->observations.push_back("448_after_43c_cleared");
            } else if (e->owner->resource_444 == res) {
                assert(e->owner->resource_448 == nullptr);
                e->observations.push_back("444_after_448_cleared");
            }
            return 99u; // return value is ignored
        },
        &env,
    };

    // 1. All-null owner returns true without invoking release.
    assert(cleanup_request_resources(owner, hooks));
    assert(env.released.empty());

    // 2. Populated owner releases in exact order 440 -> 43c -> 448 -> 444
    //    and preserves fetch-next-before-clear-previous timing.
    owner.resource_43c = &r43c;
    owner.resource_440 = &r440;
    owner.resource_444 = &r444;
    owner.resource_448 = &r448;
    assert(cleanup_request_resources(owner, hooks));
    assert(owner.resource_43c == nullptr);
    assert(owner.resource_440 == nullptr);
    assert(owner.resource_444 == nullptr);
    assert(owner.resource_448 == nullptr);
    assert((env.released == std::vector<void*>{&r440, &r43c_alt, &r448, &r444}));
    assert((env.observations == std::vector<std::string>{
                                    "440_still_set",
                                    "43c_after_440_cleared",
                                    "448_after_43c_cleared",
                                    "444_after_448_cleared",
                                }));
}

void test_request_record40_copy_and_vector() {
    // 1. copy_request_record40_range: empty, multi-record, null single, overlapping 16/16/8.
    RequestRecord40 src[2]{};
    RequestRecord40 dst[2]{};
    for (std::uint32_t i = 0; i < 10u; ++i) {
        src[0].words[i] = 0x100u + i;
        src[1].words[i] = 0x200u + i;
    }
    assert(copy_request_record40_range(src, src, dst) == dst);
    assert(copy_request_record40_range(src, src + 2, dst) == dst + 2);
    assert(std::memcmp(src, dst, sizeof(src)) == 0);

    // Single null-destination record skips copy and returns +40.
    RequestRecord40* const null_end = copy_request_record40_range(src, src + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_end) == kRequestRecord40Bytes);

    // Overlap check: dst = buf + 8 observes group-0 write when reading group-1.
    std::uint8_t overlap_buf[48]{};
    for (std::uint8_t i = 0; i < 48u; ++i) {
        overlap_buf[i] = static_cast<std::uint8_t>(i + 1u);
    }
    const auto* const ov_first = reinterpret_cast<const RequestRecord40*>(overlap_buf);
    auto* const ov_dst = reinterpret_cast<RequestRecord40*>(overlap_buf + 8);
    (void)copy_request_record40_range(ov_first, ov_first + 1, ov_dst);
    // Group 0 copied [0..15] -> [8..23]; Group 1 read [16..31] where [16..23] now hold old [8..15]!
    for (std::size_t i = 0; i < 16u; ++i) {
        assert(overlap_buf[8u + i] == static_cast<std::uint8_t>(i + 1u));
    }
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(overlap_buf[24u + i] == static_cast<std::uint8_t>(i + 9u));
    }
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(overlap_buf[32u + i] == static_cast<std::uint8_t>(i + 25u));
    }
    // Group 2 copied [32..39] (which were just overwritten by group 1 with old [24..31]) -> [40..47].
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(overlap_buf[40u + i] == static_cast<std::uint8_t>(i + 25u));
    }

    // 2. reallocate_request_resource_vector & ensure_request_resource_vector_spare
    //    wired to copy_request_record40_range over a simulated 32-bit arena.
    struct ArenaEnv {
        std::uint8_t arena[4096]{};
        std::uint32_t next_offset = 0x40u;
        bool fail_next_alloc = false;
        int bad_alloc_calls = 0;
        int length_error_calls = 0;
        int move_calls = 0;
        std::vector<std::uint32_t> alloc_bytes;
        std::vector<std::uint32_t> dealloc_addrs;
    } env{};

    RequestResourceVectorHooks hooks{};
    hooks.allocate = [](std::uint32_t bytes, void* user_data) -> std::uint32_t {
        auto* e = static_cast<ArenaEnv*>(user_data);
        e->alloc_bytes.push_back(bytes);
        if (e->fail_next_alloc) {
            e->fail_next_alloc = false;
            return 0u;
        }
        const std::uint32_t addr = e->next_offset;
        e->next_offset += bytes;
        return addr;
    };
    hooks.deallocate = [](std::uint32_t addr, void* user_data) {
        static_cast<ArenaEnv*>(user_data)->dealloc_addrs.push_back(addr);
    };
    hooks.bad_alloc = [](void* user_data) {
        ++static_cast<ArenaEnv*>(user_data)->bad_alloc_calls;
    };
    hooks.length_error = [](const char* msg, void* user_data) {
        assert(std::strcmp(msg, kVectorTooLongMessage) == 0);
        ++static_cast<ArenaEnv*>(user_data)->length_error_calls;
    };
    hooks.move_range = [](std::uint32_t first,
                          std::uint32_t last,
                          std::uint32_t destination,
                          void* user_data) -> std::uint32_t {
        auto* e = static_cast<ArenaEnv*>(user_data);
        ++e->move_calls;
        if (first == last) {
            return destination;
        }
        const auto* const f = reinterpret_cast<const RequestRecord40*>(e->arena + first);
        const auto* const l = reinterpret_cast<const RequestRecord40*>(e->arena + last);
        auto* const d = destination != 0u
                            ? reinterpret_cast<RequestRecord40*>(e->arena + destination)
                            : nullptr;
        RequestRecord40* const res = copy_request_record40_range(f, l, d);
        if (destination == 0u) {
            return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(res));
        }
        return static_cast<std::uint32_t>(reinterpret_cast<std::uint8_t*>(res) - e->arena);
    };
    hooks.user_data = &env;

    // Grow from empty: 0 -> 1 -> 2 -> 3 -> 4 -> 6.
    VectorHeader32 vec{0u, 0u, 0u};
    ensure_request_resource_vector_spare(vec, 0xdeadbeefu, hooks);
    assert(vec.begin == 0x40u && vec.end == 0x40u && vec.capacity_end == 0x40u + 40u);
    // Write record 0 and advance end.
    std::memcpy(env.arena + vec.end, &src[0], sizeof(RequestRecord40));
    vec.end += 40u;

    // Sufficient spare check: grow to cap=2, write record 1, spare=0 -> grow to cap=3.
    ensure_request_resource_vector_spare(vec, 0u, hooks);
    assert(vec.capacity_end - vec.begin == 80u);
    assert(std::memcmp(env.arena + vec.begin, &src[0], sizeof(RequestRecord40)) == 0);
    assert(env.dealloc_addrs.size() == 1 && env.dealloc_addrs[0] == 0x40u);

    // With 1 spare slot left, ensure_spare is a no-op.
    const std::size_t allocs_before = env.alloc_bytes.size();
    ensure_request_resource_vector_spare(vec, 0u, hooks);
    assert(env.alloc_bytes.size() == allocs_before);

    // Fill slot 1 and grow cap=2 -> 3 (2 + 2/2 = 3).
    std::memcpy(env.arena + vec.end, &src[1], sizeof(RequestRecord40));
    vec.end += 40u;
    ensure_request_resource_vector_spare(vec, 0u, hooks);
    assert(vec.capacity_end - vec.begin == 120u);
    assert(vec.end - vec.begin == 80u);
    assert(std::memcmp(env.arena + vec.begin, &src[0], sizeof(RequestRecord40)) == 0);
    assert(std::memcmp(env.arena + vec.begin + 40u, &src[1], sizeof(RequestRecord40)) == 0);

    // Zero-capacity reallocate on empty range skips allocate, still calls move_range, frees old.
    vec.end = vec.begin;
    const int moves_before = env.move_calls;
    const std::uint32_t prev_begin = vec.begin;
    reallocate_request_resource_vector(vec, 0u, hooks);
    assert(env.move_calls == moves_before + 1);
    assert(env.dealloc_addrs.back() == prev_begin);
    assert(vec.begin == 0u && vec.end == 0u && vec.capacity_end == 0u);

    // Overflow capacity (> kMaxRequestRecord40Capacity) triggers bad_alloc without allocate.
    const std::size_t allocs_before_bad = env.alloc_bytes.size();
    reallocate_request_resource_vector(vec, kMaxRequestRecord40Capacity + 1u, hooks);
    assert(env.bad_alloc_calls == 1);
    assert(env.alloc_bytes.size() == allocs_before_bad);

    // Null allocation result triggers bad_alloc.
    vec = VectorHeader32{0u, 0u, 0u};
    env.fail_next_alloc = true;
    reallocate_request_resource_vector(vec, 2u, hooks);
    assert(env.bad_alloc_calls == 2);

    // Negative wrapping spare looks huge unsigned -> returns without growing.
    VectorHeader32 wrapped{0x100u, 0x100u, 0x100u - 40u};
    const std::size_t allocs_before_wrap = env.alloc_bytes.size();
    ensure_request_resource_vector_spare(wrapped, 0u, hooks);
    assert(env.alloc_bytes.size() == allocs_before_wrap);
}

void test_record20_cluster() {
    // 1. copy_record20_range: empty, multi-record, null single, overlap 16/4.
    Record20 s[2]{};
    Record20 d[2]{};
    for (std::uint8_t i = 0; i < 20u; ++i) {
        s[0].bytes[i] = static_cast<std::uint8_t>(0x10u + i);
        s[1].bytes[i] = static_cast<std::uint8_t>(0x40u + i);
    }
    assert(copy_record20_range(s, s, d) == d);
    assert(copy_record20_range(s, s + 2, d) == d + 2);
    assert(std::memcmp(s, d, sizeof(s)) == 0);
    assert(reinterpret_cast<std::uintptr_t>(copy_record20_range(s, s + 1, nullptr)) ==
           kRecord20Bytes);

    // Overlap: dst = buf + 4 -> 16-byte chunk writes [4..19] from [0..15],
    // then 4-byte tail reads [16..19] (now holding old [12..15]) -> [20..23].
    std::uint8_t ov[24]{};
    for (std::uint8_t i = 0; i < 24u; ++i) {
        ov[i] = static_cast<std::uint8_t>(i + 1u);
    }
    (void)copy_record20_range(ov, ov + 20, ov + 4);
    for (std::size_t i = 0; i < 16u; ++i) {
        assert(ov[4u + i] == static_cast<std::uint8_t>(i + 1u));
    }
    for (std::size_t i = 0; i < 4u; ++i) {
        assert(ov[20u + i] == static_cast<std::uint8_t>(13u + i));
    }

    // 2. Full integrated pipeline: append_record20 -> ensure_record20_spare ->
    //    reallocate_record20_vector -> copy_record20_range, including internal rebasing.
    struct Rec20Env {
        int bad_alloc_calls = 0;
        int length_error_calls = 0;
        std::vector<std::uint32_t> alloc_bytes;
        std::vector<void*> dealloc_ptrs;
        std::vector<std::uint32_t> override_caps;
    } env{};

    Record20VectorHooks hooks{};
    hooks.allocate = [](std::uint32_t bytes, void* user_data) -> void* {
        static_cast<Rec20Env*>(user_data)->alloc_bytes.push_back(bytes);
        return new std::uint8_t[bytes];
    };
    hooks.deallocate = [](void* ptr, void* user_data) {
        static_cast<Rec20Env*>(user_data)->dealloc_ptrs.push_back(ptr);
        delete[] static_cast<std::uint8_t*>(ptr);
    };
    hooks.bad_alloc = [](void* user_data) {
        ++static_cast<Rec20Env*>(user_data)->bad_alloc_calls;
    };
    hooks.length_error = [](const char* msg, void* user_data) {
        assert(std::strcmp(msg, kVectorTooLongMessage) == 0);
        ++static_cast<Rec20Env*>(user_data)->length_error_calls;
    };
    hooks.user_data = &env;

    Record20Vector vec{};
    // Append external record 0 (cap 0 -> 1).
    append_record20(vec, &s[0], hooks);
    assert(vec.end - vec.begin == 20 && vec.capacity_end - vec.begin == 20);
    assert(std::memcmp(vec.begin, &s[0], 20) == 0);

    // Append external record 1 (cap 1 -> 2).
    append_record20(vec, &s[1], hooks);
    assert(vec.end - vec.begin == 40 && vec.capacity_end - vec.begin == 40);
    assert(std::memcmp(vec.begin, &s[0], 20) == 0);
    assert(std::memcmp(vec.begin + 20, &s[1], 20) == 0);

    // Internal self-append of element 1 while full (cap 2 -> 3): must rebase across realloc!
    const void* const internal_src = vec.begin + 20;
    append_record20(vec, internal_src, hooks);
    assert(vec.end - vec.begin == 60 && vec.capacity_end - vec.begin == 60);
    assert(std::memcmp(vec.begin, &s[0], 20) == 0);
    assert(std::memcmp(vec.begin + 20, &s[1], 20) == 0);
    assert(std::memcmp(vec.begin + 40, &s[1], 20) == 0);

    // Append with spare available does not grow (cap=3 -> 4 first, then append 4th).
    append_record20(vec, &s[0], hooks); // cap 3 -> 4 (3 + 1 = 4)
    assert(vec.end - vec.begin == 80 && vec.capacity_end - vec.begin == 80);
    // Clean up via zero-capacity reallocate on empty range.
    vec.end = vec.begin;
    reallocate_record20_vector(vec, 0u, hooks);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

    // Max-capacity bad_alloc check.
    reallocate_record20_vector(vec, kMaxRecord20Capacity + 1u, hooks);
    assert(env.bad_alloc_calls == 1);

    // ensure_record20_spare with reallocate_override: geometric growth cap=4 -> 6.
    Record20VectorHooks override_hooks = hooks;
    override_hooks.reallocate_override = [](Record20Vector&,
                                            std::uint32_t cap,
                                            void* user_data) {
        static_cast<Rec20Env*>(user_data)->override_caps.push_back(cap);
    };
    std::uint8_t fake_buf[80]{};
    Record20Vector full4{fake_buf, fake_buf + 80, fake_buf + 80};
    ensure_record20_spare(full4, nullptr, override_hooks);
    assert((env.override_caps == std::vector<std::uint32_t>{6u}));

    // append_record20 with null end (when ensure_spare_override leaves end null) advances to 20.
    Record20Vector null_vec{};
    Record20VectorHooks noop_hooks{};
    noop_hooks.ensure_spare_override = [](Record20Vector&, const void*, void*) {};
    append_record20(null_vec, &s[0], noop_hooks);
    assert(reinterpret_cast<std::uintptr_t>(null_vec.end) == kRecord20Bytes);
}

void test_owner_slot214_assign() {
    struct TestVBObject {
        VirtualBaseRefObject front{};
        VirtualRefBase base{};
    };

    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestVBObject, base) -
                                    offsetof(TestVBObject, front.vbtable)),
    };

    TestVBObject obj_a{};
    obj_a.front.vbtable = vbtable;
    obj_a.base.ref_count = 1u;

    TestVBObject obj_b{};
    obj_b.front.vbtable = vbtable;
    obj_b.base.ref_count = 3u;

    TestVBObject obj_wrap{};
    obj_wrap.front.vbtable = vbtable;
    obj_wrap.base.ref_count = 0u;

    OwnerSlot214 owner{};
    struct AssignEnv {
        OwnerSlot214* owner = nullptr;
        VirtualBaseRefObject* expected_old_during_destroy = nullptr;
        std::vector<std::pair<VirtualRefBase*, std::uint32_t>> destroyed;
    } env{};
    env.owner = &owner;

    VirtualBaseRefHooks hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            auto* e = static_cast<AssignEnv*>(user_data);
            // Callback must observe old slot_214 before incoming is stored!
            assert(e->owner->slot_214 == e->expected_old_during_destroy);
            e->destroyed.emplace_back(base, flags);
        },
        &env,
    };

    // 1. Null -> obj_a retains obj_a.
    assign_owner_slot214(owner, &obj_a.front, hooks);
    assert(owner.slot_214 == &obj_a.front && obj_a.base.ref_count == 2u);
    assert(env.destroyed.empty());

    // 2. Identity no-op does not touch ref counts.
    assign_owner_slot214(owner, &obj_a.front, hooks);
    assert(obj_a.base.ref_count == 2u);

    // 3. Decrement to 1 then replace obj_a -> obj_b triggers destroy(obj_a.base, 1) before store.
    obj_a.base.ref_count = 1u;
    env.expected_old_during_destroy = &obj_a.front;
    assign_owner_slot214(owner, &obj_b.front, hooks);
    assert(owner.slot_214 == &obj_b.front);
    assert(obj_a.base.ref_count == 0u && obj_b.base.ref_count == 4u);
    assert(env.destroyed.size() == 1 && env.destroyed[0].first == &obj_a.base &&
           env.destroyed[0].second == 1u);

    // 4. Replace obj_b -> nullptr decrements obj_b without destroying.
    assign_owner_slot214(owner, nullptr, hooks);
    assert(owner.slot_214 == nullptr && obj_b.base.ref_count == 3u);
    assert(env.destroyed.size() == 1);

    // 5. Wraparound 0 -> 0xffffffff does not destroy.
    owner.slot_214 = &obj_wrap.front;
    assign_owner_slot214(owner, nullptr, hooks);
    assert(owner.slot_214 == nullptr && obj_wrap.base.ref_count == 0xffffffffu);
    assert(env.destroyed.size() == 1);
}

void test_node_chain_and_reference_slot_ops() {
    // 1. find_terminal_slot_vector (0x457f70).
    SlotChainNode n0{}, n1{}, n2{};
    assert(find_terminal_slot_vector(n0) == &n0.slots);
    n0.next = &n1;
    n1.next = &n2;
    assert(find_terminal_slot_vector(n0) == &n2.slots);

    struct TestSlotObj {
        SlotRefObject slot{};
        VirtualRefBase base{};
    };
    const std::ptrdiff_t vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(TestSlotObj, base) - offsetof(TestSlotObj, slot)),
    };

    TestSlotObj o0{}, o1{}, o2{}, o3{};
    o0.slot.vbtable = vbtable;
    o1.slot.vbtable = vbtable;
    o2.slot.vbtable = vbtable;
    o3.slot.vbtable = vbtable;
    o0.base.ref_count = 1u;
    o1.base.ref_count = 2u;
    o2.base.ref_count = 0u; // will wrap to 0xffffffff
    o3.base.ref_count = 5u;

    // 2. remove_reference_slot_tail (0x4580a0): forward release, 30-bit mask,
    //    captured new_end even if callback mutates vec.end, removed slots preserved.
    SlotRefObject* backing[4] = {&o0.slot, nullptr, &o1.slot, &o2.slot};
    SlotRefVector vec{backing, backing + 4, backing + 4};
    struct TailEnv {
        SlotRefVector* vec = nullptr;
        std::vector<VirtualRefBase*> destroyed;
    } tail_env{&vec, {}};
    SlotRefHooks tail_hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            assert(flags == 1u);
            auto* e = static_cast<TailEnv*>(user_data);
            e->destroyed.push_back(base);
            e->vec->end = nullptr; // must be overwritten by captured new_end
        },
        &tail_env,
    };

    // Remove 3 slots using top-2-bits set (0x80000003u -> slot_distance = 3).
    o1.base.ref_count = 1u;
    remove_reference_slot_tail(vec, 0x80000003u, tail_hooks);
    assert(vec.end == backing + 1);
    assert(o0.base.ref_count == 1u); // untouched
    assert(o1.base.ref_count == 0u);
    assert(o2.base.ref_count == 0xffffffffu); // wrapped, no destroy
    assert(tail_env.destroyed.size() == 1 && tail_env.destroyed[0] == &o1.base);
    assert(backing[2] == &o1.slot && backing[3] == &o2.slot); // not cleared

    // 3. assign_reference_slot_range (0x43efd0): skip equal, reload *first after destroy.
    o0.base.ref_count = 1u;
    o1.base.ref_count = 2u;
    o2.base.ref_count = 3u;
    o3.base.ref_count = 4u;
    SlotRefObject* src_slots[3] = {&o1.slot, &o2.slot, nullptr};
    SlotRefObject* dst_slots[3] = {&o0.slot, &o2.slot, &o1.slot};

    struct RangeEnv {
        SlotRefObject** src_to_mutate = nullptr;
        SlotRefObject* replacement = nullptr;
        std::vector<VirtualRefBase*> destroyed;
    } range_env{&src_slots[0], &o3.slot, {}};
    SlotRefHooks range_hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            assert(flags == 1u);
            auto* e = static_cast<RangeEnv*>(user_data);
            e->destroyed.push_back(base);
            // Mutate *first during release of old *output[0]: must be reloaded!
            *e->src_to_mutate = e->replacement;
        },
        &range_env,
    };

    assert(assign_reference_slot_range(src_slots, src_slots, dst_slots, range_hooks) == dst_slots);
    SlotRefObject** const end_out =
        assign_reference_slot_range(src_slots, src_slots + 3, dst_slots, range_hooks);
    assert(end_out == dst_slots + 3);
    assert(range_env.destroyed.size() == 1 && range_env.destroyed[0] == &o0.base);
    assert(dst_slots[0] == &o3.slot && o3.base.ref_count == 5u);
    assert(dst_slots[1] == &o2.slot && o2.base.ref_count == 3u); // equal -> skipped
    assert(dst_slots[2] == nullptr && o1.base.ref_count == 1u);

    // 4. copy_retain_pointer_slot_range (0x44be60).
    RefCountedResource r0{0x10u, 1u};
    RefCountedResource r1{0x20u, 0xffffffffu};
    RefCountedResource old_dst{0x30u, 7u};
    RefCountedResource* psrc[3] = {&r0, nullptr, &r1};
    RefCountedResource* pdst[3] = {&old_dst, &old_dst, &old_dst};

    copy_retain_pointer_slot_range(psrc, psrc, pdst);
    assert(pdst[0] == &old_dst && r0.ref_count == 1u);

    copy_retain_pointer_slot_range(psrc, psrc + 3, pdst);
    assert(pdst[0] == &r0 && r0.ref_count == 2u);
    assert(pdst[1] == nullptr);
    assert(pdst[2] == &r1 && r1.ref_count == 0u); // wrapped
    assert(old_dst.ref_count == 7u);              // never released

    // Single-element null destination skips read and retain.
    copy_retain_pointer_slot_range(psrc, psrc + 1, nullptr);
    assert(r0.ref_count == 2u);
}

void test_manager_construct_and_texture_singleton() {
    // 1. construct_resource_manager (0x417810) with inline default copy.
    ResourceManager manager{};
    PoolRecord dummy_rec{1, 2u};
    std::int16_t dummy_i16 = 7;
    manager.handle_to_slot = {&dummy_i16, &dummy_i16 + 1, &dummy_i16 + 1};
    manager.slot_to_handle = {&dummy_i16, &dummy_i16 + 1, &dummy_i16 + 1};
    manager.free_handles = {&dummy_i16, &dummy_i16 + 1, &dummy_i16 + 1};
    manager.records = {&dummy_rec, &dummy_rec + 1, &dummy_rec + 1};
    manager.live_records = 9u;
    manager.max_records = 10u;
    manager.next_fresh_handle = 11u;
    manager.unused_36 = 12u;

    ResourceManager* const ret = construct_resource_manager(manager, "elInstance");
    assert(ret == &manager);
    assert(manager.handle_to_slot.begin == nullptr && manager.handle_to_slot.end == nullptr &&
           manager.handle_to_slot.capacity_end == nullptr);
    assert(manager.slot_to_handle.begin == nullptr && manager.slot_to_handle.end == nullptr &&
           manager.slot_to_handle.capacity_end == nullptr);
    assert(manager.free_handles.begin == nullptr && manager.free_handles.end == nullptr &&
           manager.free_handles.capacity_end == nullptr);
    assert(manager.records.begin == nullptr && manager.records.end == nullptr &&
           manager.records.capacity_end == nullptr);
    assert(manager.live_records == 0u && manager.max_records == 0u &&
           manager.next_fresh_handle == 0u && manager.unused_36 == 0u);
    assert(manager.name.length == 10u && manager.name.capacity == 15u);
    assert(std::strcmp(reinterpret_cast<const char*>(manager.name.buffer), "elInstance") == 0);

    // Custom assign_range hook receives exact string length (including >= 16 bytes).
    struct AssignEnv {
        std::string captured;
        std::uint32_t captured_len = 0u;
    } assign_env{};
    ResourceManagerConstructHooks assign_hooks{
        [](InlineNarrowText& dst, const char* src, std::uint32_t len, void* user_data) {
            auto* e = static_cast<AssignEnv*>(user_data);
            e->captured.assign(src, len);
            e->captured_len = len;
            dst.length = len;
        },
        &assign_env,
    };
    construct_resource_manager(manager, kTextureResourceName, assign_hooks);
    assert(assign_env.captured == "elTextureResource");
    assert(assign_env.captured_len == 17u);
    assert(manager.name.length == 17u);

    // 2. get_texture_resource_manager (0x417540).
    struct SingletonEnv {
        ResourceManagerSingleton storage{};
        int alloc_calls = 0;
        int ctor_calls = 0;
        std::string ctor_name;
        bool fail_alloc = false;
    } senv{};
    ResourceManagerSingleton* slot = nullptr;
    ResourceManagerSingletonHooks shooks{
        &slot,
        [](std::size_t bytes, void* user_data) -> ResourceManagerSingleton* {
            assert(bytes == sizeof(ResourceManagerSingleton));
            auto* e = static_cast<SingletonEnv*>(user_data);
            ++e->alloc_calls;
            return e->fail_alloc ? nullptr : &e->storage;
        },
        [](ResourceManager& pool, const char* name, void* user_data) {
            auto* e = static_cast<SingletonEnv*>(user_data);
            ++e->ctor_calls;
            e->ctor_name = name;
            construct_resource_manager(pool, "tex");
        },
        nullptr,
        &senv,
    };

    // Null allocation path.
    senv.fail_alloc = true;
    assert(get_texture_resource_manager(shooks) == nullptr);
    assert(slot == nullptr && senv.alloc_calls == 1 && senv.ctor_calls == 0);

    // Lazy creation path.
    senv.fail_alloc = false;
    ResourceManagerSingleton* const created = get_texture_resource_manager(shooks);
    assert(created == &senv.storage && slot == &senv.storage);
    assert(senv.alloc_calls == 2 && senv.ctor_calls == 1);
    assert(senv.ctor_name == kTextureResourceName);
    assert(created->initial_case_flag == 0u && created->initial_slash_flag == 1u &&
           created->initial_slash == '\\');
    assert(created->case_flag == 0u && created->slash_flag == 1u && created->slash == '\\');

    // Cached hit skips allocator and constructor.
    assert(get_texture_resource_manager(shooks) == &senv.storage);
    assert(senv.alloc_calls == 2 && senv.ctor_calls == 1);
}

void test_instance_and_model_name_ops_and_handles() {
    // 1. insert_instance_resource_name (0x41a050).
    struct InsertEnv {
        std::vector<std::uint8_t> arena_storage;
        std::uint8_t* arena = nullptr;
        ResourceManager manager{};
        int alloc_arena_calls = 0;
        int release_calls = 0;
        std::string allocated_name;
    } ienv{};
    ResourceNamePoolInsertHooks ihooks{
        &ienv.arena,
        [](std::size_t bytes, void* user_data) -> void* {
            assert(bytes == kPoolArenaSize);
            auto* e = static_cast<InsertEnv*>(user_data);
            ++e->alloc_arena_calls;
            e->arena_storage.assign(bytes, 0xaa);
            return e->arena_storage.data();
        },
        nullptr,
        [](PoolRecord& slot, const char* text, void* user_data) {
            auto* e = static_cast<InsertEnv*>(user_data);
            e->allocated_name = text;
            slot.name_offset = 64;
        },
        [](void* user_data) -> ResourceManager* {
            return &static_cast<InsertEnv*>(user_data)->manager;
        },
        [](ResourceManager&, const PoolRecord* src, void*) -> std::int32_t {
            assert(src->name_offset == 64 && src->references == 0u);
            return 5;
        },
        [](PoolRecord& slot, void* user_data) {
            ++static_cast<InsertEnv*>(user_data)->release_calls;
            slot.name_offset = 0;
        },
        &ienv,
    };

    assert(insert_instance_resource_name("track\\node", ihooks) == 5);
    assert(ienv.alloc_arena_calls == 1 && ienv.release_calls == 1);
    assert(ienv.allocated_name == "track\\node");
    std::uint32_t h0 = 0u, h8 = 0u;
    std::memcpy(&h0, ienv.arena, sizeof(h0));
    std::memcpy(&h8, ienv.arena + 8u, sizeof(h8));
    assert(h0 == kPoolArenaInitialHeader0 && h8 == kPoolArenaInitialHeader8);

    // Second insert reuses existing arena.
    assert(insert_instance_resource_name("other", ihooks) == 5);
    assert(ienv.alloc_arena_calls == 1 && ienv.release_calls == 2);

    // 2. normalize_instance_resource_name (0x41a110) & normalize_model_resource_name (0x41a850).
    struct NormEnv {
        ResourceManagerSingleton storage{};
        ResourceManagerSingleton* slot = nullptr;
        std::string manager_name;
        int alloc_calls = 0;
    };
    auto make_norm_hooks = [](NormEnv& env) {
        return ResourceNameNormalizeHooks{
            nullptr,
            [](std::size_t bytes, void* user_data) -> ResourceManagerSingleton* {
                assert(bytes == sizeof(ResourceManagerSingleton));
                auto* e = static_cast<NormEnv*>(user_data);
                ++e->alloc_calls;
                return &e->storage;
            },
            [](ResourceManager& pool, const char* name, void* user_data) {
                auto* e = static_cast<NormEnv*>(user_data);
                e->manager_name = name;
                construct_resource_manager(pool, "norm");
            },
            &env.slot,
            &env,
        };
    };

    NormEnv inst_env{};
    InlineNarrowText out{};
    assert(normalize_instance_resource_name(out, "", make_norm_hooks(inst_env)) == &out);
    assert(out.length == 0u && inst_env.alloc_calls == 0 && inst_env.slot == nullptr);

    normalize_instance_resource_name(out, "A\\B_Z", make_norm_hooks(inst_env));
    assert(inst_env.alloc_calls == 1 && inst_env.manager_name == kInstanceResourceName);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "a\\b_z") == 0);

    NormEnv model_env{};
    model_env.storage.case_flag = 1u;
    model_env.storage.slash_flag = 1u;
    model_env.storage.slash = '/';
    model_env.slot = &model_env.storage;
    normalize_model_resource_name(out, "Car\\Wheel", make_norm_hooks(model_env));
    assert(model_env.alloc_calls == 0);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "Car/Wheel") == 0);

    // Lazy creation uses kModelResourceName.
    model_env.slot = nullptr;
    normalize_model_resource_name(out, "Car\\Wheel", make_norm_hooks(model_env));
    assert(model_env.alloc_calls == 1 && model_env.manager_name == kModelResourceName);
    assert(std::strcmp(reinterpret_cast<const char*>(out.buffer), "car\\wheel") == 0);

    // 3. construct_model_resource_name_handle (0x418460) &
    //    construct_animation_resource_name_handle (0x418790).
    struct HandleEnv {
        ResourceManagerSingleton singleton{};
        std::int16_t handle_to_slot[4]{1, 0, -1, -1};
        PoolRecord records[2]{{10, 2u}, {20, 5u}};
        std::string last_find;
        std::string last_insert;
        std::int32_t find_result = -1;
        std::int32_t insert_result = 1;
        int find_calls = 0;
        int insert_calls = 0;
        int delete_calls = 0;
        void* deleted_ptr = nullptr;
        char heap_buf[32]{};
        bool use_heap = false;
        bool throw_on_find = false;
    } henv{};
    henv.singleton.pool.handle_to_slot = {henv.handle_to_slot, henv.handle_to_slot + 4,
                                          henv.handle_to_slot + 4};
    henv.singleton.pool.records = {henv.records, henv.records + 2, henv.records + 2};

    ResourceNameHandleConstructHooks hhooks{
        [](InlineNarrowText& dst, const char* src, void* user_data) -> InlineNarrowText* {
            auto* e = static_cast<HandleEnv*>(user_data);
            if (e->use_heap) {
                std::size_t n = std::strlen(src);
                std::memcpy(e->heap_buf, src, n + 1u);
                char* ptr = e->heap_buf;
                std::memcpy(dst.buffer, &ptr, sizeof(ptr));
                dst.length = static_cast<std::uint32_t>(n);
                dst.capacity = 31u;
            } else {
                std::size_t n = std::strlen(src);
                std::memcpy(dst.buffer, src, n + 1u);
                dst.length = static_cast<std::uint32_t>(n);
                dst.capacity = 15u;
            }
            return &dst;
        },
        [](const char* name, void* user_data) -> std::int32_t {
            auto* e = static_cast<HandleEnv*>(user_data);
            ++e->find_calls;
            e->last_find = name;
            if (e->throw_on_find) {
                throw 42;
            }
            return e->find_result;
        },
        [](const char* name, void* user_data) -> std::int32_t {
            auto* e = static_cast<HandleEnv*>(user_data);
            ++e->insert_calls;
            e->last_insert = name;
            return e->insert_result;
        },
        [](void* user_data) -> ResourceManagerSingleton* {
            return &static_cast<HandleEnv*>(user_data)->singleton;
        },
        [](void* block, void* user_data) {
            auto* e = static_cast<HandleEnv*>(user_data);
            ++e->delete_calls;
            e->deleted_ptr = block;
        },
        {},
        &henv,
    };

    // Null & empty inputs set handle = -1 without invoking hooks.
    std::int32_t h = 99;
    assert(construct_model_resource_name_handle(h, nullptr, hhooks) == &h && h == -1);
    assert(construct_animation_resource_name_handle(h, "", hhooks) == &h && h == -1);
    assert(henv.find_calls == 0 && henv.insert_calls == 0 && henv.delete_calls == 0);

    // Existing handle hit skips insert and increments dense slot 1 refcount (5 -> 6).
    henv.find_result = 0;
    assert(construct_model_resource_name_handle(h, "car.mdl", hhooks) == &h && h == 0);
    assert(henv.find_calls == 1 && henv.insert_calls == 0 && henv.delete_calls == 0);
    assert(henv.last_find == "car.mdl" && henv.records[1].references == 6u);

    // Miss triggers insert, increments dense slot 0 refcount (2 -> 3), frees heap buffer.
    henv.find_result = -1;
    henv.insert_result = 1;
    henv.use_heap = true;
    assert(construct_animation_resource_name_handle(h, "very_long_animation_clip", hhooks) == &h);
    assert(h == 1 && henv.find_calls == 2 && henv.insert_calls == 1);
    assert(henv.last_insert == "very_long_animation_clip");
    assert(henv.records[0].references == 3u);
    assert(henv.delete_calls == 1 && henv.deleted_ptr == henv.heap_buf);

    // Exception unwind frees heap buffer.
    henv.throw_on_find = true;
    bool caught = false;
    try {
        construct_model_resource_name_handle(h, "throw_model_name_long_string", hhooks);
    } catch (int code) {
        caught = (code == 42);
    }
    assert(caught && henv.delete_calls == 2 && henv.deleted_ptr == henv.heap_buf);
}

void test_resize_pool_record_vector() {
    struct ResizeEnv {
        PoolRecord storage[8]{};
        std::vector<std::int32_t> released;
        std::vector<std::uint32_t> spare_requests;
        std::vector<void*> deleted;
        bool throw_on_fill = false;
    } env{};
    for (int i = 0; i < 8; ++i) {
        env.storage[i] = PoolRecord{100 + i, static_cast<std::uint32_t>(i + 1)};
    }
    PoolRecordVector vec{env.storage, env.storage + 4, env.storage + 8};
    PoolRecordVectorResizeHooks hooks{
        [](PoolRecord& rec, void* user_data) {
            auto* e = static_cast<ResizeEnv*>(user_data);
            e->released.push_back(rec.name_offset);
            rec.name_offset = 0;
        },
        [](PoolRecordVector&, std::uint32_t count, void* user_data) {
            static_cast<ResizeEnv*>(user_data)->spare_requests.push_back(count);
        },
        [](PoolRecord* first, std::uint32_t count, void* user_data) {
            auto* e = static_cast<ResizeEnv*>(user_data);
            if (e->throw_on_fill) {
                throw 99;
            }
            for (std::uint32_t i = 0u; i < count; ++i) {
                first[i] = PoolRecord{0, 0u};
            }
        },
        [](void* block, void* user_data) {
            static_cast<ResizeEnv*>(user_data)->deleted.push_back(block);
        },
        &env,
    };

    // Equal size: no-op.
    resize_pool_record_vector(vec, 4u, hooks);
    assert(vec.end == env.storage + 4 && env.released.empty() && env.spare_requests.empty());

    // Shrink 4 -> 2 releases indices 2 and 3 in forward order.
    resize_pool_record_vector(vec, 2u, hooks);
    assert(vec.end == env.storage + 2);
    assert(env.released.size() == 2 && env.released[0] == 102 && env.released[1] == 103);

    // Grow 2 -> 5 requests 3 spare, zero-fills [2..5), advances end to 5.
    resize_pool_record_vector(vec, 5u, hooks);
    assert(vec.end == env.storage + 5);
    assert(env.spare_requests.size() == 1 && env.spare_requests[0] == 3u);
    assert(env.storage[2].name_offset == 0 && env.storage[2].references == 0u);
    assert(env.storage[4].name_offset == 0 && env.storage[4].references == 0u);

    // Exception during fill unwinds via dispose_record_vector (0x4178f0) and rethrows.
    env.released.clear();
    env.throw_on_fill = true;
    bool caught = false;
    try {
        resize_pool_record_vector(vec, 7u, hooks);
    } catch (int code) {
        caught = (code == 99);
    }
    assert(caught);
    assert(env.released.size() == 5 && env.released[0] == 100 && env.released[1] == 101);
    assert(env.deleted.size() == 1 && env.deleted[0] == env.storage);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
}

void test_resource_object_auxiliary_and_record_lifecycle() {
    // 1. construct_resource_object (0x423b70) with construct_virtual_base = 1.
    ResourceObject obj{};
    obj.base.field_04 = 0xccccccccu;
    obj.base.field_08 = 0xccccccccu;
    obj.base.field_10 = 0xccccccccu;
    obj.base.active = 0xccu;
    obj.field_18 = 0xccccccccu;
    obj.field_1c = 0xccccccccu;
    obj.field_20 = 0xccccccccu;
    obj.field_24 = 0x12345678;
    obj.field_58 = 0xccccccccu;
    obj.field_5c = 0xccccccccu;
    obj.scale = Vec3{9.0f, 8.0f, 7.0f};
    obj.field_6c = 0xccccccccu;
    obj.field_70 = 0xccccccccu;
    obj.field_74 = 0xccccccccu;
    obj.field_78 = 0xccccccccu;
    obj.field_7c = 9.0f;
    obj.field_80 = 0x12345678;
    obj.field_84 = 0xccccccccu;
    obj.byte_88 = 0x11u;
    obj.flags_89 = 0x82u; // bit 7 preserved, bit 1 cleared, 0x3d set -> 0xbd
    obj.virtual_base.vtable_address = 0xccccccccu;
    obj.virtual_base.ref_count = 0xccccccccu;
    std::uint32_t bitmap_words[4]{};
    const std::uint32_t base_addr =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&obj.base));
    ResourceBitmap bitmap{base_addr - 64u, bitmap_words, 128u};
    int matrix_hook_calls = 0;
    ResourceObjectConstructHooks ohooks{
        nullptr,
        [](Matrix3x4& m, void* user_data) -> Matrix3x4* {
            ++(*static_cast<int*>(user_data));
            m.values[0] = 99.0f; // Must be overwritten by explicit post-call identity stores.
            return &m;
        },
        bitmap,
        &matrix_hook_calls,
    };

    assert(construct_resource_object(obj, 1u, ohooks) == &obj);
    assert(matrix_hook_calls == 1);
    assert(obj.vbtable_va == kResourceObjectVbtableVa);
    assert(obj.virtual_base.vtable_address == kResourceObjectVirtualVtable);
    assert(obj.virtual_base.ref_count == 0u);
    assert(obj.base.field_04 == 1u && obj.base.field_08 == 0x12u && obj.base.active == 1u);
    assert(obj.base.next == nullptr && obj.base.field_10 == 0u);
    assert(obj.field_18 == 0u && obj.field_1c == 0u && obj.field_20 == 0u && obj.field_24 == -1);
    assert(obj.matrix.values[0] == 1.0f && obj.matrix.values[1] == 0.0f &&
           obj.matrix.values[4] == 1.0f && obj.matrix.values[8] == 1.0f &&
           obj.matrix.values[11] == 0.0f);
    assert(obj.scale.x == 1.0f && obj.scale.y == 1.0f && obj.scale.z == 1.0f);
    assert(obj.field_58 == 0u && obj.field_5c == 0u && obj.field_6c == 0u && obj.field_70 == 0u);
    assert(obj.field_74 == 0u && obj.field_78 == 0u && obj.field_7c == 1.0f);
    assert(obj.field_80 == -1 && obj.field_84 == 0u);
    assert(obj.byte_88 == 0xffu && obj.flags_89 == 0xbdu);
    assert((bitmap_words[0] & (3u << 4)) == (3u << 4)); // even+odd bits for offset 64 -> bit 4,5

    // construct_virtual_base = 0 preserves caller's derived virtual base ref_count & vbtable.
    struct DerivedResourceObject {
        ResourceObject inner{};
        VirtualRefBase derived_base{0x11111111u, 7u};
    } derived{};
    const std::ptrdiff_t derived_vbtable[2] = {
        0,
        static_cast<std::ptrdiff_t>(offsetof(DerivedResourceObject, derived_base) -
                                    offsetof(DerivedResourceObject, inner)),
    };
    derived.inner.base.vbtable = derived_vbtable;
    derived.inner.vbtable_va = 0xdeadbeefu;
    derived.inner.flags_89 = 0x40u;
    assert(construct_resource_object(derived.inner, 0u) == &derived.inner);
    assert(derived.inner.vbtable_va == 0xdeadbeefu);
    assert(derived.inner.base.vbtable == derived_vbtable);
    assert(derived.derived_base.vtable_address == kResourceObjectVirtualVtable);
    assert(derived.derived_base.ref_count == 7u);
    assert(derived.inner.flags_89 == 0x7du);

    // 2. construct_resource_auxiliary (0x43f0e0).
    ResourceAuxiliary aux{};
    aux.field_04 = 0xddddddddu;
    aux.field_08 = 0xddddddddu;
    aux.field_0c = 0xddddddddu;
    aux.field_10 = 0xddddddddu;
    aux.byte_14 = 0xddu;
    aux.virtual_base.vtable_address = 0xddddddddu;
    aux.virtual_base.ref_count = 0xddddddddu;
    assert(construct_resource_auxiliary(aux, 1u) == &aux);
    assert(aux.vbtable_va == kResourceAuxiliaryVbtableVa);
    assert(aux.virtual_base.vtable_address == kResourceAuxiliaryVirtualVtable);
    assert(aux.virtual_base.ref_count == 0u);
    assert(aux.field_04 == 0u && aux.field_08 == 0u && aux.field_0c == 0u &&
           aux.field_10 == 0u && aux.byte_14 == 0u);

    // 3. initialize_resource_record (0x442690).
    ResourceRecord rec{};
    rec.field_04 = 0xeeeeeeeeu;
    rec.field_08 = 0x11111111;
    rec.field_0c = 0xeeeeeeeeu;
    rec.field_10 = 0xeeeeeeeeu;
    rec.field_14 = 0xeeeeeeeeu;
    rec.field_18 = 0xeeeeeeeeu;
    rec.field_1c = 0xeeeeeeeeu;
    rec.field_20 = 0xeeeeeeeeu;
    rec.field_24 = 0xeeeeeeeeu;
    rec.field_28 = 0xeeeeu;
    rec.field_2a = 0xeeu;
    rec.virtual_base.vtable_address = 0xeeeeeeeeu;
    rec.virtual_base.ref_count = 0xeeeeeeeeu;
    assert(initialize_resource_record(rec, 1u) == &rec);
    assert(rec.vbtable_va == kResourceRecordVbtableVa);
    assert(rec.virtual_base.vtable_address == kResourceRecordVirtualVtable);
    assert(rec.virtual_base.ref_count == 0u);
    assert(rec.field_04 == 0u && rec.field_08 == -1 && rec.field_0c == 0u &&
           rec.field_10 == 0u && rec.field_14 == 0u && rec.field_18 == 0u &&
           rec.field_1c == 0u && rec.field_20 == 0u && rec.field_24 == 0u &&
           rec.field_28 == 0u && rec.field_2a == 0u);

    // 4. create_resource_record (0x4427e0).
    struct CreateEnv {
        ResourceRecord allocated{};
        std::uint32_t last_size = 0u;
        std::uint32_t last_align = 0u;
        bool fail_alloc = false;
    } cenv{};
    SlotRefObject* backing[4]{};
    ResourceRecordOwner owner{};
    owner.records = {backing, backing, backing + 4};
    ResourceRecordCreateHooks chooks{
        [](std::uint32_t size, std::uint32_t align, void* user_data) -> ResourceRecord* {
            auto* e = static_cast<CreateEnv*>(user_data);
            e->last_size = size;
            e->last_align = align;
            return e->fail_alloc ? nullptr : &e->allocated;
        },
        nullptr,
        nullptr,
        {},
        &cenv,
    };

    SlotRefObject* out_slot = nullptr;
    assert(create_resource_record(owner, &out_slot, chooks) == &out_slot);
    assert(cenv.last_size == kResourceRecordBytes && cenv.last_align == kResourceRecordBytes);
    assert(out_slot == &cenv.allocated.slot);
    assert(cenv.allocated.virtual_base.vtable_address == kResourceRecordVirtualVtable);
    assert(cenv.allocated.field_08 == -1);
    assert(cenv.allocated.virtual_base.ref_count == 2u); // 1 for out_slot + 1 for owner.records
    assert(owner.records.end == backing + 1 && backing[0] == &cenv.allocated.slot);

    // Allocation failure writes nullptr and still appends nullptr to owner.records.
    cenv.fail_alloc = true;
    assert(create_resource_record(owner, &out_slot, chooks) == &out_slot);
    assert(out_slot == nullptr);
    assert(owner.records.end == backing + 2 && backing[1] == nullptr);
}

void test_resource_singleton_getters() {
    struct SingletonCase {
        ResourceManagerSingleton* (*getter)(const ResourceManagerSingletonHooks&);
        const char* expected_default_name;
        const char* override_name;
        std::uint8_t expected_case_flag;
        std::uint8_t expected_slash_flag;
        std::uint8_t expected_slash;
    };

    const SingletonCase cases[] = {
        {get_manager_resource_singleton_ec, "", "mgr_ec", 0u, 1u, static_cast<std::uint8_t>('\\')},
        {get_pool_resource_singleton_f4, "", "pool_f4", 0u, 1u, static_cast<std::uint8_t>('\\')},
        {get_resource_singleton_d8, "", "res_d8", 0u, 1u, static_cast<std::uint8_t>('\\')},
        {get_instance_resource_manager, kInstanceResourceName, nullptr, 0u, 1u,
         static_cast<std::uint8_t>('\\')},
        {get_resource_singleton_400, "", "res_400", 0u, 1u, static_cast<std::uint8_t>('\\')},
        {get_resource_singleton_e4, "", "res_e4", 0u, 1u, static_cast<std::uint8_t>('\\')},
        {get_model_resource_manager, kModelResourceName, nullptr, 0u, 1u,
         static_cast<std::uint8_t>('\\')},
        {get_animation_resource_manager, kAnimationResourceName, nullptr, 0u, 1u,
         static_cast<std::uint8_t>('\\')},
        {get_resource_singleton_d0, "", "res_d0", 1u, 0u, static_cast<std::uint8_t>('/')},
    };

    for (const SingletonCase& tc : cases) {
        struct Env {
            ResourceManagerSingleton storage{};
            int alloc_calls = 0;
            int ctor_calls = 0;
            bool fail_alloc = false;
            std::string captured_name;
            std::uint8_t seen_initial_case = 0xffu;
            std::uint8_t seen_initial_slash_flag = 0xffu;
            std::uint8_t seen_initial_slash = 0xffu;
            std::uint8_t seen_post_case_during_ctor = 0xffu;
        } env{};

        // Null singleton_slot returns nullptr without invoking callbacks.
        ResourceManagerSingletonHooks null_slot_hooks{};
        assert(tc.getter(null_slot_hooks) == nullptr);

        ResourceManagerSingleton* slot = nullptr;
        ResourceManagerSingletonHooks hooks{
            &slot,
            [](std::size_t bytes, void* user_data) -> ResourceManagerSingleton* {
                assert(bytes == sizeof(ResourceManagerSingleton));
                auto* e = static_cast<Env*>(user_data);
                ++e->alloc_calls;
                if (e->fail_alloc) {
                    return nullptr;
                }
                e->storage = ResourceManagerSingleton{};
                e->storage.initial_case_flag = 0xaau;
                e->storage.initial_slash_flag = 0xaau;
                e->storage.initial_slash = 0xaau;
                e->storage.case_flag = 0xaau;
                e->storage.slash_flag = 0xaau;
                e->storage.slash = 0xaau;
                return &e->storage;
            },
            [](ResourceManager& pool, const char* name, void* user_data) {
                auto* e = static_cast<Env*>(user_data);
                ++e->ctor_calls;
                e->captured_name = name != nullptr ? name : "<null>";
                e->seen_initial_case = e->storage.initial_case_flag;
                e->seen_initial_slash_flag = e->storage.initial_slash_flag;
                e->seen_initial_slash = e->storage.initial_slash;
                e->seen_post_case_during_ctor = e->storage.case_flag;
                construct_resource_manager(pool, "ok");
            },
            nullptr,
            &env,
            tc.override_name,
        };

        // Allocation failure publishes nullptr and skips constructor.
        env.fail_alloc = true;
        assert(tc.getter(hooks) == nullptr);
        assert(slot == nullptr && env.alloc_calls == 1 && env.ctor_calls == 0);

        // Lazy creation writes leading flags before ctor and trailing flags after ctor.
        env.fail_alloc = false;
        ResourceManagerSingleton* const created = tc.getter(hooks);
        assert(created == &env.storage && slot == &env.storage);
        assert(env.alloc_calls == 2 && env.ctor_calls == 1);
        const char* const expected_name =
            tc.override_name != nullptr ? tc.override_name : tc.expected_default_name;
        assert(env.captured_name == expected_name);
        assert(env.seen_initial_case == tc.expected_case_flag);
        assert(env.seen_initial_slash_flag == tc.expected_slash_flag);
        assert(env.seen_initial_slash == tc.expected_slash);
        assert(env.seen_post_case_during_ctor == 0xaau);
        assert(created->case_flag == tc.expected_case_flag);
        assert(created->slash_flag == tc.expected_slash_flag);
        assert(created->slash == tc.expected_slash);

        // Cached hit returns immediately.
        assert(tc.getter(hooks) == &env.storage);
        assert(env.alloc_calls == 2 && env.ctor_calls == 1);

        // Default name check when metadata_name is nullptr (including default ctor path).
        if (tc.override_name != nullptr) {
            ResourceManagerSingleton* slot2 = nullptr;
            Env env2{};
            ResourceManagerSingletonHooks default_hooks{
                &slot2,
                [](std::size_t bytes, void* user_data) -> ResourceManagerSingleton* {
                    assert(bytes == sizeof(ResourceManagerSingleton));
                    return &static_cast<Env*>(user_data)->storage;
                },
                nullptr,
                nullptr,
                &env2,
                nullptr,
            };
            ResourceManagerSingleton* const created2 = tc.getter(default_hooks);
            assert(created2 == &env2.storage && slot2 == &env2.storage);
            assert(created2->pool.name.length == 0u);
            assert(created2->case_flag == tc.expected_case_flag);
            assert(created2->slash_flag == tc.expected_slash_flag);
            assert(created2->slash == tc.expected_slash);
        }
    }
}

void test_remove_resource_handle() {
    // 1. Removing a non-tail handle compacts tail into the hole and recycles the handle.
    struct RemoveEnv {
        std::vector<std::uint8_t> arena_storage;
        std::uint8_t* arena = nullptr;
        std::vector<std::int32_t> released_offsets;
        std::vector<std::string> allocated_texts;
        std::vector<std::int16_t> recycled_handles;
        int alloc_arena_calls = 0;
        int bounds_failures = 0;
        bool throw_on_tail_alloc = false;
    } env{};

    env.arena_storage.assign(kPoolArenaSize, 0u);
    env.arena = env.arena_storage.data();
    // Arena layout: text is stored at arena + 4 + name_offset.
    std::strcpy(reinterpret_cast<char*>(env.arena + 4u + 0u), "");
    std::strcpy(reinterpret_cast<char*>(env.arena + 4u + 16u), "alpha");
    std::strcpy(reinterpret_cast<char*>(env.arena + 4u + 32u), "beta");
    std::strcpy(reinterpret_cast<char*>(env.arena + 4u + 48u), "gamma");

    std::int16_t handle_to_slot_buf[4] = {0, 1, 2, -1};
    std::int16_t slot_to_handle_buf[4] = {0, 1, 2, -1};
    std::int16_t free_handles_buf[4] = {0, 0, 0, 0};
    PoolRecord records_buf[3] = {
        PoolRecord{16, 2u},
        PoolRecord{32, 5u},
        PoolRecord{48, 9u},
    };

    ResourceManager mgr{};
    mgr.handle_to_slot = Int16Vector{handle_to_slot_buf, handle_to_slot_buf + 4, handle_to_slot_buf + 4};
    mgr.slot_to_handle = Int16Vector{slot_to_handle_buf, slot_to_handle_buf + 4, slot_to_handle_buf + 4};
    mgr.free_handles = Int16Vector{free_handles_buf, free_handles_buf, free_handles_buf + 4};
    mgr.records = PoolRecordVector{records_buf, records_buf + 3, records_buf + 3};
    mgr.live_records = 3u;

    ResourceHandleRemoveHooks hooks{
        &env.arena,
        [](std::size_t bytes, void* user_data) -> void* {
            assert(bytes == kPoolArenaSize);
            auto* e = static_cast<RemoveEnv*>(user_data);
            ++e->alloc_arena_calls;
            e->arena_storage.assign(bytes, 0x55u);
            return e->arena_storage.data();
        },
        nullptr,
        [](PoolRecord& slot, void* user_data) {
            auto* e = static_cast<RemoveEnv*>(user_data);
            e->released_offsets.push_back(slot.name_offset);
            slot.name_offset = 0;
        },
        [](PoolRecord& slot, const char* text, void* user_data) {
            auto* e = static_cast<RemoveEnv*>(user_data);
            if (e->throw_on_tail_alloc) {
                throw 42;
            }
            e->allocated_texts.push_back(text != nullptr ? text : "<null>");
            if (text != nullptr && std::strcmp(text, "gamma") == 0) {
                slot.name_offset = 64;
            } else {
                slot.name_offset = 0;
            }
        },
        [](Int16Vector& vec, std::int16_t handle, void* user_data) {
            auto* e = static_cast<RemoveEnv*>(user_data);
            e->recycled_handles.push_back(handle);
            *vec.end++ = handle;
        },
        [](void* user_data) { ++static_cast<RemoveEnv*>(user_data)->bounds_failures; },
        &env,
    };

    // Remove handle 0 (dense index 0); tail is dense index 2 (handle 2, "gamma", refs=9).
    remove_resource_handle(mgr, 0, hooks);
    assert(env.bounds_failures == 0);
    assert(env.alloc_arena_calls == 0);
    assert(mgr.live_records == 2u);
    assert(records_buf[0].name_offset == 64 && records_buf[0].references == 9u);
    assert(records_buf[2].name_offset == 0 && records_buf[2].references == 0u);
    assert(handle_to_slot_buf[2] == 0);
    assert(slot_to_handle_buf[0] == 2);
    // Released: hole(16), tail(48), local empty_record(0).
    assert(env.released_offsets.size() == 3u);
    assert(env.released_offsets[0] == 16 && env.released_offsets[1] == 48 &&
           env.released_offsets[2] == 0);
    // Allocated: hole <- "gamma", tail <- "".
    assert(env.allocated_texts.size() == 2u);
    assert(env.allocated_texts[0] == "gamma" && env.allocated_texts[1] == "");
    assert(env.recycled_handles.size() == 1u && env.recycled_handles[0] == 0);
    assert(mgr.free_handles.end == free_handles_buf + 1 && free_handles_buf[0] == 0);

    // 2. Removing the tail handle lazily allocates the 0x20000 arena if null and uses default free_handles push.
    env.arena = nullptr;
    env.released_offsets.clear();
    env.allocated_texts.clear();
    env.recycled_handles.clear();
    hooks.append_free_handle = nullptr;
    records_buf[1].name_offset = 0; // Zero offset skips release_slot on tail.
    remove_resource_handle(mgr, 1, hooks);
    assert(env.bounds_failures == 0);
    assert(env.alloc_arena_calls == 1);
    assert(env.arena != nullptr);
    std::uint32_t h0 = 0u, h8 = 0u;
    std::memcpy(&h0, env.arena, sizeof(h0));
    std::memcpy(&h8, env.arena + 8u, sizeof(h8));
    assert(h0 == kPoolArenaInitialHeader0 && h8 == kPoolArenaInitialHeader8);
    assert(mgr.live_records == 1u);
    assert(records_buf[1].references == 0u);
    // Only local empty_record release occurred since tail name_offset was 0.
    assert(env.released_offsets.size() == 1u && env.released_offsets[0] == 0);
    assert(env.allocated_texts.size() == 1u && env.allocated_texts[0] == "");
    assert(mgr.free_handles.end == free_handles_buf + 2 && free_handles_buf[1] == 1);

    // 3. Out-of-bounds handle calls bounds_failure without mutating live_records.
    remove_resource_handle(mgr, 99, hooks);
    assert(env.bounds_failures == 1 && mgr.live_records == 1u);
    remove_resource_handle(mgr, -1, hooks);
    assert(env.bounds_failures == 2 && mgr.live_records == 1u);

    // 4. Exception unwind during tail reset still releases local empty_record (SEH state 0).
    env.released_offsets.clear();
    env.throw_on_tail_alloc = true;
    bool caught = false;
    try {
        remove_resource_handle(mgr, 2, hooks);
    } catch (int code) {
        caught = (code == 42);
    }
    assert(caught);
    assert(env.released_offsets.size() == 2u); // tail(64) + unwound empty_record(0)
    assert(env.released_offsets[0] == 64 && env.released_offsets[1] == 0);
}

void test_pointer_slot_release_and_zero_construct() {
    // 1. zero_construct_pointer_slot (0x4223a0).
    assert(zero_construct_pointer_slot(nullptr) == nullptr);

    SlotRefObject dummy{};
    SlotRefObject* slot = &dummy;
    assert(zero_construct_pointer_slot(&slot) == &slot);
    assert(slot == nullptr);

    // 2. release_pointer_slot (0x41f480).
    struct Node {
        SlotRefObject slot{};
        VirtualRefBase base{};
    } node{};
    static const std::ptrdiff_t kNodeVbtable[2] = {
        0, static_cast<std::ptrdiff_t>(offsetof(Node, base) - offsetof(Node, slot))};
    node.slot.vbtable = kNodeVbtable;
    node.base.vtable_address = 0x00a00001u;
    node.base.ref_count = 2u;

    struct DestroyEnv {
        int calls = 0;
        VirtualRefBase* last_base = nullptr;
        std::uint32_t last_flags = 0u;
    } denv{};
    SlotRefHooks hooks{
        nullptr,
        [](VirtualRefBase* base, std::uint32_t flags, void* user_data) {
            auto* e = static_cast<DestroyEnv*>(user_data);
            ++e->calls;
            e->last_base = base;
            e->last_flags = flags;
        },
        &denv,
    };

    // Null slot pointer and null slot contents are safe no-ops.
    release_pointer_slot(nullptr, hooks);
    SlotRefObject* empty_slot = nullptr;
    release_pointer_slot(&empty_slot, hooks);
    assert(denv.calls == 0);

    // First release decrements 2 -> 1 without destroying and preserves *ptr_slot.
    SlotRefObject* ptr_slot = &node.slot;
    release_pointer_slot(&ptr_slot, hooks);
    assert(ptr_slot == &node.slot);
    assert(node.base.ref_count == 1u);
    assert(denv.calls == 0);

    // Second release decrements 1 -> 0, invokes destroy(base, 1), and preserves *ptr_slot.
    release_pointer_slot(&ptr_slot, hooks);
    assert(ptr_slot == &node.slot);
    assert(node.base.ref_count == 0u);
    assert(denv.calls == 1 && denv.last_base == &node.base && denv.last_flags == 1u);
}

void test_resource_pointer_vector_ensure_spare_and_zero_range() {
    // 1. zero_initialize_pointer_slot_range (VA 0x458100).
    SlotRefObject sentinel{};
    SlotRefObject* slots[5] = {&sentinel, &sentinel, &sentinel, &sentinel, &sentinel};

    zero_initialize_pointer_slot_range(nullptr, 3u);
    zero_initialize_pointer_slot_range(slots, 0u);
    assert(slots[0] == &sentinel && slots[4] == &sentinel);

    zero_initialize_pointer_slot_range(slots + 1, 3u);
    assert(slots[0] == &sentinel);
    assert(slots[1] == nullptr && slots[2] == nullptr && slots[3] == nullptr);
    assert(slots[4] == &sentinel);

    // 2. ensure_resource_pointer_vector_spare (VA 0x43ef50).
    struct SpareEnv {
        int reallocate_calls = 0;
        std::uint32_t last_capacity = 0u;
        int length_error_calls = 0;
        std::string last_error;
        bool throw_on_length_error = false;
    } env{};

    SlotRefVectorHooks hooks{};
    hooks.reallocate = [](SlotRefVector&, std::uint32_t new_capacity, void* ud) {
        auto* e = static_cast<SpareEnv*>(ud);
        ++e->reallocate_calls;
        e->last_capacity = new_capacity;
    };
    hooks.length_error = [](const char* message, void* ud) {
        auto* e = static_cast<SpareEnv*>(ud);
        ++e->length_error_calls;
        e->last_error = message != nullptr ? message : "";
        if (e->throw_on_length_error) {
            throw 1;
        }
    };
    hooks.user_data = &env;

    SlotRefObject* backing[8]{};
    // Sufficient spare (capacity 8, size 3, spare 5 >= 5) -> early return.
    SlotRefVector vec{backing, backing + 3, backing + 8};
    ensure_resource_pointer_vector_spare(vec, 5u, hooks);
    assert(env.reallocate_calls == 0 && env.length_error_calls == 0);

    // 1.5x growth wins (capacity 4, size 3, count 2 -> required 5, 1.5x = 6).
    vec = SlotRefVector{backing, backing + 3, backing + 4};
    ensure_resource_pointer_vector_spare(vec, 2u, hooks);
    assert(env.reallocate_calls == 1 && env.last_capacity == 6u && env.length_error_calls == 0);

    // Required wins over 1.5x (capacity 4, size 3, count 10 -> required 13 > 6).
    ensure_resource_pointer_vector_spare(vec, 10u, hooks);
    assert(env.reallocate_calls == 2 && env.last_capacity == 13u && env.length_error_calls == 0);

    // Overflow against kMaxSlotRefs (0x3fffffff - 3 < 0x3fffffff) triggers length_error.
    env.throw_on_length_error = true;
    bool caught = false;
    try {
        ensure_resource_pointer_vector_spare(vec, kMaxSlotRefs, hooks);
    } catch (int) {
        caught = true;
    }
    assert(caught);
    assert(env.length_error_calls == 1 && env.last_error == kVectorTooLongMessage);
    assert(env.reallocate_calls == 2);
}

void test_initialize_resource_core() {
    auto approx = [](float a, float b, float eps = 1e-4f) {
        return std::fabs(a - b) <= eps;
    };

    struct CoreEnv {
        std::vector<ResourceCoreModel*> allocated_models;
        std::vector<ResourceCoreTagObject*> allocated_tags;
        std::vector<ResourceCoreAnimator*> allocated_animators;
        std::vector<ResourceRecord*> allocated_records;
        std::vector<SlotRefObject*> record_slots;
        std::vector<VirtualRefBase*> destroyed_bases;
        std::vector<std::string> model_names_requested;
        std::vector<std::string> anim_names_requested;
        std::vector<std::string> events;
        std::vector<std::pair<ResourceCoreModel*, std::int32_t>> bound_handles;
        ResourceCoreView* attached_view = nullptr;
        ResourceCoreModel* attached_model = nullptr;

        ResourceManagerSingleton model_mgr{};
        std::int16_t model_h2s[4] = {0, 1, 2, 3};
        PoolRecord model_recs[4] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
        std::int32_t next_model_handle = 0;

        ResourceManagerSingleton anim_mgr{};
        std::int16_t anim_h2s[4] = {0, 1, 2, 3};
        PoolRecord anim_recs[4] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
        std::int32_t next_anim_handle = 0;

        bool bounds_result = true;
        Vec3 bounds_extents{6.0f, 8.0f, 0.0f}; // length = 10 -> radius = 5
        Vec3 bounds_center{1.0f, 2.0f, 3.0f};

        CoreEnv() {
            model_mgr.pool.handle_to_slot = {model_h2s, model_h2s + 4, model_h2s + 4};
            model_mgr.pool.records = {model_recs, model_recs + 4, model_recs + 4};
            anim_mgr.pool.handle_to_slot = {anim_h2s, anim_h2s + 4, anim_h2s + 4};
            anim_mgr.pool.records = {anim_recs, anim_recs + 4, anim_recs + 4};
        }
        ~CoreEnv() {
            for (auto* p : allocated_models) delete p;
            for (auto* p : allocated_tags) delete p;
            for (auto* p : allocated_animators) delete p;
            for (auto* p : allocated_records) delete p;
        }
    };

    auto make_hooks = [](CoreEnv& env) {
        ResourceCoreInitializeHooks hooks{};
        hooks.allocate_model = [](std::uint32_t size, std::uint32_t align, void* ud) {
            assert(size == kResourceCoreModelBytes && align == kResourceCoreModelBytes);
            auto* e = static_cast<CoreEnv*>(ud);
            auto* m = new ResourceCoreModel{};
            e->allocated_models.push_back(m);
            return m;
        };
        hooks.destroy_virtual_base = [](VirtualRefBase* base, std::uint32_t flags, void* ud) {
            assert(flags == 1u);
            static_cast<CoreEnv*>(ud)->destroyed_bases.push_back(base);
        };
        hooks.construct_model_name_handle = [](std::int32_t& out, const char* name, void* ud) {
            auto* e = static_cast<CoreEnv*>(ud);
            e->model_names_requested.push_back(name != nullptr ? name : "<null>");
            out = e->next_model_handle++;
            ++e->model_recs[out].references;
            return &out;
        };
        hooks.construct_animation_name_handle = [](std::int32_t& out, const char* name, void* ud) {
            auto* e = static_cast<CoreEnv*>(ud);
            e->anim_names_requested.push_back(name != nullptr ? name : "<null>");
            out = e->next_anim_handle++;
            ++e->anim_recs[out].references;
            return &out;
        };
        hooks.set_model_handle = [](ResourceCoreModel* m, const std::int32_t* h, void* ud) {
            auto* e = static_cast<CoreEnv*>(ud);
            if (m != nullptr && h != nullptr) {
                m->object.field_24 = *h;
            }
            e->bound_handles.push_back({m, h != nullptr ? *h : -1});
        };
        hooks.get_model_manager = [](void* ud) {
            return &static_cast<CoreEnv*>(ud)->model_mgr;
        };
        hooks.get_animation_manager = [](void* ud) {
            return &static_cast<CoreEnv*>(ud)->anim_mgr;
        };
        hooks.remove_model_handle = [](ResourceManager&, std::int32_t h, void* ud) {
            static_cast<CoreEnv*>(ud)->events.push_back("rm_model:" + std::to_string(h));
        };
        hooks.remove_animation_handle = [](ResourceManager&, std::int32_t h, void* ud) {
            static_cast<CoreEnv*>(ud)->events.push_back("rm_anim:" + std::to_string(h));
        };
        hooks.allocate_tag_object = [](std::size_t bytes, void* ud) {
            assert(bytes == 4u);
            auto* e = static_cast<CoreEnv*>(ud);
            auto* t = new ResourceCoreTagObject{};
            e->allocated_tags.push_back(t);
            return t;
        };
        hooks.attach_view_model = [](ResourceCoreView* v, ResourceCoreModel* m, void* ud) {
            auto* e = static_cast<CoreEnv*>(ud);
            e->attached_view = v;
            e->attached_model = m;
        };
        hooks.allocate_animator = [](std::uint32_t size, std::uint32_t align, void* ud) {
            assert(size == kResourceCoreAnimatorBytes && align == kResourceCoreAnimatorBytes);
            auto* e = static_cast<CoreEnv*>(ud);
            auto* a = new ResourceCoreAnimator{};
            e->allocated_animators.push_back(a);
            return a;
        };
        hooks.record_create_hooks.allocate = [](std::uint32_t size, std::uint32_t align, void* ud) {
            assert(size == kResourceRecordBytes && align == kResourceRecordBytes);
            auto* e = static_cast<CoreEnv*>(ud);
            auto* r = new ResourceRecord{};
            e->allocated_records.push_back(r);
            return r;
        };
        hooks.record_create_hooks.append_hooks.ensure_spare = [](SlotRefVector& v, void* ud) {
            auto* e = static_cast<CoreEnv*>(ud);
            if (v.begin == nullptr) {
                e->record_slots.assign(4u, nullptr);
                v.begin = e->record_slots.data();
                v.end = v.begin;
                v.capacity_end = v.begin + e->record_slots.size();
            }
        };
        hooks.record_create_hooks.append_hooks.user_data = &env;
        hooks.record_create_hooks.user_data = &env;
        hooks.animation_index_hooks.get_singleton = [](void* ud) {
            return &static_cast<CoreEnv*>(ud)->anim_mgr;
        };
        hooks.animation_index_hooks.user_data = &env;
        hooks.query_bounds = [](const ResourceCoreModel*,
                                Vec3& out_ext,
                                Vec3& out_center,
                                std::uint32_t flag,
                                void* ud) {
            assert(flag == 1u);
            auto* e = static_cast<CoreEnv*>(ud);
            out_ext = e->bounds_extents;
            out_center = e->bounds_center;
            return e->bounds_result;
        };
        hooks.primary_model_name = "floor.eadb";
        hooks.default_model_name = "default_car.eadb";
        hooks.default_animation_name = "default_idle.anim";
        hooks.camera_offset = Vec3{0.0f, 0.0f, 2.0f};
        hooks.user_data = &env;
        return hooks;
    };

    // Case 1: Empty model_name_88 & animation_name_a0 -> defaults used, animator created,
    // old primary_model released, small bounds clamped to 1000.0f.
    {
        CoreEnv env{};
        ResourceCoreInitializeHooks hooks = make_hooks(env);

        ResourceCoreCamera cam{};
        ResourceCoreView view{&cam};
        ResourceCoreModel old_primary{};
        construct_resource_object(old_primary.object, 1u);
        old_primary.object.virtual_base.ref_count = 1u;

        ResourceCoreState state{};
        state.view_00 = &view;
        state.primary_model_04 = &old_primary;
        state.listener_128 = 0x009f9b98u;

        initialize_resource_core(state, hooks);

        // Old primary model was released and destroyed; new primary & subject models have ref_count 1.
        assert(old_primary.object.virtual_base.ref_count == 0u);
        assert(env.destroyed_bases.size() == 1u &&
               env.destroyed_bases[0] == &old_primary.object.virtual_base);
        assert(env.allocated_models.size() == 2u);
        assert(state.primary_model_04 == env.allocated_models[0]);
        assert(state.subject_model_08 == env.allocated_models[1]);
        assert(state.primary_model_04->object.virtual_base.ref_count == 1u);
        assert(state.subject_model_08->object.virtual_base.ref_count == 1u);

        // Model & animation names selected properly.
        assert(env.model_names_requested.size() == 2u);
        assert(env.model_names_requested[0] == "floor.eadb");
        assert(env.model_names_requested[1] == "default_car.eadb");
        assert(env.anim_names_requested.size() == 1u &&
               env.anim_names_requested[0] == "default_idle.anim");

        // Tag object attached with vtable 0x9f9bc8 and view notified.
        assert(state.subject_model_08->tag_18 != nullptr);
        assert(state.subject_model_08->tag_18->vtable_address == kResourceCoreTagObjectVtable);
        assert(env.attached_view == &view && env.attached_model == state.subject_model_08);

        // Animator & record created with balanced ref-counts and all flags set.
        assert(env.allocated_animators.size() == 1u);
        ResourceCoreAnimator* anim = env.allocated_animators[0];
        assert(anim->auxiliary.virtual_base.ref_count == 1u);
        assert(anim->listener_04 == &state.listener_128);
        assert(env.allocated_records.size() == 1u);
        ResourceRecord* rec = env.allocated_records[0];
        assert(rec->virtual_base.ref_count == 1u);
        assert(rec->field_08 == 0);
        assert(rec->field_0c == 0x3f800000u);
        assert(rec->field_28 == 0x0101u); // byte +0x28 = 1 and byte +0x29 = 1
        assert(rec->field_2a == 1u);

        // Primary model translation set to bounds_center; camera eye = center + radius(5) + offset(0,0,2) = (6, 7, 10).
        assert(approx(state.primary_model_04->object.matrix.values[9], 1.0f));
        assert(approx(state.primary_model_04->object.matrix.values[10], 2.0f));
        assert(approx(state.primary_model_04->object.matrix.values[11], 3.0f));
        assert(approx(cam.transform_44.values[9], 6.0f));
        assert(approx(cam.transform_44.values[10], 7.0f));
        assert(approx(cam.transform_44.values[11], 10.0f));
        assert(approx(cam.far_clip_0c, 1000.0f)); // clamped from ~18.6 to 1000.0f

        // Handle cleanup order: primary handle 0 removed immediately; anim handle 0 still retained
        // by rec (ref_count 2 -> 1), while subject model handle 1 drops 1 -> 0 and is removed.
        assert(env.anim_recs[0].references == 1u);
        assert(env.events.size() == 2u);
        assert(env.events[0] == "rm_model:0");
        assert(env.events[1] == "rm_model:1");
    }

    // Case 2: Non-empty heap model_name_88 AND empty animation_name_a0 -> skips animator creation!
    // Bounds query returns false -> fallback camera uses camera_offset, far_clip & primary_model translation untouched.
    {
        CoreEnv env{};
        env.bounds_result = false;
        ResourceCoreInitializeHooks hooks = make_hooks(env);
        hooks.camera_offset = Vec3{0.0f, 0.0f, 10.0f};

        ResourceCoreCamera cam{};
        cam.far_clip_0c = 777.0f;
        ResourceCoreView view{&cam};

        const char* heap_model_name = "custom_very_long_vehicle_model.eadb";
        ResourceCoreState state{};
        state.view_00 = &view;
        state.model_name_88.length = static_cast<std::uint32_t>(std::strlen(heap_model_name));
        state.model_name_88.capacity = 63u;
        std::memcpy(state.model_name_88.buffer, &heap_model_name, sizeof(heap_model_name));

        initialize_resource_core(state, hooks);

        assert(env.model_names_requested[1] == heap_model_name);
        assert(env.allocated_animators.empty());
        assert(state.subject_model_08->owner_5c.handle_5c == nullptr);
        assert(approx(cam.transform_44.values[9], 0.0f));
        assert(approx(cam.transform_44.values[10], 0.0f));
        assert(approx(cam.transform_44.values[11], 10.0f));
        // Forward dir = (0, 0, -10) -> normalized z-axis = (0, 0, -1).
        assert(approx(cam.transform_44.values[6], 0.0f));
        assert(approx(cam.transform_44.values[7], 0.0f));
        assert(approx(cam.transform_44.values[8], -1.0f));
        assert(approx(cam.far_clip_0c, 777.0f)); // untouched on bounds failure
        assert(approx(state.primary_model_04->object.matrix.values[9], 0.0f));

        // Reverse release order verified: anim handle 0 removed BEFORE subject model handle 1.
        assert(env.events.size() == 3u);
        assert(env.events[0] == "rm_model:0");
        assert(env.events[1] == "rm_anim:0");
        assert(env.events[2] == "rm_model:1");
    }

    // Case 3: Large bounds produce far_clip > 1000.0f without clamping, and non-empty inline
    // model_name_88 + non-empty inline animation_name_a0 both enter animator setup.
    {
        CoreEnv env{};
        env.bounds_result = true;
        env.bounds_extents = Vec3{2000.0f, 0.0f, 0.0f}; // radius = 1000
        env.bounds_center = Vec3{0.0f, 0.0f, 0.0f};
        ResourceCoreInitializeHooks hooks = make_hooks(env);
        hooks.camera_offset = Vec3{0.0f, 0.0f, 0.0f};

        ResourceCoreCamera cam{};
        ResourceCoreView view{&cam};
        ResourceCoreState state{};
        state.view_00 = &view;
        std::memcpy(state.model_name_88.buffer, "car.eadb", 9u);
        state.model_name_88.length = 8u;
        state.model_name_88.capacity = 15u;
        std::memcpy(state.animation_name_a0.buffer, "spin.anim", 10u);
        state.animation_name_a0.length = 9u;
        state.animation_name_a0.capacity = 15u;

        initialize_resource_core(state, hooks);

        assert(env.model_names_requested[1] == "car.eadb");
        assert(env.anim_names_requested[0] == "spin.anim");
        assert(env.allocated_animators.size() == 1u);
        // dist = sqrt(3)*1000, diag = sqrt(3)*1000 -> far_clip = 2*sqrt(3)*1000 ~= 3464.1016
        assert(approx(cam.far_clip_0c, 3464.1016f, 0.1f));
    }
}

void test_load_script_resource() {
    struct ScriptEnv {
        std::vector<std::string> exists_queries;
        std::string opened_path;
        std::uint32_t opened_mode = 0u;
        std::string primary_match;
        std::string fallback_match;
        ScriptFileHandle handle{};
        bool return_null_handle = false;
        bool is_open = true;
        std::vector<std::uint8_t> payload;
        std::uint32_t read_override = 0xffffffffu;
        bool fail_alloc = false;
        std::vector<std::uint8_t> allocated;
        int destroy_calls = 0;
        std::uint32_t destroy_flag = 0u;
    };

    auto make_hooks = [](ScriptEnv& env) {
        ScriptResourceLoadHooks hooks{};
        hooks.vfs_exists = [](const char* path, void* ud) {
            auto* e = static_cast<ScriptEnv*>(ud);
            const std::string s = path != nullptr ? path : "";
            e->exists_queries.push_back(s);
            return s == e->primary_match || s == e->fallback_match;
        };
        hooks.vfs_open = [](ScriptFileHandle** out, const char* path, std::uint32_t mode, void* ud) {
            auto* e = static_cast<ScriptEnv*>(ud);
            e->opened_path = path != nullptr ? path : "";
            e->opened_mode = mode;
            *out = e->return_null_handle ? nullptr : &e->handle;
        };
        hooks.file_is_open = [](ScriptFileHandle*, void* ud) {
            return static_cast<ScriptEnv*>(ud)->is_open;
        };
        hooks.file_size = [](ScriptFileHandle*, void* ud) {
            return static_cast<std::uint32_t>(static_cast<ScriptEnv*>(ud)->payload.size());
        };
        hooks.allocate_buffer = [](std::uint32_t byte_count, void* ud) -> std::uint8_t* {
            auto* e = static_cast<ScriptEnv*>(ud);
            if (e->fail_alloc) {
                return nullptr;
            }
            e->allocated.assign(byte_count, 0xccu);
            return e->allocated.data();
        };
        hooks.file_read = [](ScriptFileHandle*,
                             std::uint8_t* dst,
                             std::uint32_t count,
                             void* ud) -> std::uint32_t {
            auto* e = static_cast<ScriptEnv*>(ud);
            const std::uint32_t actual =
                e->read_override != 0xffffffffu ? e->read_override : count;
            if (actual > 0u && !e->payload.empty()) {
                std::memcpy(dst, e->payload.data(), actual);
            }
            return actual;
        };
        hooks.file_destroy = [](ScriptFileHandle*, std::uint32_t flag, void* ud) {
            auto* e = static_cast<ScriptEnv*>(ud);
            ++e->destroy_calls;
            e->destroy_flag = flag;
        };
        hooks.user_data = &env;
        return hooks;
    };

    // 1. Primary path hit with compiled Lua bytecode (\x1bLua...): size NOT incremented.
    {
        ScriptEnv env{};
        env.primary_match = "scripts/menu.luac";
        env.handle.ref_count = 1u;
        env.payload = {0x1bu, 'L', 'u', 'a', 0x51u, 0x00u};
        ScriptResource res{};
        assert(load_script_resource(res, "menu", make_hooks(env)));
        assert(env.exists_queries.size() == 1u && env.exists_queries[0] == "scripts/menu.luac");
        assert(env.opened_path == "scripts/menu.luac" && env.opened_mode == 1u);
        assert(res.data == env.allocated.data() && res.size == 6u);
        assert(env.allocated.size() == 7u && env.allocated[6] == 0xccu); // not terminated
        assert(env.handle.ref_count == 0u && env.destroy_calls == 1 && env.destroy_flag == 1u);
    }

    // 2. Fallback path hit with plain Lua source text: NUL-terminated and size incremented by 1.
    {
        ScriptEnv env{};
        env.fallback_match = "mods/custom.luac";
        env.handle.ref_count = 2u; // stays alive (2 -> 1) without file_destroy
        const char* src = "return 1";
        env.payload.assign(src, src + std::strlen(src));
        ScriptResource res{};
        assert(load_script_resource(res, "mods/custom", make_hooks(env)));
        assert(env.exists_queries.size() == 2u);
        assert(env.exists_queries[0] == "scripts/mods/custom.luac");
        assert(env.exists_queries[1] == "mods/custom.luac");
        assert(res.size == 9u && res.data[8] == 0u);
        assert(std::memcmp(res.data, "return 1\0", 9u) == 0);
        assert(env.handle.ref_count == 1u && env.destroy_calls == 0);
    }

    // 3. Short 3-byte payload starting with \x1bLu: safely treated as non-bytecode & NUL-terminated.
    {
        ScriptEnv env{};
        env.primary_match = "scripts/short.luac";
        env.handle.ref_count = 1u;
        env.payload = {0x1bu, 'L', 'u'};
        ScriptResource res{};
        assert(load_script_resource(res, "short", make_hooks(env)));
        assert(res.size == 4u && res.data[3] == 0u);
    }

    // 4. Neither path exists: returns false without clobbering pre-existing resource fields.
    {
        ScriptEnv env{};
        std::uint8_t sentinel = 0x5au;
        ScriptResource res{&sentinel, 42u};
        assert(!load_script_resource(res, "missing", make_hooks(env)));
        assert(env.exists_queries.size() == 2u);
        assert(res.data == &sentinel && res.size == 42u);
    }

    // 5. Post-open failures zero resource.size and properly release non-null handle.
    {
        // Null handle
        ScriptEnv env{};
        env.primary_match = "scripts/a.luac";
        env.return_null_handle = true;
        ScriptResource res{nullptr, 99u};
        assert(!load_script_resource(res, "a", make_hooks(env)));
        assert(res.size == 0u && env.destroy_calls == 0);
    }
    {
        // Not open
        ScriptEnv env{};
        env.primary_match = "scripts/b.luac";
        env.handle.ref_count = 1u;
        env.is_open = false;
        ScriptResource res{nullptr, 99u};
        assert(!load_script_resource(res, "b", make_hooks(env)));
        assert(res.size == 0u && env.destroy_calls == 1);
    }
    {
        // Allocation failure
        ScriptEnv env{};
        env.primary_match = "scripts/c.luac";
        env.handle.ref_count = 1u;
        env.payload = {'a', 'b'};
        env.fail_alloc = true;
        ScriptResource res{nullptr, 99u};
        assert(!load_script_resource(res, "c", make_hooks(env)));
        assert(res.data == nullptr && res.size == 0u && env.destroy_calls == 1);
    }
    {
        // Short read preserves buffer pointer, clears size to 0, releases handle
        ScriptEnv env{};
        env.primary_match = "scripts/d.luac";
        env.handle.ref_count = 1u;
        env.payload = {'a', 'b', 'c', 'd'};
        env.read_override = 2u;
        ScriptResource res{};
        assert(!load_script_resource(res, "d", make_hooks(env)));
        assert(res.data == env.allocated.data() && res.size == 0u && env.destroy_calls == 1);
    }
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
    test_construct_record24();
    test_acquire_indexed_resource();
    test_insert_resource_manager_record();
    test_get_resource_name_handle_text();
    test_resource_base_and_flag_bitmap();
    test_assign_consume_owner_handle5c();
    test_insert_model_and_animation_name();
    test_append_reference_slot();
    test_find_and_lookup_resource_name();
    test_assign_resource_index();
    test_normalize_resource_name();
    test_cleanup_request_resources();
    test_request_record40_copy_and_vector();
    test_record20_cluster();
    test_owner_slot214_assign();
    test_node_chain_and_reference_slot_ops();
    test_manager_construct_and_texture_singleton();
    test_instance_and_model_name_ops_and_handles();
    test_resize_pool_record_vector();
    test_resource_object_auxiliary_and_record_lifecycle();
    test_resource_singleton_getters();
    test_remove_resource_handle();
    test_pointer_slot_release_and_zero_construct();
    test_resource_pointer_vector_ensure_spare_and_zero_range();
    test_initialize_resource_core();
    test_load_script_resource();
    std::printf("PASS: test-resource\n");
    return 0;
}
