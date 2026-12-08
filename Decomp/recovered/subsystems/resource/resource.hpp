#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer resource instance
// destruction, pool/reference vector lifecycle, reference acquisition/release,
// slot removal, worker global record construction, resource manager/pool
// insertion & name lookup/normalization, resource base construction, flag
// bitmap updates, indexed acquisition, 24-byte record construction, request
// cleanup & 40-byte request-resource vectors, 20-byte record vectors,
// reference/pointer-slot range & owner-slot helpers, core scene/model resource
// initialization, and VFS script resource loading.
//
// Tier-3 classification: high_level_unmatched (0 matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rr::recovered::resource {

inline constexpr std::uint32_t kPrimaryDestructorVtable = 0x009fa558u;
inline constexpr std::uint32_t kSecondaryDestructorVtable = 0x009fa50cu;
inline constexpr std::uint32_t kSecondaryBaseVtable = 0x00ba20bcu;
inline constexpr std::uint32_t kResourceBaseVirtualVtable = 0x009fa570u;
inline constexpr std::uint32_t kMaxPoolRecords = 0x1fffffffu;
inline constexpr std::uint32_t kMaxSlotRefs = 0x3fffffffu;
inline constexpr std::uint32_t kRequestRecord40Bytes = 40u;
inline constexpr std::uint32_t kMaxRequestRecord40Capacity = 0x06666666u;
inline constexpr std::uint32_t kRecord20Bytes = 20u;
inline constexpr std::uint32_t kMaxRecord20Capacity = 0x0cccccccu;
inline constexpr const char* kVectorTooLongMessage = "vector<T> too long";
inline constexpr std::uint32_t kWorkerGlobalRecordFormatVa = 0x00999914u;
inline constexpr std::uint32_t kWorkerGlobalRecordArgVa = 0x00999fb4u;
inline constexpr std::uint32_t kWorkerFlagExternalNotify = 0x00001000u;
inline constexpr std::size_t kPoolArenaSize = 0x20000u;
inline constexpr std::uint32_t kPoolArenaInitialHeader0 = 0x80000001u;
inline constexpr std::uint32_t kPoolArenaInitialHeader8 = 0x4000bfffu;
inline constexpr const char* kInstanceResourceName = "elInstance";
inline constexpr const char* kTextureResourceName = "elTextureResource";
inline constexpr const char* kAnimationResourceName = "elAnimationResource";
inline constexpr const char* kModelResourceName = "elModelResource";
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac00 = 0x00baac00u;
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac0c = 0x00baac0cu;
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac18 = 0x00baac18u;
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac34 = 0x00baac34u;
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac3c = 0x00baac3cu;
inline constexpr std::uint32_t kInstanceResourceMetadataVa = 0x00baac48u;
inline constexpr std::uint32_t kTextureResourceMetadataVa = 0x00baac54u;
inline constexpr std::uint32_t kResourceSingletonMetadataVa_baac74 = 0x00baac74u;
inline constexpr std::uint32_t kAnimationResourceMetadataVa = 0x00baac7cu;
inline constexpr std::uint32_t kModelResourceMetadataVa = 0x00baac9cu;
inline constexpr std::uint32_t kResourceObjectVbtableVa = 0x00999f48u;
inline constexpr std::uint32_t kResourceObjectVirtualVtable = 0x00999f54u;
inline constexpr std::uint32_t kResourceAuxiliaryVbtableVa = 0x009f9b8cu;
inline constexpr std::uint32_t kResourceAuxiliaryVirtualVtable = 0x00ba4fd0u;
inline constexpr std::uint32_t kResourceRecordVbtableVa = 0x009f9c00u;
inline constexpr std::uint32_t kResourceRecordVirtualVtable = 0x009f9c0cu;
inline constexpr std::uint32_t kResourceRecordBytes = 0x34u;
inline constexpr std::uint32_t kResourceCoreModelBytes = 0x94u;
inline constexpr std::uint32_t kResourceCoreAnimatorBytes = 0x20u;
inline constexpr std::uint32_t kResourceCoreTagObjectVtable = 0x009f9bc8u;
inline constexpr std::uint32_t kResourceCorePrimaryModelNameVa = 0x009f9b80u;
inline constexpr std::uint32_t kResourceCoreDefaultModelNameVa = 0x009f9a24u;
inline constexpr std::uint32_t kResourceCoreDefaultAnimationNameVa = 0x009f9a38u;
inline constexpr float kResourceCoreBoundsRadiusScale = 0.5f;   // VA 0x00a06508
inline constexpr float kResourceCoreMinFarClip = 1000.0f;       // VA 0x00a0680c / 0x447a0000
inline constexpr std::size_t kScriptResourcePathCapacity = 0x100u;
inline constexpr const char* kScriptResourcePrimaryPathFormat = "scripts/%s.%s"; // VA 0x009fa4b0
inline constexpr const char* kScriptResourceFallbackPathFormat = "%s.%s";        // VA 0x009fa4c0
inline constexpr const char* kScriptResourceDefaultExtension = "luac";           // VA 0x009f8d64 -> 0x009fa4a8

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

struct ResourceRecord24 {
    std::uint32_t fields[6]{};
};
static_assert(sizeof(ResourceRecord24) == 24, "ResourceRecord24 size mismatch");

struct ResourceIndex {
    std::uint32_t unknown_00[13]{};
    std::uint32_t* entries_begin = nullptr; // +0x34 in 32-bit layout
    std::uint32_t* entries_end = nullptr;   // +0x38 in 32-bit layout
    std::uint32_t unknown_3c = 0;           // +0x3c in 32-bit layout
    std::uint32_t* counters = nullptr;      // +0x40 in 32-bit layout
};

struct Int16Vector {
    std::int16_t* begin = nullptr;
    std::int16_t* end = nullptr;
    std::int16_t* capacity_end = nullptr;
};

struct ResourceManager {
    Int16Vector handle_to_slot{};        // +0x00
    Int16Vector slot_to_handle{};        // +0x0c
    Int16Vector free_handles{};          // +0x18
    PoolRecordVector records{};          // +0x24
    std::uint16_t live_records = 0;      // +0x30
    std::uint16_t max_records = 0;       // +0x32
    std::uint16_t next_fresh_handle = 0; // +0x34
    std::uint16_t unused_36 = 0;         // +0x36
    InlineNarrowText name{};             // +0x38..+0x4f
};

struct ResourceManagerSingleton {
    std::uint8_t initial_case_flag = 0;  // +0x00
    std::uint8_t initial_slash_flag = 0; // +0x01
    std::uint8_t initial_slash = 0;      // +0x02
    std::uint8_t padding_03 = 0;         // +0x03
    ResourceManager pool{};              // +0x04
    std::uint8_t case_flag = 0;          // +0x54 in 32-bit layout
    std::uint8_t slash_flag = 0;         // +0x55 in 32-bit layout
    std::uint8_t slash = 0;              // +0x56 in 32-bit layout
    std::uint8_t padding_57 = 0;         // +0x57 in 32-bit layout
};

