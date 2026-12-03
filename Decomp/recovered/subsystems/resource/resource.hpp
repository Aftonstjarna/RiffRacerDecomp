#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer resource instance
// destruction, pool/reference vector lifecycle, reference acquisition/release,
// slot removal, and worker global record construction.
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rr::recovered::resource {

inline constexpr std::uint32_t kPrimaryDestructorVtable = 0x009fa558u;
inline constexpr std::uint32_t kSecondaryDestructorVtable = 0x009fa50cu;
inline constexpr std::uint32_t kSecondaryBaseVtable = 0x00ba20bcu;
inline constexpr std::uint32_t kMaxPoolRecords = 0x1fffffffu;
inline constexpr std::uint32_t kMaxSlotRefs = 0x3fffffffu;
inline constexpr const char* kVectorTooLongMessage = "vector<T> too long";
inline constexpr std::uint32_t kWorkerGlobalRecordFormatVa = 0x00999914u;
inline constexpr std::uint32_t kWorkerGlobalRecordArgVa = 0x00999fb4u;
inline constexpr std::uint32_t kWorkerFlagExternalNotify = 0x00001000u;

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

struct RefCountedResource {
    std::uint32_t vtable_address = 0; // +0x00
    std::uint32_t ref_count = 0;      // +0x04
};

struct ResourceTable {
    RefCountedResource** entries = nullptr; // +0x00
};

using DestroyRefCountedFn = void (*)(RefCountedResource* object,
                                     std::uint32_t flags,
                                     void* user_data);

struct RefCountHooks {
    DestroyRefCountedFn destroy = nullptr;
    void* user_data = nullptr;
};

struct VirtualRefBase {
    std::uint32_t vtable_address = 0; // +0x00
    std::uint32_t ref_count = 0;      // +0x04
};

struct VirtualBaseRefObject {
    std::uint32_t primary_vtable_address = 0; // +0x00
    const std::ptrdiff_t* vbtable = nullptr;  // +0x04 (vbtable[1] offsets from &vbtable to base)
};

using ResolveVirtualBaseFn = VirtualRefBase* (*)(VirtualBaseRefObject* object, void* user_data);
using DestroyVirtualBaseFn = void (*)(VirtualRefBase* base,
                                      std::uint32_t flags,
                                      void* user_data);

struct VirtualBaseRefHooks {
    ResolveVirtualBaseFn resolve_base = nullptr;
    DestroyVirtualBaseFn destroy = nullptr;
    void* user_data = nullptr;
};

struct SlotRefObject {
    const std::ptrdiff_t* vbtable = nullptr; // +0x00 (vbtable[1] offsets from object to base)
};

struct SlotRefVector {
    SlotRefObject** begin = nullptr;
    SlotRefObject** end = nullptr;
    SlotRefObject** capacity_end = nullptr;
};

using ResolveSlotBaseFn = VirtualRefBase* (*)(SlotRefObject* object, void* user_data);
using SlotVectorReallocateFn =
    void (*)(SlotRefVector& vec, std::uint32_t capacity, void* user_data);
using SlotVectorZeroInitFn =
    void (*)(SlotRefObject** first, std::uint32_t count, void* user_data);

struct SlotRefVectorHooks {
    ResolveSlotBaseFn resolve_base = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    LengthErrorFn length_error = nullptr;
    SlotVectorReallocateFn reallocate = nullptr;
    SlotVectorZeroInitFn zero_initialize = nullptr;
    DeleteStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

struct WorkerSlotOwner {
    std::uint8_t unknown_000[0x180]{};
    std::uint32_t flags = 0;                   // +0x180
    std::uint8_t unknown_184[0x1b0 - 0x184]{};
    SlotRefVector slots{};                     // +0x1b0
};

static_assert(offsetof(WorkerSlotOwner, flags) == 0x180,
              "WorkerSlotOwner flags offset mismatch");
static_assert(offsetof(WorkerSlotOwner, slots) == 0x1b0,
              "WorkerSlotOwner slots offset mismatch");

using NotifyServiceFn = void (*)(void* user_data);

struct WorkerSlotRemoveHooks {
    NotifyServiceFn notify_flag_1000 = nullptr;
    SlotRefVectorHooks vector_hooks{};
};

struct WorkerGlobalRecord {
    std::int32_t field_00 = 0;                // +0x00
    std::uint32_t field_04 = 0;               // +0x04
    std::int32_t field_08 = 0;                // +0x08
    std::uint32_t field_0c = 0;               // +0x0c
    char name[0x20]{};                        // +0x10..+0x2f
    std::uint32_t fields_30_through_64[14]{}; // +0x30..+0x67
    std::uint32_t table_a[0x100]{};           // +0x68..+0x467
    std::uint32_t field_468 = 0;              // +0x468..+0x46b
    std::uint32_t table_b[0x100]{};           // +0x46c..+0x86b
};

static_assert(offsetof(WorkerGlobalRecord, field_00) == 0x00, "field_00 offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, field_04) == 0x04, "field_04 offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, field_08) == 0x08, "field_08 offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, field_0c) == 0x0c, "field_0c offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, name) == 0x10, "name offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, fields_30_through_64) == 0x30,
              "fields_30_through_64 offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, table_a) == 0x68, "table_a offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, field_468) == 0x468, "field_468 offset mismatch");
