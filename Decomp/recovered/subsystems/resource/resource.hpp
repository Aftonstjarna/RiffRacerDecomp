#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer resource instance
// destruction and pool vector lifecycle (VAs 0x453310, 0x4178f0, 0x4533a0, 0x41c4e0).
#include "../common/types.hpp"
#include <cstdint>
#include <vector>

namespace rr::recovered::resource {

inline constexpr std::uint32_t kPrimaryDestructorVtable = 0x009fa558u;
inline constexpr std::uint32_t kSecondaryDestructorVtable = 0x009fa50cu;
inline constexpr std::uint32_t kSecondaryBaseVtable = 0x00ba20bcu;
inline constexpr std::uint32_t kMaxPoolRecords = 0x1fffffffu;
inline constexpr const char* kVectorTooLongMessage = "vector<T> too long";

struct PoolRecord {
    std::int32_t name_offset = 0;
    std::uint32_t references = 0;
};
static_assert(sizeof(PoolRecord) == 8, "PoolRecord size mismatch");

struct IndexPool {
    std::vector<std::int16_t> handle_to_dense;
    std::vector<PoolRecord> records;
};

struct ResourceInstanceSecondary {
    std::uint32_t vtable_address = 0;
};

struct ResourceInstance {
    std::uint32_t primary_vtable_address = 0;
    std::int32_t slot = -1;
    std::uint32_t unknown_0c = 0;
    std::uint32_t unknown_10 = 0;
    ResourceInstanceSecondary secondary{};
    std::uint32_t* virtual_base_vtable_slot = nullptr;
};

using GetPoolFn = IndexPool* (*)(void* user_data);
using RemoveHandleFn = void (*)(IndexPool& pool, std::int32_t handle, void* user_data);
using DeleteObjectFn = void (*)(void* object, void* user_data);

struct ResourceHooks {
    GetPoolFn get_pool = nullptr;
    RemoveHandleFn remove_handle = nullptr;
    DeleteObjectFn delete_object = nullptr;
    void* user_data = nullptr;
};

struct PoolRecordVector {
    PoolRecord* begin = nullptr;
    PoolRecord* end = nullptr;
    PoolRecord* capacity_end = nullptr;
};

using ReleaseSlotFn = void (*)(PoolRecord& record, void* user_data);
using DeleteStorageFn = void (*)(void* block, void* user_data);

struct PoolVectorHooks {
    ReleaseSlotFn release_slot = nullptr;
    DeleteStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

using LengthErrorFn = void (*)(const char* message, void* user_data);
using ReallocateVectorFn =
    void (*)(VectorHeader32& header, std::uint32_t capacity, void* user_data);

struct VectorReserveHooks {
    LengthErrorFn length_error = nullptr;
    ReallocateVectorFn reallocate = nullptr;
    void* user_data = nullptr;
};

/// Non-deleting destructor body (original VA 0x4533a0): updates vtable
/// identities, decrements pooled handle reference count on nonnegative slot,
/// and invokes handle removal on zero count.
void destroy_instance(ResourceInstance& instance, const ResourceHooks& hooks);

/// Secondary-base scalar deleting destructor thunk (original VA 0x453310):
/// recovers enclosing ResourceInstance, runs destroy_instance, and calls
/// delete_object only when flags bit 0 is set.
ResourceInstance* scalar_deleting_destructor_thunk(ResourceInstanceSecondary* secondary,
                                                   std::uint32_t flags,
                                                   const ResourceHooks& hooks);

/// Disposes a PoolRecord vector (original VA 0x4178f0): releases each element
/// in [begin, end), deletes storage even when empty, and zeroes all three pointers.
void dispose_record_vector(PoolRecordVector& vector, const PoolVectorHooks& hooks);

/// Ensures spare capacity for 8-byte PoolRecord elements in a 32-bit vector
/// header (original VA 0x41c4e0) using exact SAR-by-3 wrapping arithmetic.
void ensure_spare_32(VectorHeader32& header,
                     std::uint32_t count,
                     const VectorReserveHooks& hooks);

} // namespace rr::recovered::resource