struct ResourceBase {
    const std::ptrdiff_t* vbtable = nullptr; // +0x00 (vbtable[1] offsets to VirtualRefBase)
    std::uint32_t field_04 = 0;              // +0x04 in 32-bit layout
    std::uint32_t field_08 = 0;              // +0x08 in 32-bit layout
    ResourceBase* next = nullptr;            // +0x0c in 32-bit layout
    std::uint32_t field_10 = 0;              // +0x10 in 32-bit layout
    std::uint8_t active = 0;                 // +0x14 in 32-bit layout (flag)
};

struct ResourceBitmap {
    std::uint32_t pool_base = 0;
    std::uint32_t* words = nullptr;
    std::uint32_t bit_count = 0;
};

struct ResourceIndexObject {
    std::uint8_t unknown_00[8]{};     // +0x00..+0x07
    std::int32_t index = -1;          // +0x08
    std::uint8_t unknown_0c[0x1d]{};  // +0x0c..+0x28
    std::uint8_t dirty = 0;           // +0x29
};
static_assert(offsetof(ResourceIndexObject, index) == 0x08,
              "ResourceIndexObject index offset mismatch");
static_assert(offsetof(ResourceIndexObject, dirty) == 0x29,
              "ResourceIndexObject dirty offset mismatch");

