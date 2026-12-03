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

} // namespace

int main() {
    test_destroy_and_thunk();
    test_dispose_record_vector();
    test_ensure_spare_32();
    std::printf("PASS: test-resource\n");
    return 0;
}