static_assert(offsetof(WorkerGlobalRecord, table_b) == 0x46c, "table_b offset mismatch");
static_assert(sizeof(WorkerGlobalRecord) == 0x86c, "WorkerGlobalRecord size mismatch");

using FormatWorkerNameFn = int (*)(char* dst,
                                   std::size_t size,
                                   const char* format,
                                   const char* value,
                                   void* user_data);

struct WorkerGlobalRecordHooks {
    FormatWorkerNameFn format = nullptr;
    const char* format_literal = nullptr;
    const char* value_literal = nullptr;
    void* user_data = nullptr;
};

struct OwnerHandle5c {
    std::uint8_t unknown_00[0x5c]{}; // +0x00..+0x5b (32-bit original prefix)
    SlotRefObject* handle_5c = nullptr;
};

struct OwnerSlot58 {
    std::uint8_t unknown_00[0x58]{}; // +0x00..+0x57
    SlotRefObject* slot_58 = nullptr;   // +0x58
};

static_assert(offsetof(OwnerSlot58, slot_58) == 0x58,
              "OwnerSlot58 slot_58 offset mismatch");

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

/// Acquires a reference-counted resource pointer from table.entries[index]
/// into *out and increments ref_count when non-null (original VA 0x421dc0, RVA 0x21dc0).
void acquire_table_resource(const ResourceTable& table,
                            RefCountedResource** out,
                            std::uint32_t index);

/// Decrements ref_count on *slot when non-null and calls hooks.destroy(obj, 1)
/// on zero without clearing *slot (original VA 0x41cd10, RVA 0x1cd10).
void release_resource_reference(RefCountedResource* const* slot,
                                const RefCountHooks& hooks);

/// Resolves the VirtualRefBase via vbtable[1] from &obj->vbtable, decrements
/// base->ref_count, and calls hooks.destroy(base, 1) on zero without clearing *slot
/// (original VA 0x41d590, RVA 0x1d590).
void release_virtual_base_reference_slot(VirtualBaseRefObject* const* slot,
                                         const VirtualBaseRefHooks& hooks);

/// Resizes a reference-slot vector to new_size (original VA 0x457fd0, RVA 0x57fd0):
/// shrinks by releasing tail references (0x4580a0) or grows by reserving spare
/// capacity (0x43ef50), zero-initializing new slots (0x458100), and updating end
/// with SEH-equivalent cleanup (0x43ed80) on post-reserve failure.
void resize_reference_vector(SlotRefVector& vec,
                             std::uint32_t new_size,
                             const SlotRefVectorHooks& hooks);

/// Removes slots matching target from owner.slots (original VA 0x457ce0, RVA 0x57ce0):
/// optionally notifies when flag 0x1000 is set, releases matched slot, shifts
/// subsequent slots left with retain/release maintenance, and shrinks via resize_reference_vector.
void remove_worker_slot(WorkerSlotOwner& owner,
                        SlotRefObject* target,
                        const WorkerSlotRemoveHooks& hooks);

/// Constructs the 0x86c-byte WorkerGlobalRecord (original VA 0x424a30, RVA 0x24a30):
/// initializes fields, clears name[0] (leaving name[1..31] untouched), zeroes
/// both 256-entry tables, and invokes format_helper (0x452ca0) when hooked.
WorkerGlobalRecord* construct_worker_global_record(WorkerGlobalRecord& record,
                                                   const WorkerGlobalRecordHooks& hooks);

/// Copies owner.handle_5c into *out before vbtable lookup and ref-count
/// increment, returning out (original VA 0x43f250, RVA 0x3f250).
SlotRefObject** acquire_owner_handle5c(const OwnerHandle5c& owner, SlotRefObject** out);

/// Copies owner.slot_58 into *out before vbtable lookup and ref-count
/// increment, returning out (original VA 0x48fc70, RVA 0x8fc70).
SlotRefObject** acquire_owner_slot58(const OwnerSlot58& owner, SlotRefObject** out);

} // namespace rr::recovered::resource