struct SlotRefHooks {
    ResolveSlotBaseFn resolve_base = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

using EnsureSlotVectorSpareFn = void (*)(SlotRefVector& vec, void* user_data);

struct SlotRefAppendHooks {
    EnsureSlotVectorSpareFn ensure_spare = nullptr;
    ResolveSlotBaseFn resolve_base = nullptr;
    void* user_data = nullptr;
};

using ResizeRecordVectorFn = void (*)(PoolRecordVector& vec,
                                      std::int32_t new_size,
                                      void* user_data);
using ResizeInt16VectorFn = void (*)(Int16Vector& vec,
                                     std::int32_t new_size,
                                     std::int16_t fill_value,
                                     void* user_data);
using ReleasePoolSlotFn = void (*)(PoolRecord& slot, void* user_data);
using AllocatePoolStringFn = void (*)(PoolRecord& slot,
                                      const char* text,
                                      void* user_data);
using GetPoolArenaFn = const std::uint8_t* (*)(void* user_data);
using BoundsFailureFn = void (*)(void* user_data);

struct ResourceManagerInsertHooks {
    ResizeRecordVectorFn resize_records = nullptr;
    ResizeInt16VectorFn resize_int16 = nullptr;
    ReleasePoolSlotFn release_pool_slot = nullptr;
    AllocatePoolStringFn allocate_pool_string = nullptr;
    GetPoolArenaFn get_arena = nullptr;
    const std::uint8_t* arena_base = nullptr;
    BoundsFailureFn bounds_failure = nullptr;
    void* user_data = nullptr;
};

using GetResourceSingletonFn = ResourceManagerSingleton* (*)(void* user_data);

struct ResourceNameHandleTextHooks {
    GetResourceSingletonFn get_singleton = nullptr;
    const std::uint8_t* arena_base = nullptr;
    const char* empty_text = "";
    void* user_data = nullptr;
};

using AllocateArenaFn = void* (*)(std::size_t bytes, void* user_data);
using ZeroArenaFn = void (*)(void* destination, std::size_t bytes, void* user_data);
using GetResourceManagerFn = ResourceManager* (*)(void* user_data);
using InsertResourceRecordFn = std::int32_t (*)(ResourceManager& manager,
                                                const PoolRecord* source,
                                                void* user_data);

struct ResourceNamePoolInsertHooks {
    std::uint8_t** arena_slot = nullptr;
    AllocateArenaFn allocate_arena = nullptr;
    ZeroArenaFn zero_arena = nullptr;
    AllocatePoolStringFn allocate_pool_string = nullptr;
    GetResourceManagerFn get_manager = nullptr;
    InsertResourceRecordFn insert_record = nullptr;
    ReleasePoolSlotFn release_pool_slot = nullptr;
    void* user_data = nullptr;
};

struct ResourceNameFindHooks {
    AllocatePoolStringFn allocate_pool_string = nullptr;
    ReleasePoolSlotFn release_pool_slot = nullptr;
    GetResourceSingletonFn get_singleton = nullptr;
    GetResourceSingletonFn get_current_singleton = nullptr;
    GetPoolArenaFn get_arena = nullptr;
    BoundsFailureFn bounds_failure = nullptr;
    void* user_data = nullptr;
};

using RemoveManagerHandleFn = void (*)(ResourceManager& pool,
                                       std::int32_t handle,
                                       void* user_data);

struct ResourceIndexAssignHooks {
    GetResourceSingletonFn get_singleton = nullptr;
    RemoveManagerHandleFn remove_handle = nullptr;
    void* user_data = nullptr;
};

using AssignNarrowRangeFn = void (*)(InlineNarrowText& dst,
                                     const char* src,
                                     std::uint32_t length,
                                     void* user_data);
using AllocateSingletonFn = ResourceManagerSingleton* (*)(std::size_t bytes,
                                                          void* user_data);
using ConstructResourceManagerFn = void (*)(ResourceManager& manager,
                                            const char* name,
                                            void* user_data);

struct ResourceNameNormalizeHooks {
    AssignNarrowRangeFn assign_range = nullptr;
    AllocateSingletonFn allocate_singleton = nullptr;
    ConstructResourceManagerFn construct_manager = nullptr;
    ResourceManagerSingleton** singleton_slot = nullptr;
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

/// Initializes a 24-byte ResourceRecord24 to {0, 0, 0, 0xffffffff, 0, 0}
/// and returns &record (original VA 0x5436c0, RVA 0x1436c0).
ResourceRecord24* construct_record24(ResourceRecord24& record);

/// Acquires an indexed 32-bit resource entry using SAR-by-2 unsigned span
/// checking, increments counters[index], and returns entries_begin[index]
/// after reloading entries_begin (original VA 0x511e90).
std::uint32_t acquire_indexed_resource(ResourceIndex& table, std::uint32_t index);

/// Inserts a resource record into manager (original VA 0x41bf60): increments
/// live_records/max_records, grows records and slot_to_handle when needed,
/// copies pooled string when source != destination, pops free_handles or
/// allocates next_fresh_handle, updates both maps, and returns handle.
std::int32_t insert_resource_manager_record(ResourceManager& manager,
                                            const PoolRecord* source,
                                            const ResourceManagerInsertHooks& hooks);

/// Resolves a resource name handle to its pooled text (original VA 0x418540):
/// negative handles return hooks.empty_text without invoking hooks.get_singleton;
/// nonnegative handles map handle -> entry -> arena + 4 + name_offset.
const char* get_resource_name_handle_text(std::int32_t handle,
                                          const ResourceNameHandleTextHooks& hooks);

/// Stores value into object.active (+0x14) and sets or clears the odd bit
/// ((address - pool_base) >> 5) * 2 + 1 in bitmap when in range (original VA 0x41f500).
void update_resource_flag_bitmap(ResourceBase& object,
                                 std::uint8_t value,
                                 const ResourceBitmap& bitmap);

/// Replaces owner.handle_5c (+0x5c) with incoming, releasing the previous
/// reference before retaining incoming, and always consumes the incoming
/// reference when non-null (original VA 0x43f1b0).
void assign_consume_owner_handle5c(OwnerHandle5c& owner,
                                   SlotRefObject* incoming,
                                   const SlotRefHooks& hooks = {});

/// Lazily initializes the 0x20000-byte pooled string arena if null, allocates
/// a temporary pooled name for model resources, inserts into manager, and
/// releases the temporary slot (original VA 0x41a790, RVA 0x1a790).
std::int32_t insert_model_resource_name(const char* name,
                                        const ResourceNamePoolInsertHooks& hooks);

/// Initializes a ResourceBase object (original VA 0x453430): sets the virtual
/// base vtable via vbtable[1] to kResourceBaseVirtualVtable, clears fields,
/// sets active = 1, and marks both even and odd pool bitmap bits when in range.
ResourceBase* construct_resource_base(ResourceBase& object,
                                      std::uint32_t unused,
                                      const ResourceBitmap& bitmap);

/// Appends a reference slot to vec (original VA 0x442880): preserves internal
/// source index before spare growth, writes *vec.end and retains non-null
/// object via vbtable[1], and advances vec.end even if null.
void append_reference_slot(SlotRefVector& vec,
                           SlotRefObject* const* source,
                           const SlotRefAppendHooks& hooks = {});

/// Scans the worker model-resource singleton table case-sensitively for name
/// using a temporary pooled slot and returns the matched handle or -1
/// (original VA 0x41a600, RVA 0x1a600).
std::int32_t find_worker_resource_name(const char* name,
                                       const ResourceNameFindHooks& hooks);

/// Assigns *source into object.index (+0x08) with mapped reference-count
/// release/removal on old >= 0, retention on next >= 0, and always sets
/// object.dirty (+0x29) = 1 (original VA 0x43f070).
void assign_resource_index(ResourceIndexObject& object,
                           const std::int32_t* source,
                           std::uint32_t unused,
                           const ResourceIndexAssignHooks& hooks);

/// Lazily initializes the 0x20000-byte pooled string arena if null, allocates
/// a temporary pooled name for animation resources, inserts into manager, and
/// releases the temporary slot (original VA 0x41ab30, RVA 0x1ab30).
std::int32_t insert_animation_resource_key(const char* name,
                                           const ResourceNamePoolInsertHooks& hooks);

/// Initializes output as an empty InlineNarrowText, assigns input, lazily
/// creates the animation-resource singleton on non-empty input, and normalizes
/// ASCII uppercase and backslashes according to manager flags (original VA 0x41abf0).
InlineNarrowText* normalize_resource_name(InlineNarrowText& output,
                                          const char* input,
                                          const ResourceNameNormalizeHooks& hooks = {});

/// Scans the animation-resource singleton table case-sensitively for name
/// using a temporary pooled slot and returns the matched handle or -1
/// (original VA 0x41a9a0).
std::int32_t find_animation_resource_name(const char* name,
                                          const ResourceNameFindHooks& hooks);

/// Scans the resource-name singleton table case-sensitively for name using an
/// RAII-guarded temporary pooled slot and returns the matched handle or -1
/// (original VA 0x419ec0).
std::int32_t lookup_resource_name(const char* name,
                                  const ResourceNameFindHooks& hooks);

struct RequestOwner {
    std::uint8_t unknown_000[0x43c]{}; // +0x000..+0x43b (32-bit original prefix)
    void* resource_43c = nullptr;      // +0x43c in 32-bit layout
    void* resource_440 = nullptr;      // +0x440 in 32-bit layout
    void* resource_444 = nullptr;      // +0x444 in 32-bit layout
    void* resource_448 = nullptr;      // +0x448 in 32-bit layout
};

using ReleaseRequestResourceFn = std::uint32_t (*)(void* resource, void* user_data);

struct RequestCleanupHooks {
    ReleaseRequestResourceFn release = nullptr;
    void* user_data = nullptr;
};

/// Releases optional request resource interfaces in exact order
/// (+0x440, +0x43c, +0x448, +0x444), preserving fetch-next-before-clear-previous
/// timing and returning true (original VA 0x4a1bc0, RVA 0xa1bc0).
bool cleanup_request_resources(RequestOwner& owner, const RequestCleanupHooks& hooks);

struct RequestRecord40 {
    std::uint32_t words[10]{};
};
static_assert(sizeof(RequestRecord40) == 40, "RequestRecord40 size mismatch");

/// Forward copies 40-byte request-resource records in ordered 16/16/8-byte
/// chunks with per-iteration null destination guards, returning the advanced
/// destination pointer (original VA 0x52c9b0).
RequestRecord40* copy_request_record40_range(const RequestRecord40* first,
                                             const RequestRecord40* last,
                                             RequestRecord40* destination);

using AllocateBlock32Fn = std::uint32_t (*)(std::uint32_t byte_count, void* user_data);
using DeallocateBlock32Fn = void (*)(std::uint32_t address, void* user_data);
using BadAllocFn = void (*)(void* user_data);
using MoveRange32Fn = std::uint32_t (*)(std::uint32_t first,
                                        std::uint32_t last,
                                        std::uint32_t destination,
                                        void* user_data);

struct RequestResourceVectorHooks {
    AllocateBlock32Fn allocate = nullptr;
    DeallocateBlock32Fn deallocate = nullptr;
    BadAllocFn bad_alloc = nullptr;
    LengthErrorFn length_error = nullptr;
    MoveRange32Fn move_range = nullptr;
    void* user_data = nullptr;
};

/// Reallocates a 32-bit 40-byte request-resource vector header to capacity
/// elements, preserving zero-capacity null behavior, max-capacity bad_alloc,
/// unconditional move_range call, post-move reload, and begin/capacity_end/end
/// store ordering (original VA 0x52c880).
void reallocate_request_resource_vector(VectorHeader32& header,
                                        std::uint32_t capacity,
                                        const RequestResourceVectorHooks& hooks);

/// Ensures at least one spare 40-byte slot in a 32-bit request-resource vector
/// header using 1.5x geometric growth and signed divide-by-40 wrapping math
/// (original VA 0x52c910).
void ensure_request_resource_vector_spare(VectorHeader32& header,
                                          std::uint32_t unused_end_argument,
                                          const RequestResourceVectorHooks& hooks);

struct Record20 {
    std::uint8_t bytes[20]{};
};
static_assert(sizeof(Record20) == 20, "Record20 size mismatch");

struct Record20Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

using AllocateBytesFn = void* (*)(std::uint32_t byte_count, void* user_data);
using ReallocateRecord20Fn = void (*)(Record20Vector& vec,
                                      std::uint32_t capacity,
                                      void* user_data);
using EnsureRecord20SpareFn = void (*)(Record20Vector& vec,
                                       const void* position,
                                       void* user_data);

struct Record20VectorHooks {
    AllocateBytesFn allocate = nullptr;
    DeleteStorageFn deallocate = nullptr;
    BadAllocFn bad_alloc = nullptr;
    LengthErrorFn length_error = nullptr;
    ReallocateRecord20Fn reallocate_override = nullptr;
    EnsureRecord20SpareFn ensure_spare_override = nullptr;
    void* user_data = nullptr;
};

/// Forward copies opaque 20-byte records in ordered 16/4-byte chunks with
/// per-iteration null destination guards, returning the advanced destination
/// (original VA 0x4b3e80).
void* copy_record20_range(const void* begin, const void* end, void* destination);

/// Reallocates a 20-byte record vector to capacity slots, copying via
/// copy_record20_range (0x4b3e80) and computing live count with signed 32-bit
/// divide-by-20 arithmetic (original VA 0x52c750).
void reallocate_record20_vector(Record20Vector& vec,
                                std::uint32_t capacity,
                                const Record20VectorHooks& hooks);

/// Ensures at least one spare 20-byte record slot using signed divide-by-20
/// distance and 1.5x geometric growth, invoking reallocate_record20_vector
/// unless hooks.reallocate_override is set (original VA 0x52c7e0).
void ensure_record20_spare(Record20Vector& vec,
                           const void* unused_position,
                           const Record20VectorHooks& hooks);

/// Appends one 20-byte record to vec with internal-source rebasing across
/// growth, ordered 16/4-byte copying, and unconditional end advance
/// (original VA 0x52c610).
void append_record20(Record20Vector& vec,
                     const void* source,
                     const Record20VectorHooks& hooks);

struct OwnerSlot214 {
    std::uint8_t unknown_000[0x214]{}; // +0x000..+0x213 (32-bit original prefix)
    VirtualBaseRefObject* slot_214 = nullptr; // +0x214 in 32-bit layout
};

/// Assigns incoming into owner.slot_214 (+0x214) with identity no-op,
/// release-before-store ordering (vbtable[1] adjustment from &vbtable),
/// virtual deleting-destructor flag 1 on zero, and post-store retain
/// (original VA 0x490eb0).
void assign_owner_slot214(OwnerSlot214& owner,
                          VirtualBaseRefObject* incoming,
                          const VirtualBaseRefHooks& hooks = {});

struct SlotChainNode {
    std::uint8_t unknown_000[0x1b0]{}; // +0x000..+0x1af
    SlotRefVector slots{};             // +0x1b0
    SlotChainNode* next = nullptr;     // +0x1c0 in 32-bit layout
};
static_assert(offsetof(SlotChainNode, slots) == 0x1b0,
              "SlotChainNode slots offset mismatch");

/// Follows node.next links until null and returns the terminal node's
/// SlotRefVector address at +0x1b0 without mutating memory (original VA 0x457f70).
SlotRefVector* find_terminal_slot_vector(SlotChainNode& head);

/// Releases the trailing count slots of vec (masking count to 30 bits to match
/// original 32-bit shift-by-2 scaling) and commits the captured new_end without
/// clearing or freeing removed slots (original VA 0x4580a0).
void remove_reference_slot_tail(SlotRefVector& vec,
                                std::uint32_t count,
                                const SlotRefHooks& hooks = {});

/// Forward assigns [first, last) onto output, skipping equal slots, releasing
/// old non-null targets before reloading *first, storing, and retaining
/// non-null incoming objects (original VA 0x43efd0).
SlotRefObject** assign_reference_slot_range(SlotRefObject* const* first,
                                            SlotRefObject* const* last,
                                            SlotRefObject** output,
                                            const SlotRefHooks& hooks = {});

/// Forward copies [begin, end) into uninitialized destination slots with
/// per-iteration null destination guard and wrapping ref_count increment on
/// non-null pointees (original VA 0x44be60).
void copy_retain_pointer_slot_range(RefCountedResource* const* begin,
                                    RefCountedResource* const* end,
                                    RefCountedResource** destination);

struct ResourceManagerConstructHooks {
    AssignNarrowRangeFn assign_range = nullptr;
    void* user_data = nullptr;
};

/// Initializes a ResourceManager by clearing all four vector headers and
/// counters, resetting InlineNarrowText name to empty inline storage, and
/// assigning the NUL-terminated name string (original VA 0x417810).
ResourceManager* construct_resource_manager(ResourceManager& manager,
                                            const char* name,
                                            const ResourceManagerConstructHooks& hooks = {});

struct ResourceManagerSingletonHooks {
    ResourceManagerSingleton** singleton_slot = nullptr;
    AllocateSingletonFn allocate_singleton = nullptr;
    ConstructResourceManagerFn construct_manager = nullptr;
    AssignNarrowRangeFn assign_range = nullptr;
    void* user_data = nullptr;
    const char* metadata_name = nullptr;
};

/// Lazily allocates and constructs the elTextureResource singleton
/// (original global 0xc0d3f0, metadata 0xbaac54 / "elTextureResource") with
/// leading/trailing {0, 1, '\\'} flags and returns the cached pointer
/// (original VA 0x417540).
ResourceManagerSingleton* get_texture_resource_manager(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d3ec resource manager singleton
/// (original metadata VA 0xbaac74) with leading/trailing {0, 1, '\\'} flags
/// and returns the cached pointer (original VA 0x4170c0).
ResourceManagerSingleton* get_manager_resource_singleton_ec(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d3f4 resource pool singleton
/// (original metadata VA 0xbaac34) with leading/trailing {0, 1, '\\'} flags
/// and returns the cached pointer (original VA 0x417150).
ResourceManagerSingleton* get_pool_resource_singleton_f4(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d3d8 resource singleton
/// (original metadata VA 0xbaac0c) with leading/trailing {0, 1, '\\'} flags
/// and returns the cached pointer (original VA 0x4171e0).
ResourceManagerSingleton* get_resource_singleton_d8(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the elInstance singleton
/// (original global 0xc0d3f8, metadata 0xbaac48 / "elInstance") with
/// leading/trailing {0, 1, '\\'} flags and returns the cached pointer
/// (original VA 0x417270).
ResourceManagerSingleton* get_instance_resource_manager(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d400 resource singleton
/// (original metadata VA 0xbaac18) with leading/trailing {0, 1, '\\'} flags
/// and returns the cached pointer (original VA 0x417300).
ResourceManagerSingleton* get_resource_singleton_400(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d3e4 resource singleton
/// (original metadata VA 0xbaac00) with leading/trailing {0, 1, '\\'} flags
/// and returns the cached pointer (original VA 0x417390).
ResourceManagerSingleton* get_resource_singleton_e4(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the elModelResource singleton
/// (original global 0xc0d3e0, metadata 0xbaac9c / "elModelResource") with
/// leading/trailing {0, 1, '\\'} flags and returns the cached pointer
/// (original VA 0x417420).
ResourceManagerSingleton* get_model_resource_manager(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the elAnimationResource singleton
/// (original global 0xc0d3dc, metadata 0xbaac7c / "elAnimationResource") with
/// leading/trailing {0, 1, '\\'} flags and returns the cached pointer
/// (original VA 0x4174b0).
ResourceManagerSingleton* get_animation_resource_manager(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily allocates and constructs the 0xc0d3d0 resource singleton
/// (original metadata VA 0xbaac3c) with leading/trailing {1, 0, '/'} flags
/// and returns the cached pointer (original VA 0x4176f0).
ResourceManagerSingleton* get_resource_singleton_d0(
    const ResourceManagerSingletonHooks& hooks);

/// Lazily initializes the 0x20000-byte pooled string arena if null, allocates
/// a temporary pooled name for instance resources, inserts into manager
/// (singleton 0xc0d3f8 / "elInstance"), and releases the temporary slot
/// (original VA 0x41a050).
std::int32_t insert_instance_resource_name(const char* name,
                                           const ResourceNamePoolInsertHooks& hooks);

/// Initializes output as an empty InlineNarrowText, assigns input, lazily
/// creates the elInstance singleton (0xc0d3f8 / 0xbaac48) on non-empty input,
/// and normalizes ASCII uppercase and backslashes according to manager flags
/// (original VA 0x41a110).
InlineNarrowText* normalize_instance_resource_name(
    InlineNarrowText& output,
    const char* input,
    const ResourceNameNormalizeHooks& hooks = {});

/// Initializes output as an empty InlineNarrowText, assigns input, lazily
/// creates the elModelResource singleton (0xc0d3e0 / 0xbaac9c) on non-empty
/// input, and normalizes ASCII uppercase and backslashes according to manager
/// flags (original VA 0x41a850).
InlineNarrowText* normalize_model_resource_name(
    InlineNarrowText& output,
    const char* input,
    const ResourceNameNormalizeHooks& hooks = {});

using NormalizeResourceNameFn = InlineNarrowText* (*)(InlineNarrowText& output,
                                                      const char* input,
                                                      void* user_data);
using FindResourceNameFn = std::int32_t (*)(const char* name, void* user_data);
using InsertResourceNameFn = std::int32_t (*)(const char* name, void* user_data);

struct ResourceNameHandleConstructHooks {
    NormalizeResourceNameFn normalize = nullptr;
    FindResourceNameFn find = nullptr;
    InsertResourceNameFn insert = nullptr;
    GetResourceSingletonFn get_singleton = nullptr;
    DeleteStorageFn delete_string_buffer = nullptr;
    ResourceNameNormalizeHooks normalize_hooks{};
    void* user_data = nullptr;
};

/// Constructs a model resource name handle (original VA 0x418460): initializes
/// handle_out to -1, returns early on null or empty name, normalizes via
/// 0x41a850, looks up via 0x41a600 or inserts via 0x41a790, retains the mapped
/// PoolRecord reference count on singleton 0x417420, frees any heap string
/// buffer when capacity >= 16, and returns &handle_out.
std::int32_t* construct_model_resource_name_handle(
    std::int32_t& handle_out,
    const char* name,
    const ResourceNameHandleConstructHooks& hooks);

/// Constructs an animation resource name handle (original VA 0x418790):
/// initializes handle_out to -1, returns early on null or empty name,
/// normalizes via 0x41abf0, looks up via 0x41a9a0 or inserts via 0x41ab30,
/// retains the mapped PoolRecord reference count on singleton 0x4174b0, frees
/// any heap string buffer when capacity >= 16, and returns &handle_out.
std::int32_t* construct_animation_resource_name_handle(
    std::int32_t& handle_out,
    const char* name,
    const ResourceNameHandleConstructHooks& hooks);

using EnsurePoolRecordSpareFn = void (*)(PoolRecordVector& vec,
                                         std::uint32_t count,
                                         void* user_data);
using FillPoolRecordsFn = void (*)(PoolRecord* first,
                                   std::uint32_t count,
                                   void* user_data);

struct PoolRecordVectorResizeHooks {
    ReleaseSlotFn release_slot = nullptr;
    EnsurePoolRecordSpareFn ensure_spare = nullptr;
    FillPoolRecordsFn fill_initialize = nullptr;
    DeleteStorageFn delete_storage = nullptr;
    void* user_data = nullptr;
};

/// Resizes an 8-byte PoolRecordVector to new_size (original VA 0x41c3a0):
/// shrinks by releasing tail elements (0x426be0), returns on equal size, or
/// grows by reserving spare capacity (0x41c4e0), default-initializing new
/// records (0x41c6d0), and updating end with dispose_record_vector (0x4178f0)
/// unwind cleanup on post-reserve failure.
void resize_pool_record_vector(PoolRecordVector& vec,
                               std::uint32_t new_size,
                               const PoolRecordVectorResizeHooks& hooks = {});

struct ResourceObject {
    ResourceBase base{};              // +0x00
    std::uint32_t field_18 = 0;       // +0x18 in 32-bit layout
    std::uint32_t field_1c = 0;       // +0x1c in 32-bit layout
    std::uint32_t field_20 = 0;       // +0x20 in 32-bit layout
    std::int32_t field_24 = 0;        // +0x24 in 32-bit layout
    Matrix3x4 matrix{};               // +0x28..+0x57 in 32-bit layout
    std::uint32_t field_58 = 0;       // +0x58 in 32-bit layout
    std::uint32_t field_5c = 0;       // +0x5c in 32-bit layout
    Vec3 scale{};                     // +0x60..+0x68 in 32-bit layout
    std::uint32_t field_6c = 0;       // +0x6c in 32-bit layout
    std::uint32_t field_70 = 0;       // +0x70 in 32-bit layout
    std::uint32_t field_74 = 0;       // +0x74 in 32-bit layout
    std::uint32_t field_78 = 0;       // +0x78 in 32-bit layout
    float field_7c = 0.0f;            // +0x7c in 32-bit layout
    std::int32_t field_80 = 0;        // +0x80 in 32-bit layout
    std::uint32_t field_84 = 0;       // +0x84 in 32-bit layout
    std::uint8_t byte_88 = 0;         // +0x88 in 32-bit layout
    std::uint8_t flags_89 = 0;        // +0x89 in 32-bit layout
    VirtualRefBase virtual_base{};    // +0x8c..+0x93 in 32-bit layout
    std::uint32_t vbtable_va = 0;     // Recorded original vbtable VA (0x00999f48)
};
static_assert(offsetof(ResourceObject, base) == 0,
              "ResourceObject base must be at offset 0");

using ConstructResourceBaseFn = ResourceBase* (*)(ResourceBase& object,
                                                  std::uint32_t unused,
                                                  void* user_data);
using ConstructMatrix3x4Fn = Matrix3x4* (*)(Matrix3x4& matrix, void* user_data);

struct ResourceObjectConstructHooks {
    ConstructResourceBaseFn construct_base = nullptr;
    ConstructMatrix3x4Fn construct_matrix = nullptr;
    ResourceBitmap bitmap{};
    void* user_data = nullptr;
};

/// Constructs a ResourceObject (original VA 0x423b70): optionally installs the
/// virtual-base table (0x00999f48) and secondary base (0x00ba20bc, ref_count 0),
/// runs construct_resource_base (0x453430), sets virtual-base vtable to
/// 0x00999f54, runs matrix3 identity construct (0x422650), updates flags_89 via
/// (flags_89 & 0xfd) | 0x3d, initializes scale/defaults/identity matrix, sets
/// base.field_04 = 1 and base.field_08 = 0x12, and returns &object.
ResourceObject* construct_resource_object(ResourceObject& object,
                                          std::uint32_t construct_virtual_base = 1u,
                                          const ResourceObjectConstructHooks& hooks = {});

struct ResourceAuxiliary {
    const std::ptrdiff_t* vbtable = nullptr; // +0x00
    std::uint32_t field_04 = 0;              // +0x04 in 32-bit layout
    std::uint32_t field_08 = 0;              // +0x08 in 32-bit layout
    std::uint32_t field_0c = 0;              // +0x0c in 32-bit layout
    std::uint32_t field_10 = 0;              // +0x10 in 32-bit layout
    std::uint8_t byte_14 = 0;                // +0x14 in 32-bit layout
    VirtualRefBase virtual_base{};           // +0x18..+0x1f in 32-bit layout
    std::uint32_t vbtable_va = 0;            // Recorded original vbtable VA (0x009f9b8c)
};
static_assert(offsetof(ResourceAuxiliary, vbtable) == 0,
              "ResourceAuxiliary vbtable must be at offset 0");

/// Constructs a ResourceAuxiliary (original VA 0x43f0e0): installs vbtable
/// (0x009f9b8c), initializes virtual_base with vtable 0x00ba4fd0 and
/// ref_count 0, clears fields +0x04..+0x14, and returns &object.
ResourceAuxiliary* construct_resource_auxiliary(ResourceAuxiliary& object,
                                                std::uint32_t unused = 0u);

struct ResourceRecord {
    SlotRefObject slot{};          // +0x00 (vbtable[1] -> virtual_base)
    std::uint32_t field_04 = 0;    // +0x04 in 32-bit layout
    std::int32_t field_08 = 0;     // +0x08 in 32-bit layout
    std::uint32_t field_0c = 0;    // +0x0c in 32-bit layout
    std::uint32_t field_10 = 0;    // +0x10 in 32-bit layout
    std::uint32_t field_14 = 0;    // +0x14 in 32-bit layout
    std::uint32_t field_18 = 0;    // +0x18 in 32-bit layout
    std::uint32_t field_1c = 0;    // +0x1c in 32-bit layout
    std::uint32_t field_20 = 0;    // +0x20 in 32-bit layout
    std::uint32_t field_24 = 0;    // +0x24 in 32-bit layout
    std::uint16_t field_28 = 0;    // +0x28 in 32-bit layout
    std::uint8_t field_2a = 0;     // +0x2a in 32-bit layout
    VirtualRefBase virtual_base{}; // +0x2c..+0x33 in 32-bit layout
    std::uint32_t vbtable_va = 0;  // Recorded original vbtable VA (0x009f9c00)
};
static_assert(offsetof(ResourceRecord, slot) == 0,
              "ResourceRecord slot must be at offset 0");

/// Initializes a 0x34-byte ResourceRecord (original VA 0x442690): installs
/// vbtable (0x009f9c00), initializes virtual_base with vtable 0x009f9c0c and
/// ref_count 0, sets field_08 = -1, clears remaining fields, and returns &record.
ResourceRecord* initialize_resource_record(ResourceRecord& record,
                                           std::uint32_t unused = 0u);

struct ResourceRecordOwner {
    std::uint8_t unknown_00[0x08]{}; // +0x00..+0x07
    SlotRefVector records{};         // +0x08
};
static_assert(offsetof(ResourceRecordOwner, records) == 0x08,
              "ResourceRecordOwner records offset mismatch");

using AllocateResourceRecordFn = ResourceRecord* (*)(std::uint32_t size,
                                                     std::uint32_t align,
                                                     void* user_data);
using InitializeResourceRecordFn = ResourceRecord* (*)(ResourceRecord& record,
                                                       std::uint32_t unused,
                                                       void* user_data);
using AppendResourceRecordFn = void (*)(SlotRefVector& vec,
                                        SlotRefObject* const* source,
                                        void* user_data);

struct ResourceRecordCreateHooks {
    AllocateResourceRecordFn allocate = nullptr;
    InitializeResourceRecordFn initialize = nullptr;
    AppendResourceRecordFn append_override = nullptr;
    SlotRefAppendHooks append_hooks{};
    void* user_data = nullptr;
};

/// Allocates a 0x34-byte ResourceRecord via hooks.allocate(0x34, 0x34)
/// (original VA 0x4427e0), initializes it via initialize_resource_record
/// (0x442690) when non-null, writes *out_slot and retains virtual_base
/// ref_count when non-null, appends out_slot to owner.records via
/// append_reference_slot (0x442880), and returns out_slot.
SlotRefObject** create_resource_record(ResourceRecordOwner& owner,
                                       SlotRefObject** out_slot,
                                       const ResourceRecordCreateHooks& hooks = {});

using AppendInt16HandleFn = void (*)(Int16Vector& vec, std::int16_t handle, void* user_data);

struct ResourceHandleRemoveHooks {
    std::uint8_t** arena_slot = nullptr;
    AllocateArenaFn allocate_arena = nullptr;
    ZeroArenaFn zero_arena = nullptr;
    ReleaseSlotFn release_slot = nullptr;
    AllocatePoolStringFn allocate_pool_string = nullptr;
    AppendInt16HandleFn append_free_handle = nullptr;
    BoundsFailureFn bounds_failure = nullptr;
    void* user_data = nullptr;
};

/// Removes a live resource handle from manager (original VA 0x41c090):
/// bounds-checks handle_to_slot, decrements live_records, compacts the tail
/// record into the vacated dense slot while repairing handle_to_slot and
/// slot_to_handle when removing a non-tail entry, lazily initializes the
/// 0x20000-byte pooled string arena, resets the vacated tail record via pool
/// string helpers, and recycles the 16-bit handle into manager.free_handles.
void remove_resource_handle(ResourceManager& manager,
                            std::int32_t handle,
                            const ResourceHandleRemoveHooks& hooks = {});

/// Dereferences an indirect SlotRefObject pointer slot (*slot) without clearing
/// it, resolves the virtual base via vbtable[1], decrements ref_count, and
/// invokes hooks.destroy_base(base, 1, hooks.user_data) when ref_count reaches
/// zero (original VA 0x41f480).
void release_pointer_slot(SlotRefObject* const* slot, const SlotRefHooks& hooks = {});

/// Zero-initializes a pointer slot to nullptr and returns the slot address
/// (original VA 0x4223a0).
SlotRefObject** zero_construct_pointer_slot(SlotRefObject** slot);

/// Ensures spare capacity for 4-byte pointer slots in a SlotRefVector
/// (original VA 0x43ef50, Decomp/native/resource_pointer_vector_ensure_spare.S):
/// returns early when spare >= count, invokes hooks.length_error with
/// "vector<T> too long" when 0x3fffffff - size < count, computes 1.5x growth
/// capped against 0x3fffffff (falling back to 0 on overflow before maxing with
/// size + count), and delegates reallocation to hooks.reallocate (VA 0x43ee60).
void ensure_resource_pointer_vector_spare(SlotRefVector& vec,
                                          std::uint32_t count,
                                          const SlotRefVectorHooks& hooks = {});

/// Zero-initializes a contiguous range of `count` pointer slots starting at
/// `first` (original VA 0x458100, Decomp/native/pointer_slot_range_zero_initialize.S).
/// Returns immediately without writing when `count == 0` or `first == nullptr`.
void zero_initialize_pointer_slot_range(SlotRefObject** first, std::uint32_t count);

/// 4-byte helper object allocated with vtable 0x009f9bc8 and stored at
/// subject_model +0x18 during initialize_resource_core (VA 0x440120).
struct ResourceCoreTagObject {
    std::uint32_t vtable_address = 0;
};

/// Animation/record controller constructed by construct_resource_auxiliary (VA 0x43f0e0)
/// and mutated via create_resource_record (VA 0x4427e0) in initialize_resource_core.
struct ResourceCoreAnimator {
    ResourceAuxiliary auxiliary{};     // +0x00 (vbtable[1] -> auxiliary.virtual_base)
    void* listener_04 = nullptr;       // original +0x04 (&state.listener_128)
    SlotRefVector records{};           // original +0x08..+0x13 (elements -> ResourceRecord*)
};
static_assert(offsetof(ResourceCoreAnimator, auxiliary) == 0,
              "ResourceCoreAnimator auxiliary must be at offset 0");

/// Portable model instance wrapper around the 0x94-byte ResourceObject constructed
/// by construct_resource_object (VA 0x423b70) during initialize_resource_core.
struct ResourceCoreModel {
    ResourceObject object{};                 // +0x00 (base.vbtable[1] -> object.virtual_base)
    ResourceCoreTagObject* tag_18 = nullptr; // original +0x18 (vtable 0x009f9bc8)
    OwnerHandle5c owner_5c{};                // original +0x5c (holds ResourceCoreAnimator*)
};
static_assert(offsetof(ResourceCoreModel, object) == 0,
              "ResourceCoreModel object must be at offset 0");

/// Portable camera subset updated by initialize_resource_core (original view->camera_1ac).
struct ResourceCoreCamera {
    float far_clip_0c = 0.0f;  // original +0x0c (clamped to >= 1000.0f when bounds succeed)
    Matrix3x4 transform_44{};  // original +0x44..+0x73 (3 axes + eye translation)
};

/// Portable view subset referenced at state +0x00 in initialize_resource_core.
struct ResourceCoreView {
    ResourceCoreCamera* camera_1ac = nullptr; // original +0x1ac
};

/// Portable subset of ApplicationWorkerObject operated on by initialize_resource_core
/// (original VA 0x440120, Decomp/native/resource_initialize_core.S).
struct ResourceCoreState {
    ResourceCoreView* view_00 = nullptr;          // original +0x00
    ResourceCoreModel* primary_model_04 = nullptr; // original +0x04
    ResourceCoreModel* subject_model_08 = nullptr; // original +0x08
    InlineNarrowText model_name_88{};             // original +0x88..+0x9f
    InlineNarrowText animation_name_a0{};         // original +0xa0..+0xb7
    std::uint32_t listener_128 = 0;               // original +0x128 (sub-vtable 0x009f9b98)
};

using AllocateCoreModelFn = ResourceCoreModel* (*)(std::uint32_t size,
                                                   std::uint32_t align,
                                                   void* user_data);
using ConstructCoreModelFn = ResourceCoreModel* (*)(ResourceCoreModel* model,
                                                    std::uint32_t construct_virtual_base,
                                                    void* user_data);
using ConstructNameHandleFn = std::int32_t* (*)(std::int32_t& handle_out,
                                                const char* name,
                                                void* user_data);
using SetCoreModelHandleFn = void (*)(ResourceCoreModel* model,
                                      const std::int32_t* handle,
                                      void* user_data);
using RemoveResourceHandleFn = void (*)(ResourceManager& manager,
                                        std::int32_t handle,
                                        void* user_data);
using AllocateCoreTagFn = ResourceCoreTagObject* (*)(std::size_t bytes, void* user_data);
using AttachViewModelFn = void (*)(ResourceCoreView* view,
                                   ResourceCoreModel* subject_model,
                                   void* user_data);
using AllocateCoreAnimatorFn = ResourceCoreAnimator* (*)(std::uint32_t size,
                                                         std::uint32_t align,
                                                         void* user_data);
using ConstructCoreAnimatorFn = ResourceCoreAnimator* (*)(ResourceCoreAnimator* animator,
                                                          std::uint32_t unused,
                                                          void* user_data);
using CreateCoreRecordFn = SlotRefObject** (*)(ResourceCoreAnimator& animator,
                                               SlotRefObject** out_slot,
                                               void* user_data);
using AssignCoreRecordIndexFn = void (*)(ResourceRecord& record,
                                         const std::int32_t* source_handle,
                                         void* user_data);
using QueryCoreBoundsFn = bool (*)(const ResourceCoreModel* subject_model,
                                   Vec3& out_extents,
                                   Vec3& out_center,
                                   std::uint32_t flag,
                                   void* user_data);
using SqrtFloatFn = float (*)(float value, void* user_data);
using SqrtDoubleFn = double (*)(double value, void* user_data);
using BuildMatrixBasisFn = void (*)(Matrix3x4& matrix,
                                    const Vec3& forward,
                                    const Vec3& up,
                                    void* user_data);

/// Explicit hooks for initialize_resource_core (VA 0x440120,
/// Decomp/native/resource_initialize_core.S). No global mutable state.
struct ResourceCoreInitializeHooks {
    AllocateCoreModelFn allocate_model = nullptr;                    // VA 0x442bd0 (0x94, 0x94)
    ConstructCoreModelFn construct_model = nullptr;                  // VA 0x423b70
    DestroyVirtualBaseFn destroy_virtual_base = nullptr;             // VirtualRefBase dtor(1)
    ConstructNameHandleFn construct_model_name_handle = nullptr;     // VA 0x418460
    ConstructNameHandleFn construct_animation_name_handle = nullptr; // VA 0x418790
    SetCoreModelHandleFn set_model_handle = nullptr;                 // VA 0x43f140
    GetResourceSingletonFn get_model_manager = nullptr;              // VA 0x417420
    GetResourceSingletonFn get_animation_manager = nullptr;          // VA 0x4174b0
    RemoveResourceHandleFn remove_model_handle = nullptr;            // VA 0x41c090
    RemoveResourceHandleFn remove_animation_handle = nullptr;        // VA 0x41c090
    AllocateCoreTagFn allocate_tag_object = nullptr;                 // operator new(4)
    AttachViewModelFn attach_view_model = nullptr;                   // VA 0x457bb0
    AllocateCoreAnimatorFn allocate_animator = nullptr;              // VA 0x442bd0 (0x20, 0x20)
    ConstructCoreAnimatorFn construct_animator = nullptr;            // VA 0x43f0e0
    CreateCoreRecordFn create_record = nullptr;                      // VA 0x4427e0
    AssignCoreRecordIndexFn assign_record_index = nullptr;           // VA 0x43f070
    QueryCoreBoundsFn query_bounds = nullptr;                        // [0xc0d408] vtable +0x40
    SqrtFloatFn sqrt_float = nullptr;                                // VA 0x426d60
    SqrtDoubleFn sqrt_double = nullptr;                              // VA 0x8f8d60
    BuildMatrixBasisFn build_matrix_basis = nullptr;                 // VA 0x4582a0

    ResourceObjectConstructHooks model_construct_hooks{};
    ResourceNameHandleConstructHooks model_name_hooks{};
    ResourceNameHandleConstructHooks animation_name_hooks{};
    ResourceHandleRemoveHooks model_remove_hooks{};
    ResourceHandleRemoveHooks animation_remove_hooks{};
    ResourceRecordCreateHooks record_create_hooks{};
    ResourceIndexAssignHooks animation_index_hooks{};

    const char* primary_model_name = nullptr;     // original literal VA 0x009f9b80
    const char* default_model_name = nullptr;     // original literal VA 0x009f9a24
    const char* default_animation_name = nullptr; // original literal VA 0x009f9a38
    Vec3 camera_offset{};                         // original globals 0x00c00b2c..0x00c00b34
    float bounds_radius_scale = kResourceCoreBoundsRadiusScale;
    float min_far_clip = kResourceCoreMinFarClip;
    void* user_data = nullptr;
};

/// Initializes the primary/subject models, optional animation controller/record,
/// and camera framing for the core resource view (original VA 0x440120,
/// Decomp/native/resource_initialize_core.S).
void initialize_resource_core(ResourceCoreState& state,
                              const ResourceCoreInitializeHooks& hooks = {});

/// Portable ref-counted file handle returned by VFS open during load_script_resource
/// (original VA 0x453150, Decomp/native/script_resource_load.S).
struct ScriptFileHandle {
    std::uint32_t vtable_address = 0; // original +0x00
    std::uint32_t ref_count = 0;      // original +0x04
};

/// Portable script resource object populated by load_script_resource
/// (original VA 0x453150, vtable 0x9FA538 slot +0x14).
struct ScriptResource {
    std::uint8_t* data = nullptr; // original +0x1c (size + 1 bytes allocated)
    std::uint32_t size = 0;       // original +0x20 (incremented by 1 for non-\x1bLua text)
};

using FormatScriptPathFn = int (*)(char* buffer,
                                   std::size_t capacity,
                                   const char* format,
                                   const char* name,
                                   const char* extension,
                                   void* user_data);
using ScriptVfsExistsFn = bool (*)(const char* path, void* user_data);
using ScriptVfsOpenFn = void (*)(ScriptFileHandle** out_handle,
                                 const char* path,
                                 std::uint32_t mode,
                                 void* user_data);
using ScriptFileIsOpenFn = bool (*)(ScriptFileHandle* handle, void* user_data);
using ScriptFileSizeFn = std::uint32_t (*)(ScriptFileHandle* handle, void* user_data);
using ScriptFileReadFn = std::uint32_t (*)(ScriptFileHandle* handle,
                                           std::uint8_t* destination,
                                           std::uint32_t count,
                                           void* user_data);
using ScriptFileDestroyFn = void (*)(ScriptFileHandle* handle,
                                     std::uint32_t delete_flag,
                                     void* user_data);
using ScriptBufferAllocateFn = std::uint8_t* (*)(std::uint32_t byte_count, void* user_data);

/// Explicit hooks for load_script_resource (VA 0x453150,
/// Decomp/native/script_resource_load.S).
struct ScriptResourceLoadHooks {
    FormatScriptPathFn format_path = nullptr;        // VA 0x452ca0
    ScriptVfsExistsFn vfs_exists = nullptr;          // [0xc0d414] vtable +0x18
    ScriptVfsOpenFn vfs_open = nullptr;              // [0xc0d414] vtable +0x04
    ScriptFileIsOpenFn file_is_open = nullptr;       // handle vtable +0x04
    ScriptFileSizeFn file_size = nullptr;            // handle vtable +0x18
    ScriptFileReadFn file_read = nullptr;            // handle vtable +0x08
    ScriptFileDestroyFn file_destroy = nullptr;      // handle vtable +0x00 (flag 1)
    ScriptBufferAllocateFn allocate_buffer = nullptr; // VA 0x8f87c8
    const char* primary_format = kScriptResourcePrimaryPathFormat;
    const char* fallback_format = kScriptResourceFallbackPathFormat;
    const char* extension = kScriptResourceDefaultExtension;
    void* user_data = nullptr;
};

/// Loads a Lua bytecode or text script resource from VFS (original VA 0x453150,
/// Decomp/native/script_resource_load.S): tries `scripts/%s.%s` then `%s.%s`
/// using extension `"luac"` (returning false without modifying `resource` if
/// neither exists), opens mode 1, allocates `size + 1` bytes, reads exact size,
/// appends a NUL byte and increments `resource.size` unless the payload starts
/// with the 4-byte `\x1bLua` bytecode signature, and decrements/destroys the
/// file handle reference count.
bool load_script_resource(ScriptResource& resource,
                          const char* name,
                          const ScriptResourceLoadHooks& hooks = {});

} // namespace rr::recovered::resource
