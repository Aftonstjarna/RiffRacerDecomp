#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer first-party worker
// thread lifecycle, application/embedded/state construction, resource handle &
// async state-machine management, request handoff, slot/record/reference
// lifecycle, queue dispatch, stop/prepare cleanup pipeline, and worker-view
// construction, release, reference-vector storage, and priority sort/heap/pivot
// operations:
//   - worker-resource-name-handle-construct (VA 0x418010, RVA 0x18010, source-1710)
//   - worker-pair-vector-reallocate         (VA 0x41C5E0, RVA 0x1C5E0, source-1982)
//   - worker-record12-reallocate            (VA 0x41DA10, RVA 0x1DA10, source-1984)
//   - record12-default-initialize           (VA 0x41DB10, RVA 0x1DB10, source-534)
//   - worker-record12-range-destroy         (VA 0x41DB40, RVA 0x1DB40, source-2020)
//   - worker-record12-destroy-one           (VA 0x41DDE0, RVA 0x1DDE0, source-1964)
//   - worker-view-release                   (VA 0x421E00, RVA 0x21E00, source-2216)
//   - worker-state-construct                (VA 0x4242E0, RVA 0x242E0, source-410)
//   - record12-vector-reallocate            (VA 0x429B50, RVA 0x29B50, source-1949)
//   - record12-vector-ensure-spare          (VA 0x429BE0, RVA 0x29BE0, source-1948)
//   - record12-copy-range                   (VA 0x42BB40, RVA 0x2BB40, source-967)
//   - worker-view-pivot-order               (VA 0x42C5C0, RVA 0x2C5C0, source-1553)
//   - worker-view-heap-prepare              (VA 0x42C7D0, RVA 0x2C7D0, source-1549)
//   - worker-view-heap-finish               (VA 0x42C8C0, RVA 0x2C8C0, source-1546)
//   - worker-view-pointer-small-sort        (VA 0x42C920, RVA 0x2C920, source-1535)
//   - worker-view-heap-sift                 (VA 0x42C9D0, RVA 0x2C9D0, source-1547)
//   - worker-view-heap-push                 (VA 0x42CA50, RVA 0x2CA50, source-1542)
//   - record12-zero-initialize              (VA 0x437ED0, RVA 0x37ED0, source-554)
//   - record12-range-copy-construct         (VA 0x437FE0, RVA 0x37FE0, source-639)
//   - record12-copy-assign-range            (VA 0x43E7A0, RVA 0x3E7A0, source-595)
//   - nested-vector12-range-assign          (VA 0x43E7D0, RVA 0x3E7D0, source-742)
//   - worker-reference-vector-storage-release (VA 0x43ED80, RVA 0x3ED80, source-2223)
//   - worker-view-pointer-range-destroy     (VA 0x43EE20, RVA 0x3EE20, source-1525)
//   - worker-view-pointer-vector-reallocate (VA 0x43EE60, RVA 0x3EE60, source-1981)
//   - worker-ref-pointer-range-copy         (VA 0x43F030, RVA 0x3F030, source-1509)
//   - worker-resource-handle-set            (VA 0x43F140, RVA 0x3F140, source-1903)
//   - worker-view-construct                 (VA 0x454790, RVA 0x54790, source-2205)
//   - worker-empty-string-construct         (VA 0x4571B0, RVA 0x571B0, source-1508)
//   - worker-embedded-construct             (VA 0x482BC0, RVA 0x82BC0, source-2000)
//   - worker-delete                         (VA 0x48DB80, RVA 0x8DB80, source-240)
//   - worker-destroy                        (VA 0x48DBB0, RVA 0x8DBB0, source-238)
//   - worker-start                          (VA 0x48DBC0, RVA 0x8DBC0, source-242)
//   - worker-dispatch                       (VA 0x48DC50, RVA 0x8DC50, source-237)
//   - worker-record-reset                   (VA 0x4909E0, RVA 0x909E0, source-1164)
//   - worker-slot-reset                     (VA 0x490D30, RVA 0x90D30, source-1147)
//   - nested-record-pair-copy               (VA 0x490E70, RVA 0x90E70, source-504)
//   - worker-collect-slot                   (VA 0x492610, RVA 0x92610, source-1988)
//   - worker-flush-slot                     (VA 0x492730, RVA 0x92730, source-1996)
//   - worker-stop-cleanup                   (VA 0x498E00, RVA 0x98E00, source-2013)
//   - worker-prepare-cleanup                (VA 0x498F50, RVA 0x98F50, source-2005)
//   - worker-queue-record-dispatch          (VA 0x499120, RVA 0x99120, source-1243)
//   - worker-reference-range-clear          (VA 0x499710, RVA 0x99710, source-1163)
//   - worker-record-range-clear             (VA 0x49A940, RVA 0x9A940, source-1125)
//   - worker-request                        (VA 0x4A1870, RVA 0xA1870, source-247)
//   - worker-byte-vector-ensure-spare       (VA 0x519D50, RVA 0x119D50, source-1216)
//   - worker-byte-vector-reallocate         (VA 0x51A450, RVA 0x11A450, source-1910)
//   - worker-record40-reallocate            (VA 0x51FC10, RVA 0x11FC10, source-1951)
//   - worker-record56-reallocate            (VA 0x51FD40, RVA 0x11FD40, source-1969)
//   - worker-record64-reallocate            (VA 0x51FE60, RVA 0x11FE60, worker_record64_reallocate.S)
//   - worker-record84-reallocate            (VA 0x51FF50, RVA 0x11FF50, source-1947)
//   - worker-record32-reallocate            (VA 0x520080, RVA 0x120080, source-1916)
//   - worker-reserve-record-vectors         (VA 0x51DB50, RVA 0x11DB50, worker_reserve_record_vectors.S)
//   - worker-pair-copy-construct-range      (VA 0x41C7C0, RVA 0x1C7C0, worker_pair_copy_construct_range.S)
//   - worker-pair-vector-construct          (VA 0x42BFD0, RVA 0x2BFD0, worker_pair_vector_construct.S)
//   - worker-pointer-ensure-spare           (VA 0x429CE0, RVA 0x29CE0, worker_pointer_ensure_spare.S)
//   - worker-pointer-vector-append          (VA 0x42C2A0, RVA 0x2C2A0, worker_pointer_vector_append.S)
//   - worker-quad-vector-reserve            (VA 0x440CC0, RVA 0x40CC0, worker_quad_vector_reserve.S)
//   - worker-resource-parameter-update      (VA 0x4248E0, RVA 0x248E0, worker_resource_parameter_update.S)
//   - worker-view-initialize                (VA 0x421E50, RVA 0x21E50, worker_view_initialize.S)
//   - application-worker-construct          (VA 0x43F310, RVA 0x3F310, application_worker_construct.S)
//   - application-worker-initialize-singleton (VA 0x5280B0, RVA 0x1270B0, application_worker_initialize_singleton.S)
//   - application-worker-stop               (VA 0x491F50, RVA 0x91F50, application_worker_stop.S)
//   - worker-record40-range-transfer        (VA 0x520A60, RVA 0x120A60, source-1341)
//   - record56-range-transfer               (VA 0x520AD0, RVA 0x120AD0, source-1332)
//   - worker-record64-range-construct       (VA 0x520B60, RVA 0x120B60, source-1325)
//   - worker-record84-move-range            (VA 0x520BB0, RVA 0x120BB0, source-1318)
//   - record32-copy-construct-range         (VA 0x520C40, RVA 0x120C40, source-736)
//   - worker-thread-create                  (VA 0x528120, RVA 0x127120, source-1972)
//   - worker-resource-state-update          (VA 0x59EFD0, RVA 0x19DFD0, source-1712)
//   - record12-capacity-growth              (VA 0x5A95F0, RVA 0x1A95F0, source-1051)
//   - worker-byte-vector-append             (VA 0x5C20E0, RVA 0x1C20E0, source-1210)
//   - worker-narrow-range-replace           (VA 0x5C2140, RVA 0x1C2140, source-1292)
//   - worker-string-compose                 (VA 0x5C21D0, RVA 0x1C21D0, source-1268)
//   - worker-frame-step                     (VA 0x492860, RVA 0x92860, worker_frame_step.S)
//   - worker-queue                          (VA 0x528930, RVA 0x127930, worker_queue.S)
//   - worker-thread-create-b                (VA 0x5A1850, RVA 0x1A0850, worker_thread_create_b.S)
//   - worker-wide-service-action            (VA 0x44F5B0, RVA 0x4F5B0, worker_wide_service_action.S)
//   - record12-vector-append                (VA 0x4295D0, RVA 0x295D0, record12_vector_append.S)
//   - record68-reallocate                   (VA 0x509DC0, RVA 0x109DC0, record68_reallocate.S)
//   - request-buffers-ensure-capacity       (VA 0x509BE0, RVA 0x109BE0, request_buffers_ensure_capacity.S)
//   - request-resource-prepare              (VA 0x528D10, RVA 0x127D10, request_resource_prepare.S)
//   - resize-resources                      (VA 0x528F80, RVA 0x127F80, resize_resources.S)
//   - request-cleanup                       (VA 0x4A1BC0, RVA 0xA1BC0, request_cleanup.S)
//   - request-dispatch                      (VA 0x4A1900, RVA 0xA1900, request_dispatch.S)
//   - worker-record12-copy-construct-range  (VA 0x41DCB0, RVA 0x1DCB0, worker_record12_copy_construct_range.S)
//   - worker-view-pointer-sort              (VA 0x42C310, RVA 0x2C310, worker_view_pointer_sort.S)
//   - worker-view-resource-construct        (VA 0x4571F0, RVA 0x571F0, worker_view_resource_construct.S)
//   - worker-resource-initialize            (VA 0x43FD90, RVA 0x3FD90, worker_resource_initialize.S)
//   - worker-initialize-resources           (VA 0x43F480, RVA 0x3F480, worker_initialize_resources.S)
//   - worker-frame-update                   (VA 0x4987C0, RVA 0x987C0, worker_frame_update.S)
//   - worker-frame-reset-buffers            (VA 0x498C20, RVA 0x98C20, worker_frame_update.S)
//   - application-worker                    (VA 0x5282E0, RVA 0x1272E0, application_worker.S)
//   - narrow-record40-range-destroy         (VA 0x507F60, RVA 0x107F60, narrow_record40_range_destroy.S)
//
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::worker {

// Verified 32-bit Game.exe constants and layout offsets (image base 0x400000).
inline constexpr std::uint32_t kWaitInfinite = 0xffffffffu;
inline constexpr std::uint32_t kInvalidThreadHandle = 0xffffffffu;
inline constexpr std::uint32_t kCreateSuspendedFlag = 4u;
inline constexpr std::uint32_t kUnitFloatBits = 0x3f800000u;
inline constexpr std::uint32_t kWorkerBaseVtable = 0x009fbe20u;
inline constexpr std::uint32_t kAppWorkerOuterVtable = 0x009fe654u;
inline constexpr std::uint32_t kAppWorkerInnerVtable = 0x009fe644u;
inline constexpr std::uint32_t kWorkerEmbeddedVtable = 0x009fb588u;
inline constexpr std::uint32_t kWorkerResourceListVtable = 0x00a05a40u;
inline constexpr std::uint32_t kSecondaryWorkerThreadVtable = 0x00a05a8cu;
inline constexpr std::uint32_t kSecondaryWorkerSpinCount = 0x80001000u;
inline constexpr std::uint32_t kMessageBoxIconError = 0x00000010u;
inline constexpr float kWorkerFrameStepDivisorMs = 1000.0f; // rodata 0xa0680c
inline constexpr std::uint32_t kWorkerFrameStepDoneState = 4u;
inline constexpr std::uint32_t kRequestRecord68MaxCapacity = 0x03c3c3c3u;
inline constexpr std::uint32_t kRequestBufferMinRecord68 = 0x400u;
inline constexpr std::uint32_t kRequestBufferMinSecondaryU32 = 0x1000u;
inline constexpr std::uint32_t kRequestBufferMinPrimaryU32 = 0x200u;
inline constexpr std::uint32_t kRequestTextureEntryMaxCapacity = 0x0cccccccu;
inline constexpr std::uint32_t kRequestResourceMinRecords40Primary = 0x4000u;
inline constexpr std::uint32_t kRequestResourceMinU32 = 0x4000u;
inline constexpr std::uint32_t kRequestResourceMinRecords40Secondary = 0x40u;
inline constexpr std::uint32_t kRequestTextureUsageRenderTarget = 1u;
inline constexpr std::uint32_t kRequestTextureFormatA8R8G8B8 = 0x15u;
inline constexpr std::uint32_t kRequestTexturePoolDefault = 0u;
inline constexpr float kRequestDispatchCase5Scale1 = 0.5f;       // rodata 0xa06508
inline constexpr float kRequestDispatchCase5ScaleDefault = 1.0f; // rodata 0xa06558
inline constexpr float kRequestDispatchCase5Scale3 = 2.0f;       // rodata 0xa06618
inline constexpr std::uint32_t kRequestDispatchSamplerStageCount = 16u;
inline constexpr std::uint32_t kWorkerViewDefaultVbtableAddr = 0x009fa5a0u;
inline constexpr std::uint32_t kWorkerViewVirtualBaseInitVtable = 0x00ba20bcu;
inline constexpr std::uint32_t kWorkerViewVirtualVtable = 0x009fa59cu;
inline constexpr float kWorkerViewNearPlane = 0.1f;          // 0x3dcccccd
inline constexpr float kWorkerViewFarPlane = 800.0f;         // 0x44480000
inline constexpr float kWorkerViewDefaultFov = 60.0f;        // 0x42700000
inline constexpr float kWorkerViewHalfFovAngle = 0.52359879f; // 0x3f060a92
inline constexpr float kWorkerViewAspect4x3 = 4.0f / 3.0f;   // 0x3faaaaab
inline constexpr float kWorkerViewAspect16x9 = 16.0f / 9.0f; // 0x3fe38e39
inline constexpr std::uint32_t kWorkerViewVectorMaxCapacity = 0x3fffffffu;
inline constexpr std::uint32_t kWorkerPairVectorMaxCapacity = 0x1fffffffu;
inline constexpr std::uint32_t kWorkerRecord12VectorMaxCapacity = 0x15555555u;
inline constexpr std::uint32_t kWorkerRecord32VectorMaxCapacity = 0x07ffffffu;
inline constexpr std::uint32_t kWorkerRecord40VectorMaxCapacity = 0x06666666u;
inline constexpr std::uint32_t kWorkerRecord56VectorMaxCapacity = 0x04924924u;
inline constexpr std::uint32_t kWorkerRecord64VectorMaxCapacity = 0x03ffffffu;
inline constexpr std::uint32_t kWorkerRecord84VectorMaxCapacity = 0x030c30c3u;
inline constexpr std::uint32_t kWorkerU16VectorMaxCapacity = 0x7fffffffu;
inline constexpr std::uint32_t kWorkerPointerVectorMaxCapacity = 0x3fffffffu;
inline constexpr std::uint32_t kWorkerPairVectorInitialReserve = 0x10u;
inline constexpr std::uint32_t kWorkerRecordBucketCount = 4u;
inline constexpr std::uint32_t kApplicationWorkerSubVtable = 0x009f9b98u;
inline constexpr std::uint32_t kWorkerStopRequestCode = 6u;
inline constexpr const char* kWorkerVectorTooLongMessage = "vector<T> too long";
inline constexpr std::size_t kWorkerViewSortKeyOffset = 0x188u;
inline constexpr std::uint8_t kRecordResetByte600 = 0x80u;
inline constexpr std::uint32_t kWorkerSlotCount = 2u;
inline constexpr std::uint32_t kWorkerRingCount = 3u;
inline constexpr std::uint32_t kWorkerSlotTripleCount = 8u;
inline constexpr std::uint32_t kWorkerQueueVectorCount = 3u;

// Observed 32-bit Game.exe offsets on the global worker thread state (0xbfcc44).
inline constexpr std::uint32_t kThreadStateRequestActiveOffset = 0x050u;
inline constexpr std::uint32_t kThreadStateWorkEventsOffset = 0x458u;
inline constexpr std::uint32_t kThreadStateCompletionEventsOffset = 0x460u;
inline constexpr std::uint32_t kThreadStatePublishedSlotsOffset = 0x468u;
inline constexpr std::uint32_t kThreadStateSelectedOffset = 0x488u;
inline constexpr std::uint32_t kThreadStateResultsOffset = 0x4d0u;
inline constexpr std::uint32_t kThreadStateShuttingDownOffset = 0xba0u;
inline constexpr std::uint32_t kThreadStatePendingRequestOffset = 0xba4u;
inline constexpr std::uint32_t kThreadStateRequestResultOffset = 0xba8u;

// Observed 32-bit Game.exe offsets on the worker queue/cleanup context.
inline constexpr std::uint32_t kQueueCtxFlushCountOffset = 0x0028u;
inline constexpr std::uint32_t kQueueCtxCursor30Offset = 0x0030u;
inline constexpr std::uint32_t kQueueCtxRetainedRecordsOffset = 0x0060u;
inline constexpr std::uint32_t kQueueCtxQueueVectorsOffset = 0x0078u;
inline constexpr std::uint32_t kQueueCtxThreadHandleOffset = 0x00b4u;
inline constexpr std::uint32_t kQueueCtxEventC0Offset = 0x00c0u;
inline constexpr std::uint32_t kQueueCtxStopRequestedOffset = 0x00d0u;
inline constexpr std::uint32_t kQueueCtxActiveOffset = 0x00d1u;
inline constexpr std::uint32_t kQueueCtxRecycledOffset = 0x2938u;
inline constexpr std::uint32_t kQueueCtxSlotsOffset = 0x2944u;
inline constexpr std::uint32_t kQueueCtxSlotStride = 0x01acu;
inline constexpr std::uint32_t kQueueCtxSlotFlushOffset = 0x0091u;
inline constexpr std::uint32_t kQueueCtxTextBuffersOffset = 0x2c9cu;
inline constexpr std::uint32_t kQueueCtxCurrentSlotOffset = 0x2cccu;
inline constexpr std::uint32_t kQueueCtxSlotIndexOffset = 0x2cd0u;
inline constexpr std::uint32_t kQueueCtxClockIndexOffset = 0x2cd4u;
inline constexpr std::uint32_t kQueueCtxRecordIndexOffset = 0x2cd8u;
inline constexpr std::uint32_t kQueueCtxCleaningOffset = 0x2d10u;
inline constexpr std::uint32_t kQueueCtxFlag1Offset = 0x2d11u;
inline constexpr std::uint32_t kQueueCtxFlag2Offset = 0x2d12u;

struct WorkerReleaseOwner;
struct WorkerRecord;
struct WorkerSlot;
struct WorkerQueueContext;
struct WorkerThreadState;
struct WorkerClock;
struct WorkerResourceEntry;
struct WorkerResourceRegistry;

/// Reference-counted virtual-base owner reached via a vbtable displacement.
struct WorkerReleaseOwner {
    void (*release)(WorkerReleaseOwner* owner, int flags, void* user_data) = nullptr;
    void* release_user_data = nullptr;
    std::uint32_t references = 0;
};

/// Optional explicit hook overriding virtual-base owner release dispatch.
struct WorkerReleaseHooks {
    void (*release_owner)(WorkerReleaseOwner* owner, int flags, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Object with vbtable pointer at offset +0 (used by 24-byte retained worker records,
/// VAs 0x49a940, 0x492730, 0x498f50). vbtable[1] holds the signed byte offset from
/// the object address to its WorkerReleaseOwner.
struct WorkerVb0Object {
    const std::ptrdiff_t* vbtable = nullptr;
};

/// Object with vbtable pointer after a 4-byte prefix (original 32-bit offset +4;
/// used by worker reference ranges at VA 0x499710 and stop-cleanup resources at
/// VA 0x498e00). vbtable[1] holds the signed byte offset from `&vbtable` to its
/// WorkerReleaseOwner.
struct WorkerVb4Object {
    std::uint32_t header = 0;
    const std::ptrdiff_t* vbtable = nullptr;
};

/// Portable representation of the 24-byte retained worker record (VA 0x49a940).
struct RetainedWorkerRecord {
    WorkerVb0Object* object = nullptr;
    std::uint32_t payload[5]{};
};

/// Range of retained worker records cleared by clear_record_range (VA 0x49a940).
struct WorkerRecordRange {
    RetainedWorkerRecord* begin = nullptr;
    RetainedWorkerRecord* end = nullptr;
};

/// Range of vbtable(+4) reference-counted pointers cleared by clear_reference_range
/// (VA 0x499710).
struct WorkerReferenceRange {
    WorkerVb4Object** begin = nullptr;
    WorkerVb4Object** end = nullptr;
    WorkerVb4Object** capacity_end = nullptr;
};

/// Portable representation of the worker record reset by reset_worker_record
/// (VA 0x4909e0, original offsets +0x1c..+0x600).
struct WorkerRecord {
    std::uint8_t unknown_000[0x1c]{};
    std::uint32_t start_1 = 0;      // original +0x1c
    std::uint32_t current_1 = 0;    // original +0x20
    std::uint32_t unknown_024 = 0;
    std::uint32_t start_2 = 0;      // original +0x28
    std::uint32_t current_2 = 0;    // original +0x2c
    std::uint32_t unknown_030 = 0;
    WorkerReferenceRange references{}; // original +0x34..+0x3f
    std::uint32_t start_3 = 0;      // original +0x40
    std::uint32_t current_3 = 0;    // original +0x44
    std::uint32_t unknown_048 = 0;
    std::uint32_t start_4 = 0;      // original +0x4c
    std::uint32_t current_4 = 0;    // original +0x50
    std::uint32_t unknown_054 = 0;
    std::uint32_t start_5 = 0;      // original +0x58
    std::uint32_t current_5 = 0;    // original +0x5c
    std::uint32_t unknown_060 = 0;
    std::uint32_t start_6 = 0;      // original +0x64
    std::uint32_t current_6 = 0;    // original +0x68
    std::uint8_t unknown_06c[0x220]{};
    std::uint32_t cleared_28c[4]{}; // original +0x28c..+0x29b
    std::uint8_t cleared_29c = 0;   // original +0x29c
    std::uint8_t unknown_29d[0x353]{};
    std::uint32_t value_5f0 = 0;    // original +0x5f0 (reset to 0x3f800000)
    std::uint32_t cleared_5f4 = 0;  // original +0x5f4
    std::uint16_t cleared_5f8 = 0;  // original +0x5f8
    std::uint8_t unknown_5fa[6]{};
    std::uint8_t value_600 = 0;     // original +0x600 (reset to 0x80)
};

/// Vector of WorkerRecord* pointers (slot record list at slot+0x00 and recycled pool
/// at ctx+0x2938).
struct WorkerPointerVector {
    WorkerRecord** begin = nullptr;
    WorkerRecord** end = nullptr;
    WorkerRecord** capacity = nullptr;
};

/// One of the seven remaining {begin, current, limit} triples in WorkerSlot (indices 1..7).
/// Reuses the canonical 3-word VectorHeader32 layout from common/types.hpp.
using WorkerSlotTriple = VectorHeader32;

/// Portable representation of the 0x1ac-byte WorkerSlot (VAs 0x490d30, 0x492610,
/// 0x492730, 0x498f50).
/// Note: in the 32-bit binary, `state[9]` at +0x90..+0x93 contains `state_90`,
/// `flush` (+0x91 / mark_slot), `flag1` (+0x92), and `flag2` (+0x93); resetting
/// the slot clears all twelve state words including those four bytes.
struct WorkerSlot {
    WorkerPointerVector record_ptrs{};                    // original +0x00..+0x0b (triple 0)
    WorkerSlotTriple extra_records[kWorkerSlotTripleCount - 1]{}; // original +0x0c..+0x5f (triples 1..7)
    std::uint32_t unit_bits[3]{};                         // original +0x60..+0x6b (reset to 0x3f800000)
    std::uint32_t state_prefix[9]{};                      // original +0x6c..+0x8f (state[0..8])
    std::uint8_t state_90 = 0;                            // original +0x90 (state[9] byte 0)
    std::uint8_t flush = 0;                               // original +0x91 (state[9] byte 1 / mark_slot)
    std::uint8_t flag1 = 0;                               // original +0x92 (state[9] byte 2)
    std::uint8_t flag2 = 0;                               // original +0x93 (state[9] byte 3)
    std::uint32_t state_suffix[2]{};                      // original +0x94..+0x9b (state[10..11])
    std::uint8_t unknown_09c[0x100]{};                    // original +0x9c..+0x19b (untouched by reset)
    std::uint32_t tail_19c = 0;                           // original +0x19c
    std::uint32_t tail_1a0 = 0;                           // original +0x1a0
    std::uint8_t flag_1a4 = 0;                            // original +0x1a4
    std::uint8_t padding_1a5[3]{};                        // original +0x1a5..+0x1a7 (untouched by reset)
    std::uint32_t tail_1a8 = 0;                           // original +0x1a8
};

/// 12-byte queue dispatch record (VA 0x499120).
struct WorkerQueueRecord {
    std::uint32_t first = 0;
    std::uint32_t second = 0;
    char* text = nullptr;
};

/// Vector of dispatched queue records (original +0x78 + vector_index * 12).
struct WorkerQueueRecordVector {
    WorkerQueueRecord* begin = nullptr;
    WorkerQueueRecord* end = nullptr;
    WorkerQueueRecord* capacity_end = nullptr;
};

/// Ring text buffer (original +0x2c9c + buffer_index * 12; `+0x2ca0 + index*12` is `used`).
struct WorkerTextBuffer {
    char* data = nullptr;
    std::uint32_t used = 0;
    std::uint32_t unknown = 0;
};

/// Shared synchronization / request / publication state (original global 0xbfcc44,
/// accessed by worker-request VA 0x4a1870, worker-collect-slot VA 0x492610, and
/// worker-flush-slot VA 0x492730).
struct WorkerThreadState {
    std::uint8_t request_active = 0;                     // original +0x050
    std::uint32_t work_events[kWorkerSlotCount]{};       // original +0x458
    std::uint32_t completion_events[kWorkerSlotCount]{}; // original +0x460
    WorkerSlot* published_slots[kWorkerSlotCount]{};     // original +0x468
    std::uint32_t selected = 0;                          // original +0x488
    std::uint32_t results[kWorkerSlotCount]{};           // original +0x4d0
    std::uint8_t shutting_down = 0;                      // original +0xba0 (also skip_wait)
    void* pending_request = nullptr;                     // original +0xba4
    std::uint8_t request_result = 0;                     // original +0xba8
};

/// Frame/ring clock advanced on every flush_slot (VA 0x492730, global 0xbfcc74).
struct WorkerClock {
    void (*advance)(WorkerClock* clock, void* user_data) = nullptr;
    void* advance_user_data = nullptr;
    std::uint32_t index = 0; // original +0x248, cycles modulo 3
};

/// Registered object marked during prepare_cleanup (VA 0x498f50, global 0xbfcc70).
struct WorkerCleanupMarked {
    std::uint8_t mark = 0; // original +0x2b
};

struct WorkerCleanupList {
    WorkerCleanupMarked** begin = nullptr;
    WorkerCleanupMarked** end = nullptr;
};

/// Resource entry processed by stop_cleanup (VA 0x498e00).
struct WorkerResourceEntry {
    std::uint32_t pool_index = 0;
    WorkerVb4Object* reference = nullptr; // original +0x10
};

/// Resource group inside WorkerResourceRegistry (VA 0x498e00).
struct WorkerResourceGroup {
    WorkerResourceEntry** begin = nullptr; // original +0x1b0
    WorkerResourceEntry** end = nullptr;   // original +0x1b4
    std::uint32_t retain = 0;              // original +0x1c0 (nonzero skips group)
};

/// Registry of resource groups lazily created during stop_cleanup (VA 0x498e00).
struct WorkerResourceRegistry {
    WorkerResourceGroup** begin = nullptr;
    WorkerResourceGroup** end = nullptr;
    WorkerResourceGroup** capacity = nullptr;
};

/// Unified worker queue, double-buffered slot, text ring, and cleanup context
/// (VAs 0x492610, 0x492730, 0x498e00, 0x498f50, 0x499120).
struct WorkerQueueContext {
    std::uint32_t flush_count = 0;                                     // original +0x0028
    std::uint32_t cursor30 = 0;                                        // original +0x0030
    std::uint32_t cursor34 = 0;                                        // original +0x0034
    WorkerRecordRange retained_records{};                              // original +0x0060..+0x0067
    WorkerQueueRecordVector queue_vectors[kWorkerQueueVectorCount]{};  // original +0x0078..+0x009b
    std::uint32_t thread_handle = 0;                                   // original +0x00b4
    std::uint32_t event_c0 = 0;                                        // original +0x00c0
    std::uint32_t event_c4 = 0;                                        // original +0x00c4
    std::uint32_t event_c8 = 0;                                        // original +0x00c8
    std::uint32_t saved_cc = 0;                                        // original +0x00cc
    std::uint8_t stop_requested = 0;                                   // original +0x00d0
    std::uint8_t active = 0;                                           // original +0x00d1 (disabled in dispatch)
    WorkerPointerVector recycled{};                                    // original +0x2938..+0x2943
    WorkerSlot slots[kWorkerSlotCount]{};                              // original +0x2944, +0x2af0
    WorkerTextBuffer text_buffers[kWorkerRingCount]{};                 // original +0x2c9c..+0x2cbf
    WorkerSlot* current_slot = nullptr;                                // original +0x2ccc
    std::uint32_t slot_index = 0;                                      // original +0x2cd0 (event_index)
    std::uint32_t clock_index = 0;                                     // original +0x2cd4
    std::uint32_t record_index = 0;                                    // original +0x2cd8 (buffer_index)
    std::uint8_t cleaning = 0;                                         // original +0x2d10
    std::uint8_t flag1 = 0;                                            // original +0x2d11
    std::uint8_t flag2 = 0;                                            // original +0x2d12
    std::uint32_t flags_0c = 0;                                        // original +0x000c
    std::uint32_t frame_result_24 = 0;                                 // original +0x0024
    std::uint32_t frame_state_90 = 0;                                  // original +0x0090
    std::uint32_t last_counter_ms_98 = 0;                              // original +0x0098
    float frame_delta_seconds_9c = 0.0f;                               // original +0x009c
};

/// Explicit OS synchronization hooks for worker_request (VA 0x4a1870).
struct WorkerRequestHooks {
    std::uint32_t (*wait_for_multiple_objects)(std::uint32_t count,
                                               const std::uint32_t* handles,
                                               std::int32_t wait_all,
                                               std::uint32_t timeout_ms,
                                               void* user_data) = nullptr;
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for dispatch_queue_record (VA 0x499120).
struct WorkerDispatchHooks {
    void (*append_queue_record)(WorkerQueueRecordVector* vector,
                                const WorkerQueueRecord* record,
                                void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for collect_slot (VA 0x492610).
/// When reset_record / reset_slot are null, linked reset_worker_record /
/// reset_worker_slot are invoked directly.
struct WorkerCollectHooks {
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr;
    void (*reset_record)(WorkerRecord* record, void* user_data) = nullptr;
    void (*ensure_spare)(WorkerPointerVector* vector, void* user_data) = nullptr;
    void (*reset_slot)(WorkerSlot* slot, void* user_data) = nullptr;
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for flush_slot (VA 0x492730).
struct WorkerFlushHooks {
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    void (*advance_clock)(WorkerClock* clock, void* user_data) = nullptr;
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for prepare_cleanup (VA 0x498f50).
/// When collect / flush overrides are null and thread_state (and clock for flush)
/// are supplied, the linked collect_slot / flush_slot routines are invoked directly.
struct WorkerPrepareCleanupHooks {
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::int32_t (*reset_event)(std::uint32_t handle, void* user_data) = nullptr;
    void (*collect)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    void (*flush)(WorkerQueueContext* ctx, std::uint8_t flag, void* user_data) = nullptr;
    WorkerCleanupList** cleanup_list = nullptr;
    WorkerThreadState* thread_state = nullptr;
    WorkerClock* clock = nullptr;
    WorkerCollectHooks collect_hooks{};
    WorkerFlushHooks flush_hooks{};
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for stop_cleanup (VA 0x498e00).
/// When prepare is null, linked prepare_cleanup is invoked with prepare_hooks.
struct WorkerStopCleanupHooks {
    void (*prepare)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    WorkerResourceRegistry** registry = nullptr;
    WorkerResourceRegistry* (*create_registry)(void* user_data) = nullptr;
    void (*mark_pool_chain)(WorkerResourceEntry* resource, void* user_data) = nullptr;
    WorkerPrepareCleanupHooks prepare_hooks{};
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Synchronous worker request handoff (original VA 0x4A1870, RVA 0xA1870).
/// Returns 0 immediately if shutting_down != 0; otherwise waits for both completion
/// events, publishes payload, clears request_result, sets request_active, resets
/// completion_events[selected], sets work_events[selected], waits for
/// completion_events[selected], clears request_active, and returns request_result.
std::uint8_t worker_request(WorkerThreadState& state,
                            void* payload,
                            const WorkerRequestHooks& hooks = {});

/// Clears a range of 24-byte retained worker records (original VA 0x49A940, RVA 0x9A940).
/// Captures `end` on entry, decrements each non-null object's virtual-base owner
/// refcount (32-bit wraparound) releasing on 0, then sets `end = begin`.
void clear_record_range(WorkerRecordRange& range, const WorkerReleaseHooks& hooks = {});

/// Clears a range of vbtable(+4) reference-counted pointers (original VA 0x499710,
/// RVA 0x99710). Captures `end` on entry, releases entries reaching 0, then sets `end = begin`.
void clear_reference_range(WorkerReferenceRange& range, const WorkerReleaseHooks& hooks = {});

/// Resets a WorkerRecord (original VA 0x4909E0, RVA 0x909E0): resets cursors 1..2,
/// clears references, resets cursors 3..6, clears tail/flag words, sets value_600 = 0x80
/// and value_5f0 = 0x3f800000, and zeroes cleared_28c[0..3] and cleared_29c.
void reset_worker_record(WorkerRecord& record, const WorkerReleaseHooks& hooks = {});

/// Resets a 0x1ac-byte WorkerSlot (original VA 0x490D30, RVA 0x90D30): resets all 8
/// triple cursors to begin, sets unit_bits[0..2] = 0x3f800000, zeroes all 12 state
/// words (including flush/flag1/flag2) and tail fields, preserving unknown_09c and padding_1a5.
void reset_worker_slot(WorkerSlot& slot);

/// Dispatches a queue record into the active ring text buffer and selected queue vector
/// (original VA 0x499120, RVA 0x99120). Returns immediately when ctx.active != 0.
void dispatch_queue_record(WorkerQueueContext& ctx,
                           std::uint32_t first,
                           const char* text,
                           std::uint32_t second,
                           std::uint32_t vector_index,
                           const WorkerDispatchHooks& hooks = {});

/// Collects a worker slot (original VA 0x492610, RVA 0x92610): optionally waits on
/// completion_events[index], returns results[index], selects slots[ctx.slot_index]
/// (re-reading slot_index after wait), resets and recycles all slot records, and resets the slot.
std::uint32_t collect_slot(WorkerQueueContext& ctx,
                           WorkerThreadState& owner,
                           const WorkerCollectHooks& hooks = {});

/// Flushes the current worker slot (original VA 0x492730, RVA 0x92730): copies flags,
/// optionally clears cursors and retained records, publishes current_slot, resets/sets
/// events, advances slot_index (mod 2), clears current_slot, advances clock (mod 3) and
/// invokes advance callback, advances record_index (mod 3), clears text_buffers[record_index].used,
/// and increments flush_count.
void flush_slot(WorkerQueueContext& ctx,
                WorkerThreadState& events,
                WorkerClock& clock,
                std::uint8_t flag,
                const WorkerFlushHooks& hooks = {});

/// Prepares worker cleanup (original VA 0x498F50, RVA 0x98F50): pauses active worker,
/// marks both slots, runs two collect+flush(1) cycles, marks cleanup_list entries,
/// clears retained records and cursors, and conditionally restarts the worker.
void prepare_cleanup(WorkerQueueContext& ctx, const WorkerPrepareCleanupHooks& hooks = {});

/// Stops worker and cleans up non-retained resource groups (original VA 0x498E00,
/// RVA 0x98E00): runs prepare_cleanup, sets cleaning = 1, lazily creates registry,
/// releases eligible resource references and marks pool chains, then clears cleaning = 0.
void stop_cleanup(WorkerQueueContext& ctx, const WorkerStopCleanupHooks& hooks = {});

// ---------------------------------------------------------------------------
// Worker thread base lifecycle, application/embedded/state constructors,
// resource-name handle management, and async resource state-machine update.
// ---------------------------------------------------------------------------

/// Abstract virtual dispatch target for worker_dispatch (VA 0x48DC50, source-237).
/// Mirrors the original three-slot worker vtable (deleting_wrapper, start, run).
class WorkerRunnable {
public:
    virtual ~WorkerRunnable() = default;
    virtual WorkerRunnable* deleting_wrapper(std::uint32_t flags) = 0;
    virtual bool start(bool suspended) = 0;
    virtual std::uint32_t run() = 0;
};

/// Base 16-byte worker thread prefix shared by worker-destroy (VA 0x48DBB0),
/// worker-delete (VA 0x48DB80), worker-start (VA 0x48DBC0), and embedded at +0x08
/// inside ApplicationWorker (VA 0x528120).
struct WorkerThreadBase {
    std::uint32_t vtable = 0;        // original +0x00 (base vtable 0x009fbe20)
    std::uint32_t priority_mode = 0; // original +0x04 (0=low, 1=normal, 2=high, others normal)
    std::uint32_t handle = 0;        // original +0x08
    std::uint32_t thread_id = 0;     // original +0x0c
};
static_assert(sizeof(WorkerThreadBase) == 16u, "WorkerThreadBase size mismatch");
static_assert(offsetof(WorkerThreadBase, handle) == 8u, "WorkerThreadBase handle offset mismatch");

/// Explicit hooks for destroy_worker_thread (VA 0x48DBB0) and delete_worker_thread (VA 0x48DB80).
struct WorkerLifecycleHooks {
    std::int32_t (*close_handle)(std::uint32_t handle, void* user_data) = nullptr;
    void (*delete_storage)(void* object, void* user_data) = nullptr;
    void* user_data = nullptr;
};

using WorkerThreadEntryFn = std::uint32_t (*)(void* argument);

/// Explicit OS/CRT hooks for start_worker_thread (VA 0x48DBC0, source-242).
struct WorkerStartHooks {
    std::uint32_t (*begin_thread)(void* security,
                                  std::uint32_t stack_size,
                                  WorkerThreadEntryFn entry,
                                  void* arglist,
                                  std::uint32_t initflag,
                                  std::uint32_t* thrdaddr,
                                  void* user_data) = nullptr;
    std::int32_t (*set_thread_priority)(std::uint32_t handle,
                                        std::int32_t priority,
                                        void* user_data) = nullptr;
    WorkerThreadEntryFn entry = nullptr;
    void* user_data = nullptr;
};

/// 0x2c-byte application worker constructed and started by create_application_worker
/// (VA 0x528120, RVA 0x127120, source-1972). Fields +0x20, +0x24, and trailing
/// padding are deliberately untouched by construction.
struct ApplicationWorker {
    std::uint32_t outer_vtable = 0;     // +0x00 (0x009fe654)
    std::uint32_t owner = 0;            // +0x04 opaque caller argument
    WorkerThreadBase thread{};          // +0x08..+0x17 (vtable 0x009fbe20 -> 0x009fe644)
    std::uint32_t request_event = 0;    // +0x18
    std::uint32_t completion_event = 0; // +0x1c
    std::uint32_t field_20 = 0;         // +0x20 untouched
    std::uint32_t field_24 = 0;         // +0x24 untouched
    std::uint8_t stop = 0;              // +0x28
    std::uint8_t padding[3]{};          // +0x29..+0x2b untouched
};
static_assert(sizeof(ApplicationWorker) == 0x2cu, "ApplicationWorker size mismatch");
static_assert(offsetof(ApplicationWorker, thread) == 0x08u,
              "ApplicationWorker thread offset mismatch");
static_assert(offsetof(ApplicationWorker, request_event) == 0x18u,
              "ApplicationWorker request_event offset mismatch");
static_assert(offsetof(ApplicationWorker, completion_event) == 0x1cu,
              "ApplicationWorker completion_event offset mismatch");
static_assert(offsetof(ApplicationWorker, stop) == 0x28u,
              "ApplicationWorker stop offset mismatch");

/// Explicit OS/CRT hooks for create_application_worker (VA 0x528120, source-1972).
struct ApplicationWorkerHooks {
    std::uint32_t (*create_event)(void* security,
                                  std::int32_t manual_reset,
                                  std::int32_t initial_state,
                                  const char* name,
                                  void* user_data) = nullptr;
    std::uint32_t (*begin_thread)(void* security,
                                  std::uint32_t stack_size,
                                  WorkerThreadEntryFn entry,
                                  void* arglist,
                                  std::uint32_t initflag,
                                  std::uint32_t* thrdaddr,
                                  void* user_data) = nullptr;
    std::int32_t (*set_thread_priority)(std::uint32_t handle,
                                        std::int32_t priority,
                                        void* user_data) = nullptr;
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr;
    WorkerThreadEntryFn entry = nullptr;
    void* user_data = nullptr;
};

/// 12-byte record entry inside WorkerState (VA 0x4242E0, source-410).
struct WorkerStateRecord {
    std::uint32_t words[3]{};
};

/// 0x234-byte worker state object initialized pairwise by construct_worker_state
/// (VA 0x4242E0, RVA 0x242E0, source-410).
struct WorkerState {
    float values[24]{};               // +0x000: IEEE binary32 0x3f19999a (0.6f)
    std::uint32_t zero_words_a[24]{}; // +0x060
    std::uint32_t zero_words_b[24]{}; // +0x0c0
    std::uint32_t state_words[24]{};  // +0x120: 2u
    std::uint8_t flag_bytes[36]{};    // +0x180
    WorkerStateRecord records[12]{};  // +0x1a4
};
static_assert(sizeof(WorkerState) == 0x234u, "WorkerState size mismatch");
static_assert(offsetof(WorkerState, zero_words_a) == 0x60u, "WorkerState zero_words_a offset");
static_assert(offsetof(WorkerState, zero_words_b) == 0xc0u, "WorkerState zero_words_b offset");
static_assert(offsetof(WorkerState, state_words) == 0x120u, "WorkerState state_words offset");
static_assert(offsetof(WorkerState, flag_bytes) == 0x180u, "WorkerState flag_bytes offset");
static_assert(offsetof(WorkerState, records) == 0x1a4u, "WorkerState records offset");

/// 0x70-byte embedded worker object constructed by construct_worker_embedded
/// (VA 0x482BC0, RVA 0x82BC0, source-2000). Reuses Matrix3x4 from common/types.hpp.
struct WorkerEmbedded {
    std::uint32_t vtable = 0;       // +0x00 (0x009fb588)
    Matrix3x4 transform{};          // +0x04..+0x33 (3x3 identity + zero translation)
    std::uint32_t unknown_34[7]{};  // +0x34..+0x4f
    float unknown_50 = 0.0f;        // +0x50 (10.0f)
    std::uint32_t unknown_54[3]{};  // +0x54..+0x5f
    std::uint16_t flags_60 = 0;     // +0x60 (1; bytes +0x62..+0x63 untouched)
    std::uint16_t untouched_62 = 0; // +0x62..+0x63 preserved across construction
    std::uint32_t unknown_64[3]{};  // +0x64..+0x6f
};
static_assert(sizeof(WorkerEmbedded) == 0x70u, "WorkerEmbedded size mismatch");
static_assert(offsetof(WorkerEmbedded, transform) == 0x04u, "WorkerEmbedded transform offset");
static_assert(offsetof(WorkerEmbedded, unknown_50) == 0x50u, "WorkerEmbedded unknown_50 offset");
static_assert(offsetof(WorkerEmbedded, flags_60) == 0x60u, "WorkerEmbedded flags_60 offset");
static_assert(offsetof(WorkerEmbedded, unknown_64) == 0x64u, "WorkerEmbedded unknown_64 offset");

/// Vector of registered WorkerEmbedded* pointers inside WorkerEmbeddedManager.
struct WorkerEmbeddedVector {
    WorkerEmbedded** begin = nullptr;
    WorkerEmbedded** end = nullptr;
    WorkerEmbedded** capacity_end = nullptr;
};

/// Manager registering WorkerEmbedded instances (original global 0xc0d424).
struct WorkerEmbeddedManager {
    std::uint32_t unknown_00 = 0;
    WorkerEmbeddedVector workers{};
};

/// Explicit hooks for construct_worker_embedded (VA 0x482BC0, source-2000).
struct WorkerEmbeddedHooks {
    WorkerEmbeddedManager* (*get_manager)(void* user_data) = nullptr;
    void (*append_worker)(WorkerEmbeddedVector* vector,
                          WorkerEmbedded* worker,
                          void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// 8-byte record in the worker resource-name manager pool (VAs 0x418010, 0x43F140).
struct WorkerResourceNameRecord {
    std::int32_t pool_offset = 0;
    std::uint32_t references = 0;
};
static_assert(sizeof(WorkerResourceNameRecord) == 8u, "WorkerResourceNameRecord size mismatch");

/// Portable representation of the resource-name manager pool (original singleton +4)
/// used by construct_resource_name_handle (VA 0x418010) and set_worker_resource_handle
/// (VA 0x43F140).
struct WorkerResourceNamePool {
    std::int16_t* index_map = nullptr;                 // handle -> dense record index
    std::int16_t* index_map_end = nullptr;
    std::int16_t* index_map_capacity = nullptr;
    std::int16_t* record_index_map = nullptr;          // dense -> handle
    std::int16_t* record_index_map_end = nullptr;
    std::int16_t* record_index_map_capacity = nullptr;
    std::uint16_t* free_records = nullptr;
    std::uint16_t* free_records_end = nullptr;
    std::uint16_t* free_records_capacity = nullptr;
    WorkerResourceNameRecord* records = nullptr;
    WorkerResourceNameRecord* records_end = nullptr;
    WorkerResourceNameRecord* records_capacity = nullptr;
    std::int16_t live_count = 0;
    std::int16_t max_count = 0;
    std::int16_t high_water = 0;
    std::int16_t free_count = 0;
};

/// 4-byte resource-name handle (VA 0x418010, source-1710; VA 0x43F140, source-1903).
struct WorkerResourceNameHandle {
    std::int32_t index = -1;
};
static_assert(sizeof(WorkerResourceNameHandle) == 4u, "WorkerResourceNameHandle size mismatch");

/// Explicit dependency hooks for construct_resource_name_handle (VA 0x418010, source-1710).
/// Uses InlineNarrowText from common/types.hpp for the normalized temporary string;
/// when capacity >= 16, the first sizeof(void*) bytes of buffer hold the heap pointer.
struct WorkerResourceNameHandleHooks {
    void (*normalize_name)(InlineNarrowText* output, const char* name, void* user_data) = nullptr;
    std::int32_t (*lookup_name)(const char* normalized_name, void* user_data) = nullptr;
    std::int32_t (*insert_name)(const char* normalized_name, void* user_data) = nullptr;
    WorkerResourceNamePool* (*get_pool)(void* user_data) = nullptr;
    void (*release_temporary)(void* heap_pointer, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Resource object owning a resource-name handle at original +0x24 and chain link
/// at original +0x0c (VA 0x43F140, source-1903).
struct WorkerManagedResource {
    std::uint8_t unknown_00[12]{};
    WorkerManagedResource* next = nullptr; // original +0x0c
    std::uint8_t unknown_10[20]{};
    std::int32_t handle = -1;              // original +0x24
};

/// Explicit hooks for set_worker_resource_handle (VA 0x43F140, source-1903).
struct WorkerResourceHandleSetHooks {
    WorkerResourceNamePool* (*get_pool)(void* user_data) = nullptr;
    void (*remove_handle)(WorkerResourceNamePool* pool,
                          std::int32_t handle,
                          void* user_data) = nullptr;
    void (*mark_chain)(WorkerManagedResource* resource, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct AsyncResourceInterface;

/// Virtual interface callbacks for AsyncWorkerResource (VA 0x59EFD0, source-1712).
struct AsyncResourceInterfaceVtable {
    std::int32_t (*query_state)(AsyncResourceInterface* iface, void* user_data) = nullptr;   // slot +0x08
    std::int32_t (*poll_transfer)(AsyncResourceInterface* iface,
                                  std::int32_t arg,
                                  void* user_data) = nullptr;                                // slot +0x20
    std::int32_t (*result_code)(AsyncResourceInterface* iface, void* user_data) = nullptr;   // slot +0x38
};

struct AsyncResourceInterface {
    const AsyncResourceInterfaceVtable* vtable = nullptr;
    void* user_data = nullptr;
};

/// Portable representation of the 0xf4-byte async worker resource updated by
/// update_worker_resource_states (VA 0x59EFD0, source-1712) and completed by
/// commit_worker_resource_result (VA 0x5C1060).
struct AsyncWorkerResource {
    std::uint32_t main_vtable = 0;         // original +0x00
    std::uint32_t unknown_04 = 0;          // original +0x04
    AsyncResourceInterface interface{};    // original +0x08
    std::uint8_t unknown_0c_to_63[0x58]{}; // original +0x0c..+0x63
    std::int32_t state = 0;                // original +0x64 (1 and 2 handled)
    std::uint8_t unknown_68_to_bf[0x58]{}; // original +0x68..+0xbf
    std::uint32_t result_source = 0;       // original +0xc0
    std::uint32_t saved_result = 0;        // original +0xc4
    std::uint8_t unknown_c8_to_cf[8]{};    // original +0xc8..+0xcf
    std::uint8_t completed = 0;            // original +0xd0
    std::uint8_t unknown_d1_to_d3[3]{};    // original +0xd1..+0xd3
    std::int32_t result = 0;               // original +0xd4
    std::uint32_t unknown_d8 = 0;          // original +0xd8
    InlineNarrowText tail_string{};        // original +0xdc..+0xf3
};

/// Dynamic list of AsyncWorkerResource* pointers (original global 0xc0055c, VA 0x59EFD0).
struct AsyncWorkerResourceList {
    std::uint32_t vtable = kWorkerResourceListVtable; // original +0x00
    AsyncWorkerResource** begin = nullptr;            // original +0x04
    AsyncWorkerResource** end = nullptr;              // original +0x08
    AsyncWorkerResource** capacity = nullptr;         // original +0x0c
};

/// Explicit helper hooks for update_worker_resource_states (VA 0x59EFD0, source-1712).
struct WorkerResourceStateUpdateHooks {
    void (*begin_transfer)(AsyncWorkerResource* resource, void* user_data) = nullptr;    // VA 0x5c1790
    void (*continue_transfer)(AsyncWorkerResource* resource, void* user_data) = nullptr; // VA 0x5c1d70
    void* user_data = nullptr;
};

/// Helper reading a C-string view from InlineNarrowText (inline buffer when
/// capacity < 16, stored pointer when capacity >= 16).
const char* narrow_text_c_str(const InlineNarrowText& text);

/// Worker thread virtual dispatch entry (original VA 0x48DC50, RVA 0x8DC50, source-237).
/// Forwards `argument` as a WorkerRunnable* to `run()` and returns its result unchanged.
std::uint32_t worker_dispatch(void* argument);

/// Worker non-deleting destructor body (original VA 0x48DBB0, RVA 0x8DBB0, source-238).
/// Snapshots handle, resets vtable to kWorkerBaseVtable, and calls close_handle;
/// never frees, waits, or clears handle.
void destroy_worker_thread(WorkerThreadBase& worker, const WorkerLifecycleHooks& hooks = {});

/// Worker scalar deleting destructor (original VA 0x48DB80, RVA 0x8DB80, source-240).
/// Snapshots handle, resets vtable to kWorkerBaseVtable, calls close_handle,
/// frees storage if `(flags & 1u) != 0u`, and returns `&worker`.
WorkerThreadBase* delete_worker_thread(WorkerThreadBase& worker,
                                       std::uint32_t flags,
                                       const WorkerLifecycleHooks& hooks = {});

/// Starts a worker thread (original VA 0x48DBC0, RVA 0x8DBC0, source-242).
/// Preserves the original -1 sentinel (0 is treated as success) and priority mapping
/// (0 -> -1, 2 -> +1, others -> 0).
bool start_worker_thread(WorkerThreadBase& worker,
                         bool suspended,
                         const WorkerStartHooks& hooks = {});

/// Constructs and starts an ApplicationWorker (original VA 0x528120, RVA 0x127120,
/// source-1972). Creates completion and request events, spawns the thread passing
/// `&worker.thread`, conditionally sets thread priority, waits on completion_event,
/// and returns `&worker`.
ApplicationWorker* create_application_worker(ApplicationWorker& worker,
                                             std::uint32_t owner_value,
                                             const ApplicationWorkerHooks& hooks = {});

/// Initializes a 0x234-byte WorkerState pairwise (original VA 0x4242E0, RVA 0x242E0,
/// source-410) and returns `&state`.
WorkerState* construct_worker_state(WorkerState& state);

/// Constructs a 0x70-byte WorkerEmbedded (original VA 0x482BC0, RVA 0x82BC0, source-2000),
/// leaving `untouched_62` unmodified, registers `&embedded` in the manager's worker vector,
/// and returns `&embedded`.
WorkerEmbedded* construct_worker_embedded(WorkerEmbedded& embedded,
                                          const WorkerEmbeddedHooks& hooks = {});

/// Constructs a 4-byte WorkerResourceNameHandle (original VA 0x418010, RVA 0x18010,
/// source-1710): sets index = -1; returns early on null/empty name; normalizes,
/// looks up (inserting on any negative result), increments mapped record refcount,
/// releases heap temporary if capacity >= 16, and returns `&handle`.
WorkerResourceNameHandle* construct_resource_name_handle(
    WorkerResourceNameHandle& handle,
    const char* name,
    const WorkerResourceNameHandleHooks& hooks = {});

/// Updates a managed resource's handle (original VA 0x43F140, RVA 0x3F140, source-1903):
/// releases old handle (removing on refcount == 0 with reloaded handle/pool), reloads
/// and assigns new handle, retains new handle if >= 0, and unconditionally calls mark_chain.
void set_worker_resource_handle(WorkerManagedResource& resource,
                                const WorkerResourceNameHandle& source,
                                const WorkerResourceHandleSetHooks& hooks = {});

/// Shared completion block (original VA 0x5C1060, inlined in VA 0x59EFD0):
/// copies result_source to saved_result, sets completed = 1, stores result, resets state = 0.
void commit_worker_resource_result(AsyncWorkerResource& resource, std::int32_t value);

/// Advances a dynamic vector of AsyncWorkerResource* objects through states 1 and 2
/// (original VA 0x59EFD0, RVA 0x19DFD0, source-1712), re-reading begin/end each iteration.
void update_worker_resource_states(AsyncWorkerResourceList& list,
                                   const WorkerResourceStateUpdateHooks& hooks = {});

// ---------------------------------------------------------------------------
// Worker view construction, slot release, reference-counted pointer vector
// storage operations, and signed-priority view-pointer sort/heap/pivot helpers.
// ---------------------------------------------------------------------------

/// Portable representation of the 0xfc-byte WorkerView constructed by
/// construct_worker_view (VA 0x454790, RVA 0x54790, source-2205).
/// Reuses Matrix3x4 from common/types.hpp; untouched_40 and untouched_ed_ef are
/// deliberately preserved across construction.
struct WorkerView {
    const std::ptrdiff_t* vbtable = nullptr; // original +0x00 (0x009fa5a0 when init_vb != 0)
    float aspect = 0.0f;                     // original +0x04 (4:3 or 16:9)
    float near_value = 0.0f;                 // original +0x08 (0.1f)
    float far_value = 0.0f;                  // original +0x0c (800.0f)
    std::uint32_t unknown_10_3c[12]{};       // original +0x10..+0x3f (zeroed)
    std::uint32_t untouched_40 = 0;          // original +0x40 (preserved)
    Matrix3x4 transforms[3]{};               // original +0x44, +0x74, +0xa4 (identity)
    float parameter_d4 = 0.0f;               // original +0xd4 (60.0f)
    float sine_d8 = 0.0f;                    // original +0xd8
    float cosine_dc = 0.0f;                  // original +0xdc
    float parameter_e0 = 0.0f;               // original +0xe0 (60.0f)
    float parameter_e4 = 0.0f;               // original +0xe4 (60.0f)
    float scale_e8 = 0.0f;                   // original +0xe8 (1.0f)
    std::uint8_t flag_ec = 0;                // original +0xec (0)
    std::uint8_t untouched_ed_ef[3]{};       // original +0xed..+0xef (preserved)
    float scale_f0 = 0.0f;                   // original +0xf0 (1.0f)
    std::uint32_t virtual_vtable = 0;        // original +0xf4 (0x00ba20bc -> 0x009fa59c)
    std::uint32_t virtual_count = 0;         // original +0xf8 (0 when init_vb != 0)
};

/// Explicit math/display hooks for construct_worker_view (VA 0x454790, source-2205).
/// When sine/cosine are null, std::sin/std::cos are used; when display_query is null,
/// 0 (16:9 widescreen aspect) is selected.
struct WorkerViewConstructHooks {
    float (*sine)(float angle, void* user_data) = nullptr;
    float (*cosine)(float angle, void* user_data) = nullptr;
    std::int32_t (*display_query)(std::int32_t arg, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Holder object with a reference-counted resource at original +0x14 and four
/// attached slot pointers at +0x18..+0x24 (VA 0x421E00, source-2216).
struct WorkerViewBinding {
    std::uint32_t unknown[5]{};          // original +0x00..+0x13 (untouched)
    WorkerVb0Object* resource = nullptr; // original +0x14
    WorkerVb0Object* slots[4]{};         // original +0x18..+0x27 (untouched)
};

/// Explicit hooks for release_worker_view (VA 0x421E00, source-2216).
struct WorkerViewReleaseHooks {
    void (*remove_slot)(WorkerVb0Object* resource,
                        WorkerVb0Object* slot,
                        void* user_data) = nullptr;
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Dynamic vector of vbtable(+0) reference-counted worker view pointers
/// (VAs 0x43ED80, 0x43EE60, source-2223, source-1981).
struct WorkerViewPointerVector {
    WorkerVb0Object** begin = nullptr;
    WorkerVb0Object** end = nullptr;
    WorkerVb0Object** capacity_end = nullptr;
};

/// Explicit allocator/release hooks for WorkerViewPointerVector operations
/// (VAs 0x43ED80, 0x43EE60, source-2223, source-1981).
struct WorkerViewVectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// View item ordered by signed 32-bit priority at original offset +0x188
/// (VAs 0x42C5C0, 0x42C7D0, 0x42C8C0, 0x42C920, 0x42C9D0, 0x42CA50).
struct WorkerViewSortItem {
    std::uint8_t opaque[kWorkerViewSortKeyOffset]{}; // original +0x000..+0x187 (untouched)
    std::int32_t priority = 0;                       // original +0x188
};
static_assert(offsetof(WorkerViewSortItem, priority) == kWorkerViewSortKeyOffset,
              "WorkerViewSortItem priority offset mismatch");

/// Constructs a WorkerView (original VA 0x454790, RVA 0x54790, source-2205):
/// optionally initializes vbtable and virtual base, writes kWorkerViewVirtualVtable
/// through vbtable[1], initializes scalar defaults and three identity transforms,
/// evaluates sine/cosine at 0.52359879f, selects 4:3 vs 16:9 aspect via
/// display_query(0), and returns `&view`.
WorkerView* construct_worker_view(WorkerView& view,
                                  int initialize_virtual_base,
                                  const WorkerViewConstructHooks& hooks = {});

/// Releases a WorkerViewBinding's resource (original VA 0x421E00, RVA 0x21E00,
/// source-2216): detaches each non-null slot via remove_slot(resource, slots[i]),
/// reloads resource, decrements its virtual-base refcount (releasing on 0 while
/// resource is still live), and clears resource to null. Slots remain intact.
void release_worker_view(WorkerViewBinding& view,
                         const WorkerViewReleaseHooks& hooks = {});

/// Forward-copies a half-open range of vbtable(+0) reference-counted pointers
/// (original VA 0x43F030, RVA 0x3F030, source-1509), incrementing each non-null
/// referent's 32-bit refcount (wrapping on overflow) and returning the advanced
/// destination pointer. Preserves null-output single-element address advancement.
WorkerVb0Object** copy_worker_view_pointer_range(WorkerVb0Object* const* first,
                                                 WorkerVb0Object* const* last,
                                                 WorkerVb0Object** output);

/// Releases a half-open range of vbtable(+0) reference-counted pointers
/// (original VA 0x43EE20, RVA 0x3EE20, source-1525), decrementing each non-null
/// referent's 32-bit refcount and invoking release(owner, 1) on zero. Leaves slots intact.
void destroy_worker_view_pointer_range(WorkerVb0Object** first,
                                       WorkerVb0Object** last,
                                       const WorkerReleaseHooks& hooks = {});

/// Reallocates a WorkerViewPointerVector to `capacity` slots (original VA 0x43EE60,
/// RVA 0x3EE60, source-1981): guards capacity > 0x3fffffff, allocates, copies and
/// retains elements, releases old elements and deallocates old storage, then updates
/// begin/end/capacity_end. Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_view_pointer_vector(WorkerViewPointerVector& vector,
                                           std::uint32_t capacity,
                                           const WorkerViewVectorHooks& hooks = {});

/// Releases a WorkerViewPointerVector's storage (original VA 0x43ED80, RVA 0x3ED80,
/// source-2223): returns immediately if begin is null (leaving end/capacity_end
/// untouched); otherwise destroys [begin, end), reloads begin for deallocate,
/// and clears begin, end, and capacity_end to null.
void release_worker_view_pointer_vector_storage(WorkerViewPointerVector& vector,
                                                const WorkerViewVectorHooks& hooks = {});

/// Orders pivot samples over inclusive [first, last] using signed priority at +0x188
/// (original VA 0x42C5C0, RVA 0x2C5C0, source-1553): uses Tukey's ninther when
/// `last - first > 40`, otherwise median-of-3 on (first, middle, last).
void worker_view_pivot_order(WorkerViewSortItem** first,
                             WorkerViewSortItem** middle,
                             WorkerViewSortItem** last);

/// Sifts a max-heap hole up toward `top` using `*value` (original VA 0x42CA50,
/// RVA 0x2CA50, source-1542). Reloads `*value` on every comparison and write so
/// `value` may alias `heap`. Stops on equal priority.
void worker_view_heap_push(WorkerViewSortItem** heap,
                           std::int32_t hole,
                           std::int32_t top,
                           WorkerViewSortItem* const* value);

/// Sifts a max-heap hole down within `length` (choosing right child on equal
/// priorities) and pushes `*value` up toward the initial hole (original VA 0x42C9D0,
/// RVA 0x2C9D0, source-1547). Reloads `*value` to preserve heap-aliasing behavior.
void worker_view_heap_sift(WorkerViewSortItem** heap,
                           std::int32_t hole,
                           std::int32_t length,
                           WorkerViewSortItem* const* value);

/// Builds a max-heap bottom-up over half-open [first, last) ordered by signed
/// priority at +0x188 (original VA 0x42C7D0, RVA 0x2C7D0, source-1549).
void worker_view_heap_prepare(WorkerViewSortItem** first, WorkerViewSortItem** last);

/// Sorts an existing max-heap over half-open [first, last) into ascending signed
/// priority order (original VA 0x42C8C0, RVA 0x2C8C0, source-1546).
void worker_view_heap_finish(WorkerViewSortItem** first,
                             WorkerViewSortItem** last,
                             std::uintptr_t context = 0u);

/// Stable insertion sort over half-open [first, last) by signed priority at +0x188
/// (original VA 0x42C920, RVA 0x2C920, source-1535).
void worker_view_pointer_small_sort(WorkerViewSortItem** first, WorkerViewSortItem** last);

// ---------------------------------------------------------------------------
// Worker byte-vector storage/growth/append, narrow-string helpers,
// 12-byte record destruction/reallocation, and pooled pair-vector reallocation.
// ---------------------------------------------------------------------------

/// Dynamic byte vector (VAs 0x5C20E0, 0x519D50, 0x51A450;
/// source-1210, source-1216, source-1910).
struct WorkerByteVector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Explicit allocation, move, error, and sub-step hooks for WorkerByteVector
/// operations (VAs 0x51A450, 0x519D50, 0x5C20E0).
struct WorkerByteVectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void* (*move_bytes)(void* dst, const void* src, std::size_t bytes, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    /// Optional overrides for chained sub-calls; when null, the integrated
    /// subsystem routines are called directly.
    void (*reallocate_override)(WorkerByteVector* vector,
                                std::uint32_t capacity,
                                void* user_data) = nullptr;
    void (*ensure_spare_override)(WorkerByteVector* vector,
                                  std::uint32_t count,
                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for compose_worker_string (VA 0x5C21D0, source-1268).
struct WorkerStringComposeHooks {
    InlineNarrowText* (*append_substring)(InlineNarrowText* target,
                                          const InlineNarrowText* source,
                                          std::uint32_t offset,
                                          std::uint32_t count,
                                          void* user_data) = nullptr;
    InlineNarrowText* (*move_construct)(InlineNarrowText* output,
                                        InlineNarrowText* source,
                                        void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for replace_worker_narrow_range (VA 0x5C2140, source-1292).
struct WorkerNarrowRangeReplaceHooks {
    InlineNarrowText* (*erase)(InlineNarrowText* target,
                               std::uint32_t offset,
                               std::uint32_t count,
                               void* user_data) = nullptr;
    InlineNarrowText* (*replace)(InlineNarrowText* target,
                                 std::uint32_t offset,
                                 std::uint32_t count,
                                 const char* source,
                                 std::uint32_t source_count,
                                 void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable representation of the 12-byte worker record (original PE32:
/// +0x00 opaque word, +0x04 signed resource handle, +0x08 vbtable(+4) object;
/// VAs 0x41DDE0, 0x41DB40, 0x41DA10; source-1964, source-2020, source-1984).
struct WorkerRecord12 {
    std::uint32_t opaque = 0;          // original +0x00
    std::int32_t handle = -1;          // original +0x04
    WorkerVb4Object* object = nullptr; // original +0x08
};

/// Dynamic vector of WorkerRecord12 records (VA 0x41DA10, source-1984).
struct WorkerRecord12Vector {
    WorkerRecord12* begin = nullptr;
    WorkerRecord12* end = nullptr;
    WorkerRecord12* capacity_end = nullptr;
};

/// Explicit pool and virtual-base release hooks for WorkerRecord12 destruction
/// (VAs 0x41DDE0, 0x41DB40; source-1964, source-2020).
struct WorkerRecord12DestroyHooks {
    WorkerResourceNamePool* (*get_pool)(void* user_data) = nullptr;
    void (*remove_handle)(WorkerResourceNamePool* pool,
                          std::int32_t handle,
                          void* user_data) = nullptr;
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for reallocate_worker_record12_vector (VA 0x41DA10, source-1984).
/// When copy_construct / destroy_range are null, integrated record copy/retain and
/// destroy_worker_record12_range are used.
struct WorkerRecord12VectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*copy_construct)(WorkerRecord12* first,
                           WorkerRecord12* last,
                           WorkerRecord12* destination,
                           std::uint32_t capacity,
                           void* user_data) = nullptr;
    void (*destroy_range)(WorkerRecord12* first,
                          WorkerRecord12* last,
                          std::int32_t count,
                          void* user_data) = nullptr;
    WorkerRecord12DestroyHooks destroy_hooks{};
    void* user_data = nullptr;
};

/// 8-byte worker pair: pooled string offset and opaque value (VA 0x41C5E0, source-1982).
struct WorkerPair {
    std::uint32_t name_offset = 0;
    std::uint32_t value = 0;
};
static_assert(sizeof(WorkerPair) == 8u, "WorkerPair size mismatch");

/// Dynamic vector of WorkerPair elements (VA 0x41C5E0, source-1982).
struct WorkerPairVector {
    WorkerPair* begin = nullptr;
    WorkerPair* end = nullptr;
    WorkerPair* capacity_end = nullptr;
};

/// Explicit hooks for reallocate_worker_pair_vector (VA 0x41C5E0, source-1982).
struct WorkerPairVectorHooks {
    const std::uint8_t* pool_base = nullptr;
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*construct_name)(std::uint32_t* slot, const char* text, void* user_data) = nullptr;
    void (*release_name)(std::uint32_t* slot, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Reallocates a WorkerByteVector to `capacity` bytes (original VA 0x51A450,
/// RVA 0x11A450, source-1910): allocates when nonzero, unconditionally moves
/// logical bytes, reloads begin/end before computing final size and freeing old
/// storage, and updates begin/capacity_end/end. Returns false on allocation failure
/// when on_bad_alloc returns without throwing.
bool reallocate_worker_byte_vector(WorkerByteVector& vector,
                                   std::uint32_t capacity,
                                   const WorkerByteVectorHooks& hooks = {});

/// Ensures at least `count` spare bytes in a WorkerByteVector (original VA 0x519D50,
/// RVA 0x119D50, source-1216) using 32-bit unsigned capacity checks, length-error
/// guard ("vector<T> too long"), and 1.5x geometric growth delegating to
/// reallocate_worker_byte_vector (or hooks.reallocate_override). Returns false if
/// on_length_error or allocation failure returns without throwing.
bool ensure_worker_byte_vector_spare(WorkerByteVector& vector,
                                     std::uint32_t count,
                                     const WorkerByteVectorHooks& hooks = {});

/// Appends one byte from `source` to a WorkerByteVector (original VA 0x5C20E0,
/// RVA 0x1C20E0, source-1210), preserving internal-element offsets across growth
/// via ensure_worker_byte_vector_spare (or hooks.ensure_spare_override), writing
/// when end is non-null, and advancing end by 1.
bool append_worker_byte_vector(WorkerByteVector& vector,
                               const std::uint8_t* source,
                               const WorkerByteVectorHooks& hooks = {});

/// Initializes an InlineNarrowText to an empty inline string (capacity 15,
/// length 0, buffer[0] = 0; original VA 0x4571B0, RVA 0x571B0, source-1508),
/// leaving buffer[1..15] untouched, and returns `destination`.
InlineNarrowText* construct_worker_empty_string(InlineNarrowText* destination);

/// Appends all of `right` onto `left` (offset 0, count 0xffffffff) and
/// move-constructs the returned string into `output` (original VA 0x5C21D0,
/// RVA 0x1C21D0, source-1268), returning `output`.
InlineNarrowText* compose_worker_string(InlineNarrowText* output,
                                        InlineNarrowText* left,
                                        const InlineNarrowText* right,
                                        const WorkerStringComposeHooks& hooks = {});

/// Converts iterator pointers into 32-bit unsigned offset/count with the
/// original null-pointer rules and dispatches to erase or replace (original
/// VA 0x5C2140, RVA 0x1C2140, source-1292), returning `&target`.
InlineNarrowText* replace_worker_narrow_range(InlineNarrowText& target,
                                              const char* first,
                                              const char* last,
                                              const char* source_first,
                                              const char* source_last,
                                              const WorkerNarrowRangeReplaceHooks& hooks = {});

/// Destroys one WorkerRecord12 (original VA 0x41DDE0, RVA 0x1DDE0, source-1964):
/// releases optional vbtable(+4) object refcount (before loading handle), then
/// decrements and conditionally removes any nonnegative pool handle and sets
/// handle = -1. Leaves opaque and object intact.
void destroy_worker_record12(WorkerRecord12& record,
                             const WorkerRecord12DestroyHooks& hooks = {});

/// Destroys a half-open range [first, last) of WorkerRecord12 entries in forward
/// order (original VA 0x41DB40, RVA 0x1DB40, source-2020).
void destroy_worker_record12_range(WorkerRecord12* first,
                                   WorkerRecord12* last,
                                   const WorkerRecord12DestroyHooks& hooks = {});

/// Reallocates a WorkerRecord12Vector to `capacity` entries (original VA 0x41DA10,
/// RVA 0x1DA10, source-1984): guards capacity > 0x15555555, allocates, copy-constructs
/// existing records (freeing replacement on exception), destroys and frees old storage,
/// and updates begin/end/capacity_end. Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_record12_vector(WorkerRecord12Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecord12VectorHooks& hooks = {});

/// Reallocates a WorkerPairVector to `capacity` pairs (original VA 0x41C5E0,
/// RVA 0x1C5E0, source-1982): guards capacity > 0x1fffffff, allocates, reconstructs
/// pooled strings from `pool_base + name_offset + 4` and copies values (rolling back
/// on exception), releases old names and buffer, and updates begin/end/capacity_end.
/// Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_pair_vector(WorkerPairVector& vector,
                                   std::uint32_t capacity,
                                   const WorkerPairVectorHooks& hooks = {});

// ---------------------------------------------------------------------------
// Fixed-stride opaque worker record range transfer/construction and vector
// reallocation (32-, 40-, 56-, 64-, and 84-byte records; VAs 0x51FC10..0x520C8C).
// ---------------------------------------------------------------------------

/// Opaque 32-byte worker record (VAs 0x520080, 0x520C40; source-1916, source-736).
struct WorkerRecord32 {
    std::uint8_t bytes[32]{};
};
static_assert(sizeof(WorkerRecord32) == 32u, "WorkerRecord32 size mismatch");

/// Opaque 40-byte worker record (VAs 0x51FC10, 0x520A60; source-1951, source-1341).
struct WorkerRecord40 {
    std::uint8_t bytes[40]{};
};
static_assert(sizeof(WorkerRecord40) == 40u, "WorkerRecord40 size mismatch");

/// Opaque 56-byte worker record (VAs 0x51FD40, 0x520AD0; source-1969, source-1332).
/// Range transfer copies bytes [0..53] and leaves trailing padding [54..55] untouched.
struct WorkerRecord56 {
    std::uint8_t bytes[56]{};
};
static_assert(sizeof(WorkerRecord56) == 56u, "WorkerRecord56 size mismatch");

/// Opaque 64-byte worker record (VA 0x520B60, source-1325).
/// Construction copies [0..15], zeroes destination [16..63], then copies [16..63]
/// in three sequential 16-byte snapshots.
struct WorkerRecord64 {
    std::uint8_t bytes[64]{};
};
static_assert(sizeof(WorkerRecord64) == 64u, "WorkerRecord64 size mismatch");

/// Opaque 84-byte worker record (VAs 0x51FF50, 0x520BB0; source-1947, source-1318).
struct WorkerRecord84 {
    std::uint8_t bytes[84]{};
};
static_assert(sizeof(WorkerRecord84) == 84u, "WorkerRecord84 size mismatch");

/// Three-pointer dynamic vector of opaque 32-byte worker records (VA 0x520080, source-1916).
struct WorkerRecord32Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Three-pointer dynamic vector of opaque 40-byte worker records (VA 0x51FC10, source-1951).
struct WorkerRecord40Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Three-pointer dynamic vector of opaque 56-byte worker records (VA 0x51FD40, source-1969).
struct WorkerRecord56Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Three-pointer dynamic vector of opaque 84-byte worker records (VA 0x51FF50, source-1947).
struct WorkerRecord84Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Explicit operator-new, operator-delete, and std::_Xbad_alloc hooks for opaque
/// fixed-stride worker record vector reallocations (VAs 0x51FC10, 0x51FD40,
/// 0x51FF50, 0x520080). When allocate/deallocate are null, global operator new
/// (nothrow) and operator delete are used.
struct WorkerRecordVectorHooks {
    void* (*allocate)(std::uint32_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Forward-copies a half-open range of 32-byte opaque records (original VA 0x520C40,
/// RVA 0x120C40, source-736): 16-byte prefix followed by four 4-byte words per record,
/// skipping writes when the destination cursor is null and advancing by 32 per record.
void* copy_worker_record32_range(const void* begin, const void* end, void* destination);

/// Forward-transfers a half-open range of 40-byte opaque records (original VA 0x520A60,
/// RVA 0x120A60, source-1341): 16-byte prefix followed by six 4-byte words per record,
/// skipping writes when the destination cursor is null and advancing by 40 per record.
void* transfer_worker_record40_range(const void* begin, const void* end, void* destination);

/// Forward-transfers a half-open range of 56-byte opaque records (original VA 0x520AD0,
/// RVA 0x120AD0, source-1332): 16-byte prefix, nine 4-byte words, and bytes [52..53],
/// leaving destination bytes [54..55] untouched; skips null cursor and advances by 56.
void* transfer_worker_record56_range(const void* first, const void* last, void* destination);

/// Forward-constructs a half-open range of 64-byte opaque records (original VA 0x520B60,
/// RVA 0x120B60, source-1325): copies [0..15], zeroes destination [16..63], then copies
/// [16..63] in three sequential 16-byte snapshots; skips null cursor and advances by 64.
void* construct_worker_record64_range(const void* first, const void* last, void* destination);

/// Forward-moves a half-open range of 84-byte opaque records (original VA 0x520BB0,
/// RVA 0x120BB0, source-1318): three 16-byte blocks followed by nine 4-byte words per
/// record, skipping writes when the destination cursor is null and advancing by 84.
void* move_worker_record84_range(const void* begin, const void* end, void* destination);

/// Reallocates a WorkerRecord32Vector to `capacity` records (original VA 0x520080,
/// RVA 0x120080, source-1916): guards capacity > 0x07ffffff, allocates, copies via
/// copy_worker_record32_range, reloads old begin/end, frees old storage, and updates
/// end/capacity_end/begin. Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_record32_vector(WorkerRecord32Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks = {});

/// Reallocates a WorkerRecord40Vector to `capacity` records (original VA 0x51FC10,
/// RVA 0x11FC10, source-1951): guards capacity > 0x06666666, allocates, transfers via
/// transfer_worker_record40_range, reloads old begin/end, frees old storage, and updates
/// begin/capacity_end/end. Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_record40_vector(WorkerRecord40Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks = {});

/// Reallocates a WorkerRecord56Vector to `capacity` records (original VA 0x51FD40,
/// RVA 0x11FD40, source-1969): guards capacity > 0x04924924, allocates, transfers via
/// transfer_worker_record56_range (preserving trailing 2-byte padding), reloads old
/// begin/end, frees old storage, and updates begin/capacity_end/end.
bool reallocate_worker_record56_vector(WorkerRecord56Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks = {});

/// Reallocates a WorkerRecord84Vector to `capacity` records (original VA 0x51FF50,
/// RVA 0x11FF50, source-1947): guards capacity > 0x030c30c3, allocates, moves via
/// move_worker_record84_range, reloads old begin/end, frees old storage, and updates
/// begin/capacity_end/end. Returns false if on_bad_alloc returns without throwing.
bool reallocate_worker_record84_vector(WorkerRecord84Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks = {});

// ---------------------------------------------------------------------------
// Opaque 12-byte record initialization, range copy/construct/assign, vector
// growth/reallocation, and nested 12-byte record/vector helpers
// (completes record12-* and nested-* batch clusters; VAs 0x41DB10..0x5A95F0).
// ---------------------------------------------------------------------------

/// Opaque 12-byte record layout (three 32-bit words; VAs 0x41DB10, 0x429B50,
/// 0x429BE0, 0x42BB40, 0x437ED0, 0x437FE0, 0x43E7A0, 0x5A95F0).
struct OpaqueRecord12 {
    std::uint32_t words[3]{};
};
static_assert(sizeof(OpaqueRecord12) == 12u, "OpaqueRecord12 size mismatch");

/// Three-pointer dynamic vector of opaque 12-byte records (VAs 0x429B50, 0x429BE0;
/// source-1949, source-1948).
struct OpaqueRecord12Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Explicit allocation, error, and chained-reallocation hooks for
/// OpaqueRecord12Vector operations (VAs 0x429B50, 0x429BE0; source-1949, source-1948).
/// When allocate/deallocate are null, global operator new (nothrow) and operator delete
/// are used. When reallocate_override is null, ensure_opaque_record12_vector_spare
/// delegates directly to reallocate_opaque_record12_vector.
struct OpaqueRecord12VectorHooks {
    void* (*allocate)(std::uint32_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    void (*reallocate_override)(OpaqueRecord12Vector* vector,
                                std::uint32_t capacity,
                                void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable 3-pointer nested vector record (original 12-byte x86 vector header;
/// VA 0x43E7D0, source-742).
struct NestedVector12 {
    std::uint32_t* begin = nullptr;
    std::uint32_t* end = nullptr;
    std::uint32_t* capacity_end = nullptr;
};
static_assert(sizeof(NestedVector12) == 3u * sizeof(void*),
              "NestedVector12 pointer layout mismatch");

/// Explicit per-record vector assignment hook for assign_nested_vector12_range
/// (models the original VA 0x43E240 vector copy-assignment member; source-742).
/// When assign is null, shallow header assignment (*destination = *source) is performed.
struct NestedVector12AssignHooks {
    void (*assign)(NestedVector12* destination,
                   const NestedVector12* source,
                   void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Owner holding an optional nested record pointer (original +0x44 on x86;
/// VA 0x490E70, source-504). Copies 12-byte records from nested+0x70 and
/// nested+0x64 in ordered 8+4 byte snapshots, reloading `nested` in between.
struct NestedRecordPairOwner {
    std::uint8_t opaque00[0x44]{};
    std::uint8_t* nested = nullptr; // original +0x44
};

/// Default-initializes `count` 12-byte records to `{0, 0xffffffff, 0}`
/// (original VA 0x41DB10, RVA 0x1DB10, source-534): skips stores when the
/// current destination cursor is null and advances by 12 per element.
void record12_default_initialize(void* destination, std::uint32_t count);

/// Zero-initializes `count` 12-byte records to `{0, 0, 0}`
/// (original VA 0x437ED0, RVA 0x37ED0, source-554): skips stores when the
/// current destination cursor is null and advances by 12 per element.
void record12_zero_initialize(void* destination, std::uint32_t count);

/// Forward copy-assigns a half-open range `[first, last)` of opaque 12-byte
/// records as ordered 8-byte then 4-byte snapshots (original VA 0x43E7A0,
/// RVA 0x3E7A0, source-595), returning the advanced destination pointer.
void* copy_assign_record12_range(const void* first, const void* last, void* destination);

/// Forward copy-constructs a half-open range `[first, last)` of 12-byte records
/// as three ordered 32-bit words (original VA 0x437FE0, RVA 0x37FE0, source-639),
/// skipping source loads and stores when the destination cursor is null, and
/// returning the advanced destination pointer.
void* copy_construct_record12_range(const void* first, const void* last, void* destination);

/// Forward copies a half-open range `[begin, end)` of opaque 12-byte records
/// as ordered 8-byte then 4-byte snapshots (original VA 0x42BB40, RVA 0x2BB40,
/// source-967), skipping source loads and stores when the destination cursor is
/// null, and returning the advanced destination pointer.
void* copy_record12_range(const void* begin, const void* end, void* destination);

/// Computes the 1.5x geometric growth capacity for a 32-bit 12-byte-record
/// vector header (original VA 0x5A95F0, RVA 0x1A95F0, source-1051): divides
/// signed wrapped `(capacity_end - begin)` toward zero by 12, computes
/// `capacity + (capacity >> 1)` with overflow guard against 0x15555555 (falling
/// back to 0), and returns `max(grown, minimum)`.
std::uint32_t select_record12_growth_capacity(const VectorHeader32& header,
                                              std::uint32_t minimum);

/// Reallocates an OpaqueRecord12Vector to `capacity` records (original
/// VA 0x429B50, RVA 0x29B50, source-1949): guards `capacity > 0x15555555`,
/// allocates `capacity * 12` bytes, copies via linked `copy_record12_range`,
/// reloads old begin/end, frees old storage before updating fields, and updates
/// `begin`/`capacity_end`/`end`. Returns false if `on_bad_alloc` returns without throwing.
bool reallocate_opaque_record12_vector(OpaqueRecord12Vector& vector,
                                       std::uint32_t capacity,
                                       const OpaqueRecord12VectorHooks& hooks = {});

/// Ensures at least one spare 12-byte record slot in an OpaqueRecord12Vector
/// (original VA 0x429BE0, RVA 0x29BE0, source-1948): ignores `unused_slot`,
/// returns true when unsigned spare >= 1, checks `0x15555555 - size < 1`
/// invoking `on_length_error` ("vector<T> too long"), then delegates to
/// `reallocate_opaque_record12_vector` (or `hooks.reallocate_override`) with
/// `max(size + 1, 1.5 * capacity)`.
bool ensure_opaque_record12_vector_spare(OpaqueRecord12Vector& vector,
                                         const void* unused_slot = nullptr,
                                         const OpaqueRecord12VectorHooks& hooks = {});

/// Forward-assigns a half-open range `[first, last)` of nested 3-pointer vector
/// records into `destination` (original VA 0x43E7D0, RVA 0x3E7D0, source-742),
/// invoking `hooks.assign` once per element and returning the advanced destination.
NestedVector12* assign_nested_vector12_range(const NestedVector12* first,
                                             const NestedVector12* last,
                                             NestedVector12* destination,
                                             const NestedVector12AssignHooks& hooks = {});

/// Copies a pair of 12-byte records from `owner.nested + 0x70` into `first` and
/// `owner.nested + 0x64` into `second` (original VA 0x490E70, RVA 0x90E70,
/// source-504), returning false without writes when `owner.nested` is null.
/// Preserves ordered 8+4 byte snapshots and reloads `owner.nested` between copies.
bool copy_nested_record12_pair(NestedRecordPairOwner& owner, void* first, void* second);

// ---------------------------------------------------------------------------
// Record64 vector reallocation, 4-bucket record-vector bank reservation,
// worker pair/pointer/quad vector helpers, resource parameter update,
// worker-view owner initialization, and application worker construction,
// singleton initialization, and stop orchestration
// (Decomp/native/{worker,application_worker}_*.S; VAs 0x41C7C0..0x5280B0).
// ---------------------------------------------------------------------------

/// Three-pointer dynamic vector of opaque 64-byte worker records
/// (VA 0x51FE60, Decomp/native/worker_record64_reallocate.S).
struct WorkerRecord64Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// One 0x74-byte-stride bucket of eight typed worker record vectors reserved by
/// reserve_worker_record_vectors (VA 0x51DB50, Decomp/native/worker_reserve_record_vectors.S).
/// Original bucket offsets relative to `esi` (+0x28 + bucket*0x74):
///   -0x14: records40_a (min 0x20), -0x08: records40_b (min 0x40),
///   +0x04: records56_a (min 0x20), +0x10: records56_b (min 0x20),
///   +0x1c: records64   (min 0x20), +0x28: records84_a (min 0x20),
///   +0x34: records84_b (min 0x20), +0x40: records32   (min 0x20).
struct WorkerRecordVectorBucket {
    WorkerRecord40Vector records40_a{};
    WorkerRecord40Vector records40_b{};
    WorkerRecord56Vector records56_a{};
    WorkerRecord56Vector records56_b{};
    WorkerRecord64Vector records64{};
    WorkerRecord84Vector records84_a{};
    WorkerRecord84Vector records84_b{};
    WorkerRecord32Vector records32{};
};

/// Four-bucket bank reserved by reserve_worker_record_vectors (VA 0x51DB50).
struct WorkerRecordVectorBank {
    WorkerRecordVectorBucket buckets[kWorkerRecordBucketCount]{};
};

/// Optional per-stride overrides for reserve_worker_record_vectors (VA 0x51DB50).
/// When an override is null, the integrated reallocate_worker_record*_vector routine
/// is invoked with `record_hooks`.
struct WorkerRecordVectorReserveHooks {
    bool (*reallocate_40)(WorkerRecord40Vector* vector,
                          std::uint32_t capacity,
                          void* user_data) = nullptr;
    bool (*reallocate_56)(WorkerRecord56Vector* vector,
                          std::uint32_t capacity,
                          void* user_data) = nullptr;
    bool (*reallocate_64)(WorkerRecord64Vector* vector,
                          std::uint32_t capacity,
                          void* user_data) = nullptr;
    bool (*reallocate_84)(WorkerRecord84Vector* vector,
                          std::uint32_t capacity,
                          void* user_data) = nullptr;
    bool (*reallocate_32)(WorkerRecord32Vector* vector,
                          std::uint32_t capacity,
                          void* user_data) = nullptr;
    WorkerRecordVectorHooks record_hooks{};
    void* user_data = nullptr;
};

/// Generic dynamic vector of opaque pointers (VAs 0x429CE0, 0x42BFD0, 0x42C2A0).
struct WorkerOpaquePointerVector {
    void** begin = nullptr;
    void** end = nullptr;
    void** capacity_end = nullptr;
};

/// Adjacent pair of pointer vectors initialized and pre-reserved to 0x10 slots each
/// by construct_worker_pair_vector (VA 0x42BFD0, Decomp/native/worker_pair_vector_construct.S).
struct WorkerPointerVectorPair {
    WorkerOpaquePointerVector first{};
    WorkerOpaquePointerVector second{};
};

/// Explicit hooks for pointer-vector growth, append, and pair-vector construction
/// (VAs 0x429CE0, 0x42BFD0, 0x42C2A0). When `reallocate` is null, a portable
/// default allocator/copy reallocator is used.
struct WorkerPointerVectorHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    bool (*reallocate)(WorkerOpaquePointerVector* vector,
                       std::uint32_t capacity,
                       void* user_data) = nullptr;
    bool (*ensure_spare_override)(WorkerOpaquePointerVector* vector,
                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Dynamic vector of 16-bit elements (VA 0x440CC0, Decomp/native/worker_quad_vector_reserve.S).
struct WorkerU16Vector {
    std::uint16_t* begin = nullptr;
    std::uint16_t* end = nullptr;
    std::uint16_t* capacity_end = nullptr;
};

/// Four-vector container (three u16 vectors at +0x00/+0x0c/+0x18 and a WorkerPairVector
/// at +0x24) reserved by reserve_worker_quad_vectors (VA 0x440CC0).
struct WorkerQuadVectors {
    WorkerU16Vector u16_0{};  // original +0x00
    WorkerU16Vector u16_1{};  // original +0x0c (reserved third)
    WorkerU16Vector u16_2{};  // original +0x18 (reserved second)
    WorkerPairVector pairs{}; // original +0x24 (reserved fourth)
};

/// Explicit hooks for reserve_worker_quad_vectors (VA 0x440CC0).
struct WorkerQuadVectorReserveHooks {
    bool (*reallocate_u16)(WorkerU16Vector* vector,
                           std::uint32_t capacity,
                           void* user_data) = nullptr;
    bool (*reallocate_pairs)(WorkerPairVector* vector,
                             std::uint32_t capacity,
                             void* user_data) = nullptr;
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    WorkerPairVectorHooks pair_hooks{};
    void* user_data = nullptr;
};

/// Portable parent object created and bound to WorkerViewBinding::resource by
/// initialize_worker_view_owner (VA 0x421E50, Decomp/native/worker_view_initialize.S).
/// Standard-layout with WorkerVb0Object at offset 0 so it is pointer-interconvertible
/// with WorkerVb0Object* for reference counting and release_worker_view.
struct WorkerViewParent {
    WorkerVb0Object base{};
    WorkerReleaseOwner owner{};
    WorkerVb0Object* view = nullptr; // original +0x1ac
    std::uint32_t mode_180 = 0;      // original +0x180 (set to 4)
    std::uint8_t flag_1c4 = 0;       // original +0x1c4 (set from flag argument)
};

/// Explicit hooks for initialize_worker_view_owner (VA 0x421E50).
struct WorkerViewInitializeHooks {
    void (*release_override)(WorkerViewBinding* binding, void* user_data) = nullptr;
    void* (*allocate_parent)(std::size_t bytes, void* user_data) = nullptr;
    void (*construct_name_override)(WorkerResourceNameHandle* handle,
                                    const char* name,
                                    void* user_data) = nullptr;
    WorkerViewParent* (*construct_parent)(void* memory,
                                          WorkerResourceNameHandle name_handle,
                                          std::int32_t limit,
                                          std::uint32_t mode,
                                          std::uint32_t arg3,
                                          std::uint32_t arg4,
                                          std::uint32_t arg5,
                                          void* user_data) = nullptr;
    void* (*allocate_view)(std::size_t bytes, void* user_data) = nullptr;
    WorkerVb0Object* (*construct_view_override)(void* memory,
                                                int initialize_virtual_base,
                                                void* user_data) = nullptr;
    void (*attach_slot)(WorkerVb0Object* parent,
                        WorkerVb0Object* slot,
                        void* user_data) = nullptr;
    const char* default_name = ""; // original literal VA 0x999f28
    WorkerViewReleaseHooks release_hooks{};
    WorkerResourceNameHandleHooks name_handle_hooks{};
    WorkerViewConstructHooks view_construct_hooks{};
    void* user_data = nullptr;
};

/// 0x14-byte slot array element inside ApplicationWorkerObject (VA 0x43F310).
struct ApplicationWorkerSlot {
    std::uint8_t bytes[0x14]{};
};
static_assert(sizeof(ApplicationWorkerSlot) == 0x14u, "ApplicationWorkerSlot size mismatch");

/// Portable 0x13c-byte application worker object constructed by
/// construct_application_worker_object (VA 0x43F310, Decomp/native/application_worker_construct.S)
/// and lazily instantiated by initialize_application_worker_singleton (VA 0x5280B0).
struct ApplicationWorkerObject {
    std::uint32_t field_00 = 0;         // +0x00
    ApplicationWorkerSlot slots[4]{};   // +0x04..+0x53 (4 x 0x14)
    std::uint32_t fields_54_6c[7]{};    // +0x54..+0x6f
    InlineNarrowText name_70{};         // +0x70..+0x87
    InlineNarrowText text_88{};         // +0x88..+0x9f
    InlineNarrowText text_a0{};         // +0xa0..+0xb7
    WorkerEmbedded embedded{};          // +0xb8..+0x127 (0x70 bytes)
    std::uint32_t vtable_128 = 0;       // +0x128 (0x009f9b98)
    std::uint32_t field_12c = 0;        // +0x12c
    std::uint32_t field_130 = 0;        // +0x130
    std::uint32_t field_134 = 0;        // +0x134
    std::uint16_t field_138 = 0;        // +0x138
    std::uint8_t field_13a = 0;         // +0x13a
    std::uint8_t untouched_13b = 0;     // +0x13b (untouched)
};
static_assert(sizeof(ApplicationWorkerObject) == 0x13cu, "ApplicationWorkerObject size mismatch");
static_assert(offsetof(ApplicationWorkerObject, slots) == 0x04u,
              "ApplicationWorkerObject slots offset");
static_assert(offsetof(ApplicationWorkerObject, fields_54_6c) == 0x54u,
              "ApplicationWorkerObject fields_54_6c offset");
static_assert(offsetof(ApplicationWorkerObject, name_70) == 0x70u,
              "ApplicationWorkerObject name_70 offset");
static_assert(offsetof(ApplicationWorkerObject, text_88) == 0x88u,
              "ApplicationWorkerObject text_88 offset");
static_assert(offsetof(ApplicationWorkerObject, text_a0) == 0xa0u,
              "ApplicationWorkerObject text_a0 offset");
static_assert(offsetof(ApplicationWorkerObject, embedded) == 0xb8u,
              "ApplicationWorkerObject embedded offset");
static_assert(offsetof(ApplicationWorkerObject, vtable_128) == 0x128u,
              "ApplicationWorkerObject vtable_128 offset");
static_assert(offsetof(ApplicationWorkerObject, field_138) == 0x138u,
              "ApplicationWorkerObject field_138 offset");
static_assert(offsetof(ApplicationWorkerObject, field_13a) == 0x13au,
              "ApplicationWorkerObject field_13a offset");

/// Explicit hooks for construct_application_worker_object (VA 0x43F310).
struct ApplicationWorkerConstructHooks {
    void (*construct_slot)(ApplicationWorkerSlot* slot, void* user_data) = nullptr; // VA 0x4223a0
    void (*destroy_slot)(ApplicationWorkerSlot* slot, void* user_data) = nullptr;   // VA 0x41f480
    void (*assign_name)(InlineNarrowText* target,
                        const char* text,
                        std::uint32_t length,
                        void* user_data) = nullptr;                                 // VA 0x416520
    void (*prepare_name)(InlineNarrowText* target, void* user_data) = nullptr;      // VA 0x43fd50
    void (*initialize_resource)(ApplicationWorkerObject* object,
                                InlineNarrowText* name,
                                void* user_data) = nullptr;                         // VA 0x43fd90
    void (*initialize_resources)(ApplicationWorkerObject* object,
                                 void* user_data) = nullptr;                        // VA 0x43f480
    WorkerEmbeddedHooks embedded_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for initialize_application_worker_singleton (VA 0x5280B0).
struct ApplicationWorkerSingletonHooks {
    ApplicationWorkerObject** singleton_slot = nullptr; // original 0x00bfcbb0
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    ApplicationWorkerObject* (*construct_override)(void* memory,
                                                   const char* name,
                                                   void* user_data) = nullptr;
    ApplicationWorkerConstructHooks construct_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for stop_application_worker (VA 0x491F50).
struct ApplicationWorkerStopHooks {
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    std::uint32_t (*wait_for_single_object)(std::uint32_t handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr;
    void (*stop_cleanup_override)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    void (*on_stopped)(WorkerQueueContext* ctx, void* user_data) = nullptr; // vtable +0x74
    std::uint8_t (*notify_request_override)(WorkerThreadState* state,
                                            void* payload,
                                            void* user_data) = nullptr;
    WorkerThreadState* thread_state = nullptr; // original global 0x00bfcc44
    WorkerStopCleanupHooks stop_cleanup_hooks{};
    WorkerRequestHooks request_hooks{};
    void* user_data = nullptr;
};

/// Reallocates a WorkerRecord64Vector to `capacity` records (original VA 0x51FE60,
/// RVA 0x11FE60, Decomp/native/worker_record64_reallocate.S): guards capacity > 0x03ffffff,
/// allocates `capacity * 64` bytes, constructs via linked construct_worker_record64_range,
/// reloads old begin/end, frees old storage, and updates end/capacity_end/begin.
bool reallocate_worker_record64_vector(WorkerRecord64Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks = {});

/// Ensures minimum per-stride capacities across all 4 buckets of a WorkerRecordVectorBank
/// (original VA 0x51DB50, RVA 0x11DB50, Decomp/native/worker_reserve_record_vectors.S):
/// reserves 0x20/0x40 for 40-byte vectors, 0x20 for both 56-byte vectors, 0x20 for the
/// 64-byte vector, 0x20 for both 84-byte vectors, and 0x20 for the 32-byte vector.
bool reserve_worker_record_vectors(WorkerRecordVectorBank& bank,
                                   const WorkerRecordVectorReserveHooks& hooks = {});

/// Forward copy-constructs a half-open range `[first, last)` of WorkerPair entries into
/// `destination` (original VA 0x41C7C0, RVA 0x1C7C0, Decomp/native/worker_pair_copy_construct_range.S),
/// constructing each name handle from `hooks.pool_base + 4 + first->name_offset`, copying
/// `value`, rolling back `[initial_destination, built_end)` via `hooks.release_name` on
/// exception, and returning the advanced destination pointer.
WorkerPair* copy_construct_worker_pair_range(const WorkerPair* first,
                                             const WorkerPair* last,
                                             WorkerPair* destination,
                                             const WorkerPairVectorHooks& hooks = {});

/// Initializes an adjacent pair of pointer vectors to empty and pre-reserves 0x10 slots
/// in each (original VA 0x42BFD0, RVA 0x2BFD0, Decomp/native/worker_pair_vector_construct.S),
/// returning `&pair`.
WorkerPointerVectorPair* construct_worker_pair_vector(WorkerPointerVectorPair& pair,
                                                      const WorkerPointerVectorHooks& hooks = {});

/// Ensures at least one spare pointer slot in a WorkerOpaquePointerVector (original
/// VA 0x429CE0, RVA 0x29CE0, Decomp/native/worker_pointer_ensure_spare.S): checks
/// 1 spare slot, guards `0x3fffffff - size < 1` ("vector<T> too long"), computes 1.5x
/// geometric growth, and delegates to `hooks.reallocate` (or portable default).
bool ensure_worker_pointer_vector_spare(WorkerOpaquePointerVector& vector,
                                        const WorkerPointerVectorHooks& hooks = {});

/// Alias-aware pointer-vector append (original VA 0x42C2A0, RVA 0x2C2A0,
/// Decomp/native/worker_pointer_vector_append.S): if `value_ptr` lies inside
/// `[begin, end)`, preserves its element index across growth via
/// ensure_worker_pointer_vector_spare, writes when `end` is non-null, and advances `end`.
bool append_worker_pointer_vector(WorkerOpaquePointerVector& vector,
                                  void* const* value_ptr,
                                  const WorkerPointerVectorHooks& hooks = {});

/// Reserves `requested_capacity` across a WorkerQuadVectors container (original
/// VA 0x440CC0, RVA 0x40CC0, Decomp/native/worker_quad_vector_reserve.S) in exact
/// original order: u16_0 (+0x00), u16_2 (+0x18), u16_1 (+0x0c) with max 0x7fffffff,
/// then pairs (+0x24) with max 0x1fffffff via linked reallocate_worker_pair_vector.
bool reserve_worker_quad_vectors(WorkerQuadVectors& quad,
                                 std::uint32_t requested_capacity,
                                 const WorkerQuadVectorReserveHooks& hooks = {});

/// Updates transition rates, target values, modes, and dirty flags on a WorkerState
/// channel (original VA 0x4248E0, RVA 0x248E0, Decomp/native/worker_resource_parameter_update.S):
/// iterates `[0, 2)` when `sub_index == 2` or `[sub_index, sub_index + 1)` otherwise,
/// computing `rate = 1.0f / duration` (negated when `current > target_value` in ordered
/// IEEE-754 comparison) and marking `flag_bytes[channel * 3 + i]` and `[channel * 3 + 2]`
/// when `!(current == target_value)` or `mode != state_words[slot]`.
void update_worker_resource_parameter(WorkerState& state,
                                      float target_value,
                                      float duration,
                                      std::uint32_t mode,
                                      std::int32_t channel,
                                      std::int32_t sub_index);

/// Reinitializes a WorkerViewBinding's parent resource and view (original VA 0x421E50,
/// RVA 0x21E50, Decomp/native/worker_view_initialize.S): releases previous binding via
/// release_worker_view, allocates and constructs a 0x1d4-byte parent and 0xfc-byte view
/// with reference-counted slot assignment, sets `mode_180 = 4` and `flag_1c4 = flag`,
/// and attaches each non-null slot in `binding.slots[0..3]`.
void initialize_worker_view_owner(WorkerViewBinding& binding,
                                  std::uint8_t flag,
                                  const WorkerViewInitializeHooks& hooks = {});

/// Constructs an ApplicationWorkerObject in place (original VA 0x43F310, RVA 0x3F310,
/// Decomp/native/application_worker_construct.S): constructs 4 x 0x14-byte slots with
/// exception-safe reverse rollback, zeroes fields +0x54..+0x6f, initializes three empty
/// InlineNarrowText members, constructs embedded WorkerEmbedded (+0xb8) via linked
/// construct_worker_embedded, sets sub-vtable 0x9f9b98 and scalar defaults (preserving
/// untouched_13b), optionally assigns/prepares/initializes `name`, invokes
/// `initialize_resources`, and returns `&object`.
ApplicationWorkerObject* construct_application_worker_object(
    ApplicationWorkerObject& object,
    const char* name,
    const ApplicationWorkerConstructHooks& hooks = {});

/// Lazily allocates (0x13c bytes) and constructs the ApplicationWorkerObject singleton
/// (original VA 0x5280B0, RVA 0x1270B0, Decomp/native/application_worker_initialize_singleton.S),
/// storing the result (or null on allocation failure) into `*hooks.singleton_slot`.
ApplicationWorkerObject* initialize_application_worker_singleton(
    const char* name,
    const ApplicationWorkerSingletonHooks& hooks);

/// Stops the application worker queue context (original VA 0x491F50, RVA 0x91F50,
/// Decomp/native/application_worker_stop.S): sets `stop_requested = 1`, signals
/// `event_c0`, waits indefinitely on `thread_handle`, runs linked `stop_cleanup`,
/// invokes virtual `on_stopped` (slot +0x74), and dispatches a 0x28-byte stop request
/// (opcode 6) via linked `worker_request`.
void stop_application_worker(WorkerQueueContext& ctx,
                             const ApplicationWorkerStopHooks& hooks = {});

// ---------------------------------------------------------------------------
// Worker frame step, deferred queue processing, secondary worker thread
// creation, wide service error action, OpaqueRecord12 append, RequestRecord68
// reallocation, request buffer reservation, request texture pool prepare and
// resize, aux-target cleanup, and request opcode 0..7 dispatch
// (Decomp/native/{worker_frame_step,worker_queue,worker_thread_create_b,
//  worker_wide_service_action,record12_vector_append,record68_reallocate,
//  request_buffers_ensure_capacity,request_resource_prepare,resize_resources,
//  request_cleanup,request_dispatch}.S).
// ---------------------------------------------------------------------------

/// Explicit hooks for worker_frame_step (VA 0x492860, Decomp/native/worker_frame_step.S).
/// When collect_override / flush_override are null, linked collect_slot / flush_slot
/// are called directly using `thread_state` (and `clock` for flush).
struct WorkerFrameStepHooks {
    void (*query_performance_counter)(std::int64_t* out_counter, void* user_data) = nullptr;
    double frequency = 1.0; // original global 0xc00b50
    std::uint32_t (*collect_override)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    void (*update_worker)(WorkerQueueContext* ctx, std::uint32_t arg, void* user_data) = nullptr; // VA 0x4987c0
    void (*flush_override)(WorkerQueueContext* ctx, std::uint8_t flag, void* user_data) = nullptr;
    std::uint8_t* global_flag = nullptr; // original global 0xbfcbbb
    WorkerThreadState* thread_state = nullptr;
    WorkerClock* clock = nullptr;
    WorkerCollectHooks collect_hooks{};
    WorkerFlushHooks flush_hooks{};
    void* user_data = nullptr;
};

/// One 40-byte (0x28) queued record entry processed by process_worker_queue
/// (VA 0x528930, Decomp/native/worker_queue.S).
/// Uses InlineNarrowText (+0x00..+0x17) from common/types.hpp; when capacity >= 16,
/// text.buffer holds a heap `char*` via narrow_text_c_str().
struct WorkerQueuedRecord40 {
    InlineNarrowText text{};     // original +0x00..+0x17
    std::uint32_t field_18 = 0;  // original +0x18
    std::uint32_t second_1c = 0; // original +0x1c (3rd arg to dispatch_queue_record)
    std::uint32_t first_20 = 0;  // original +0x20 (1st arg to dispatch_queue_record)
    std::uint32_t field_24 = 0;  // original +0x24
};
static_assert(sizeof(WorkerQueuedRecord40) == 0x28u, "WorkerQueuedRecord40 size mismatch");

/// One 24-byte (0x18 on x86) deferred queue bucket in the lazily allocated
/// 3-bucket array at 0xbfcc6c (VA 0x528930, Decomp/native/worker_queue.S).
struct WorkerQueueBucket {
    std::uint8_t enabled = 0;              // original +0x00
    std::uint32_t counter_04 = 0;          // original +0x04
    std::uint32_t counter_08 = 0;          // original +0x08
    WorkerQueuedRecord40* begin = nullptr; // original +0x0c
    WorkerQueuedRecord40* end = nullptr;   // original +0x10
    WorkerQueuedRecord40* capacity_end = nullptr; // original +0x14
};

/// Explicit deallocation hook for destroy_worker_queue_record40_range
/// (VA 0x507f60, Decomp/native/narrow_record40_range_destroy.S).
struct WorkerRecord40DestroyHooks {
    void (*deallocate_text)(void* ptr, void* user_data) = nullptr; // operator delete IAT 0x92d4b0
    void* user_data = nullptr;
};

/// Explicit hooks for process_worker_queue (VA 0x528930, Decomp/native/worker_queue.S).
struct WorkerQueueProcessHooks {
    WorkerQueueContext* context = nullptr;               // original global 0xbfcc40
    WorkerQueueBucket** buckets_slot = nullptr;          // original global 0xbfcc6c
    const std::uint8_t* global_flag = nullptr;           // original global 0xbfcbbb
    std::uint8_t (*check_skip_index0)(WorkerQueueContext* ctx, void* user_data) = nullptr; // vtable +0x168
    WorkerQueueBucket* (*allocate_buckets)(void* user_data) = nullptr;                     // 3 buckets (0x48 bytes)
    void (*destroy_entry_range)(WorkerQueuedRecord40* first,
                                WorkerQueuedRecord40* last,
                                void* user_data) = nullptr; // VA 0x507f60; defaults to destroy_worker_queue_record40_range
    void (*deallocate_text)(void* ptr, void* user_data) = nullptr; // operator delete 0x92d4b0
    void (*dispatch_override)(WorkerQueueContext* ctx,
                              std::uint32_t first,
                              const char* text,
                              std::uint32_t second,
                              std::uint32_t bucket_index,
                              void* user_data) = nullptr;
    WorkerDispatchHooks dispatch_hooks{};
    void* user_data = nullptr;
};

/// Portable representation of the secondary worker thread object initialized by
/// create_secondary_worker_thread (VA 0x5a1850, Decomp/native/worker_thread_create_b.S).
struct SecondaryWorkerThread {
    std::uint32_t vtable_address = 0; // original +0x00 (set to 0xa05a8c)
    std::uint32_t priority = 0;       // original +0x04
    std::uint32_t thread_handle = 0;  // original +0x08
    std::uint32_t thread_id = 0;      // original +0x0c
    std::uint8_t critical_section[0x18]{}; // original +0x10..+0x27
    std::uint32_t event_28 = 0;       // original +0x28
    std::uint32_t event_2c = 0;       // original +0x2c
    std::uint32_t field_30 = 0;       // original +0x30 (set to 0xffffffff)
    std::uint32_t field_34 = 0;       // original +0x34 (set to 0xffffffff)
    std::uint32_t field_38 = 0;       // original +0x38
    std::uint32_t field_3c = 0;       // original +0x3c
    std::uint32_t field_40 = 0;       // original +0x40
    std::uint32_t field_44 = 0;       // original +0x44
    std::uint32_t field_1048 = 0;     // original +0x1048
    std::uint8_t flag_104c = 0;       // original +0x104c
    std::uint8_t flag_104d = 0;       // original +0x104d
};

/// Explicit hooks for create_secondary_worker_thread (VA 0x5a1850).
struct SecondaryWorkerThreadHooks {
    int (*initialize_critical_section_and_spin_count)(void* cs,
                                                      std::uint32_t spin_count,
                                                      void* user_data) = nullptr;
    std::uint32_t (*create_event)(void* security_attributes,
                                  int manual_reset,
                                  int initial_state,
                                  const char* name,
                                  void* user_data) = nullptr;
    std::uint32_t (*begin_thread)(void* security_attributes,
                                  std::uint32_t stack_size,
                                  std::uint32_t entry_address,
                                  SecondaryWorkerThread* worker,
                                  std::uint32_t init_flags,
                                  std::uint32_t* out_thread_id,
                                  void* user_data) = nullptr;
    int (*set_thread_priority)(std::uint32_t thread_handle,
                               int win32_priority,
                               void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Portable MSVC-style UTF-16 SSO string (threshold capacity < 8 inline, >= 8 heap;
/// VA 0x44f5b0, Decomp/native/worker_wide_service_action.S).
struct WorkerWideText {
    char16_t inline_buf[8]{};
    char16_t* heap_buf = nullptr;
    std::uint32_t length = 0;
    std::uint32_t capacity = 7;
};

/// Explicit hooks for show_worker_wide_service_error (VA 0x44f5b0).
struct WorkerWideServiceErrorHooks {
    void* (*get_service)(void* user_data) = nullptr; // VA 0x6d86bb
    const char16_t* (*get_service_title)(void* service,
                                         std::uint32_t flag,
                                         void* user_data) = nullptr; // vtable +0xc
    void (*construct_wide_string)(WorkerWideText* out,
                                  const char16_t* source,
                                  void* user_data) = nullptr; // VA 0x44f490
    int (*message_box_w)(void* hwnd,
                         const char16_t* text,
                         const char16_t* caption,
                         std::uint32_t flags,
                         void* user_data) = nullptr; // MessageBoxW 0x92d594
    void (*deallocate_wide)(void* ptr, void* user_data) = nullptr; // operator delete 0x92d4b0
    void* user_data = nullptr;
};

/// Opaque 68-byte (0x44) request buffer record (VA 0x509dc0,
/// Decomp/native/record68_reallocate.S).
struct RequestRecord68 {
    std::uint8_t bytes[68]{};
};
static_assert(sizeof(RequestRecord68) == 68u, "RequestRecord68 size mismatch");

/// Three-pointer dynamic vector of 68-byte request records (VA 0x509dc0).
struct RequestRecord68Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

/// Three-pointer dynamic vector of 32-bit request buffer indices (VAs 0x509be0, 0x528d10).
struct RequestU32Vector {
    std::uint32_t* begin = nullptr;
    std::uint32_t* end = nullptr;
    std::uint32_t* capacity_end = nullptr;
};

/// Explicit hooks for reallocate_request_record68_vector (VA 0x509dc0).
struct RequestRecord68VectorHooks {
    void* (*allocate)(std::uint32_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    std::uint8_t* (*copy_range)(const std::uint8_t* first,
                                const std::uint8_t* last,
                                std::uint8_t* destination,
                                void* user_data) = nullptr; // VA 0x509e60
    void* user_data = nullptr;
};

/// Three-vector request buffer set managed by ensure_request_buffers_capacity
/// (VA 0x509be0, Decomp/native/request_buffers_ensure_capacity.S; global 0xbfcc70).
struct RequestBufferSet {
    RequestU32Vector primary_u32_00{};     // original +0x00..+0x0b (min 0x200)
    RequestRecord68Vector records68_0c{};  // original +0x0c..+0x17 (min 0x400)
    RequestU32Vector secondary_u32_18{};   // original +0x18..+0x23 (min 0x1000)
};

/// Explicit hooks for ensure_request_buffers_capacity (VA 0x509be0).
struct RequestBufferEnsureHooks {
    bool (*reallocate_record68_override)(RequestRecord68Vector* vec,
                                         std::uint32_t capacity,
                                         void* user_data) = nullptr;
    bool (*reallocate_u32)(RequestU32Vector* vec,
                           std::uint32_t capacity,
                           void* user_data) = nullptr; // VA 0x426800
    RequestRecord68VectorHooks record68_hooks{};
    void* user_data = nullptr;
};

/// One 20-byte (on x86) render-target texture slot in RequestResourcePool
/// (VAs 0x528d10, 0x528f80; Decomp/native/request_resource_prepare.S, resize_resources.S).
struct RequestTextureEntry {
    void* texture = nullptr;              // original +0x00 (COM pointer)
    std::uint32_t field_04 = 0;           // original +0x04 (cleared to 0)
    std::uint32_t field_08 = 0;           // original +0x08 (cleared to 0)
    std::uint32_t field_0c = 0;           // original +0x0c
    std::uint32_t field_10 = 0xffffffffu; // original +0x10 (set to -1)
};

/// Three-pointer dynamic vector of RequestTextureEntry slots (VAs 0x528d10, 0x528f80).
struct RequestTextureEntryVector {
    RequestTextureEntry* begin = nullptr;
    RequestTextureEntry* end = nullptr;
    RequestTextureEntry* capacity_end = nullptr;
};

/// Request resource pool object at global 0xbfcd00 (VAs 0x528d10, 0x528f80).
struct RequestResourcePool {
    RequestTextureEntryVector entries_0c{};  // original +0x0c..+0x17
    WorkerRecord40Vector records40_18{};     // original +0x18..+0x23 (min 0x4000)
    RequestU32Vector words_24{};             // original +0x24..+0x2f (min 0x4000)
    WorkerRecord40Vector records40_30{};     // original +0x30..+0x3b (min 0x40)
    float texture_scale_40 = 1.0f;           // original +0x40
    std::uint8_t dirty_flag_44 = 0;          // original +0x44
};

/// Explicit hooks for prepare_request_resources (VA 0x528d10).
struct RequestResourcePrepareHooks {
    void* device = nullptr;                // original [0xbfcc44]+0x78
    float base_texture_size_a06800 = 1.0f; // external rodata 0xa06800 (not guessed)
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    bool (*reallocate_entries)(RequestTextureEntryVector* vec,
                               std::uint32_t capacity,
                               void* user_data) = nullptr; // VA 0x52c750
    bool (*reallocate_records40_18)(WorkerRecord40Vector* vec,
                                    std::uint32_t capacity,
                                    void* user_data) = nullptr; // VA 0x429850
    bool (*reallocate_u32)(RequestU32Vector* vec,
                           std::uint32_t capacity,
                           void* user_data) = nullptr; // VA 0x426800
    bool (*reallocate_records40_30)(WorkerRecord40Vector* vec,
                                    std::uint32_t capacity,
                                    void* user_data) = nullptr; // VA 0x52c880
    std::uint32_t (*convert_size)(float scaled, void* user_data) = nullptr; // VA 0x8f8f50
    std::int32_t (*create_texture)(void* device,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t levels,
                                   std::uint32_t usage,
                                   std::uint32_t format,
                                   std::uint32_t pool,
                                   void** out_texture,
                                   void* shared_handle,
                                   void* user_data) = nullptr; // device vtable +0x5c
    void (*append_entry)(RequestTextureEntryVector* vec,
                         const RequestTextureEntry* entry,
                         void* user_data) = nullptr; // VA 0x52c610
    void* user_data = nullptr;
};

/// Explicit hooks for resize_request_resources (VA 0x528f80).
struct RequestResourceResizeHooks {
    void* device = nullptr;                // original [0xbfcc44]+0x78
    float base_texture_size_a06800 = 1.0f; // external rodata 0xa06800 (not guessed)
    void (*release_texture)(void* texture, void* user_data) = nullptr; // COM vtable +0x08
    std::uint32_t (*convert_size)(float scaled, void* user_data) = nullptr; // VA 0x8f8f50
    std::int32_t (*create_texture)(void* device,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t levels,
                                   std::uint32_t usage,
                                   std::uint32_t format,
                                   std::uint32_t pool,
                                   void** out_texture,
                                   void* shared_handle,
                                   void* user_data) = nullptr; // device vtable +0x5c
    void* user_data = nullptr;
};

/// State fields accessed by cleanup_request_aux_targets (VA 0x4a1bc0) and
/// dispatch_worker_request (VA 0x4a1900) on the main graphics/request owner.
struct RequestDispatchState {
    std::uint32_t max_anisotropy_ec = 0;  // original +0x0ec
    std::uint32_t width_1b8 = 0;          // original +0x1b8
    std::uint32_t height_1bc = 0;         // original +0x1bc
    void* aux_a_texture_43c = nullptr;    // original +0x43c
    void* aux_a_surface_440 = nullptr;    // original +0x440
    void* aux_b_texture_444 = nullptr;    // original +0x444
    void* aux_b_surface_448 = nullptr;    // original +0x448
    std::uint32_t counter_4cc = 0;        // original +0x4cc
    std::uint32_t anisotropy_9a4 = 0;     // original +0x9a4
    std::uint8_t sampler_filter_9a8 = 0;  // original +0x9a8
    std::uint8_t flag_a5c = 0;            // original +0xa5c
    std::uint8_t flag_a5d = 0;            // original +0xa5d
    std::uint8_t aux_a_enabled_a5e = 0;   // original +0xa5e
    std::uint8_t aux_b_enabled_a5f = 0;   // original +0xa5f
    std::uint8_t flag_a60 = 0;            // original +0xa60
    std::uint8_t effect_enabled_a74 = 0;  // original +0xa74
    std::uint8_t shutting_down_ba0 = 0;   // original +0xba0
};

/// Target object mutated by dispatch_worker_request opcode 7 (VA 0x4a1900).
struct WorkerRequestTarget7 {
    std::uint8_t byte_1e = 0; // original +0x1e
    std::uint8_t byte_1f = 0; // original +0x1f
    std::uint8_t byte_20 = 0; // original +0x20
};

/// Unified payload structure for dispatch_worker_request opcodes 0..7
/// (VA 0x4a1900, Decomp/native/request_dispatch.S).
struct WorkerRequestPayload {
    std::uint32_t opcode = 0; // +0x00 (0..7)
    // Case 0 fields:
    std::uint8_t flag_08 = 0;              // +0x08 (also case 4 flag_a5d, case 7 byte_1e)
    std::int32_t resource_count_0c = 0;    // +0x0c (also case 4 requested anisotropy)
    std::uint32_t arg_10 = 0;              // +0x10 (also case 4 sampler_filter_10 in low byte)
    std::uint8_t arg_16 = 0;               // +0x16
    std::uint8_t arg_17 = 0;               // +0x17
    std::uint8_t arg_18 = 0;               // +0x18
    std::uint8_t arg_19 = 0;               // +0x19
    std::uint8_t arg_1a = 0;               // +0x1a
    std::uint8_t arg_1b = 0;               // +0x1b
    std::uint32_t arg_1c = 0;              // +0x1c
    std::uint32_t arg_20 = 0;              // +0x20
    // Case 1 fields:
    std::uint8_t case1_flag_04 = 0;        // +0x04
    std::uint8_t case1_flag_05 = 0;        // +0x05
    std::uint8_t case1_flag_06 = 0;        // +0x06
    // Case 4 / Case 5 dword at +0x04:
    std::uint32_t dword_04 = 0;            // +0x04 (case 4 manager_setting, case 5 scale_index)
    // Case 7 fields:
    WorkerRequestTarget7* target_04 = nullptr; // +0x04
    std::uint8_t byte_09 = 0;              // +0x09
    std::uint8_t byte_0a = 0;              // +0x0a
};

/// External rodata scale table for dispatch_worker_request case 5 (VA 0x4a1900).
/// Known constants: scale_1 = 0.5f (0xa06508), scale_default = 1.0f (0xa06558),
/// scale_3 = 2.0f (0xa06618). Unresolved rodata slots 0xa064e0 and 0xa066f8 are
/// parameterized explicitly rather than guessed.
struct RequestDispatchCase5Scales {
    float scale_0_a064e0 = 0.0f;
    float scale_1_a06508 = kRequestDispatchCase5Scale1;
    float scale_default_a06558 = kRequestDispatchCase5ScaleDefault;
    float scale_3_a06618 = kRequestDispatchCase5Scale3;
    float scale_4_a066f8 = 0.0f;
};

/// Explicit hooks for cleanup_request_aux_targets (VA 0x4a1bc0).
struct RequestCleanupHooks {
    void (*release_com)(void* resource, void* user_data) = nullptr; // COM vtable +0x08
    void* user_data = nullptr;
};

/// Explicit hooks for dispatch_worker_request (VA 0x4a1900).
struct RequestDispatchHooks {
    // Linked subsystem objects:
    RequestResourcePool* resource_pool = nullptr; // original global 0xbfcd00
    RequestBufferSet* buffer_set = nullptr;       // original global 0xbfcc70
    std::uint32_t* manager_setting_260 = nullptr; // original [0xbfcd0c]+0x260
    RequestDispatchCase5Scales case5_scales{};
    // Case 0 callbacks:
    void (*init_subsystem_5367c0)(std::uint32_t width,
                                  std::uint32_t height,
                                  std::uint8_t arg_16,
                                  RequestDispatchState* state,
                                  std::uint8_t arg_17,
                                  std::uint8_t arg_18,
                                  std::uint8_t arg_19,
                                  std::uint32_t arg_1c,
                                  std::uint32_t arg_20,
                                  void* user_data) = nullptr;
    void (*init_subsystem_52f560)(void* user_data) = nullptr;
    void (*prepare_resources_override)(RequestResourcePool* pool,
                                       std::int32_t count,
                                       void* user_data) = nullptr;
    void (*init_subsystem_540a00)(std::uint32_t arg_10, void* user_data) = nullptr;
    void (*ensure_buffers_override)(RequestBufferSet* buffers, void* user_data) = nullptr;
    std::uint8_t (*create_aux_target_a)(RequestDispatchState* state, void* user_data) = nullptr; // VA 0x4a56c0
    std::uint8_t (*create_aux_target_b)(RequestDispatchState* state, void* user_data) = nullptr; // VA 0x4a5850
    std::uint8_t (*create_effect_target)(RequestDispatchState* state, void* user_data) = nullptr; // VA 0x4a6330
    // Case 1 callbacks:
    void (*release_buffers_509c50)(RequestBufferSet* buffers, void* user_data) = nullptr;
    void (*cleanup_subsystem_540bc0)(void* user_data) = nullptr;
    void (*cleanup_subsystem_528e40)(RequestResourcePool* pool, void* user_data) = nullptr;
    void (*cleanup_subsystem_52f5b0)(void* user_data) = nullptr;
    void (*cleanup_subsystem_537530)(void* user_data) = nullptr;
    std::uint8_t (*cleanup_override)(RequestDispatchState* state, void* user_data) = nullptr;
    // Case 2 / Case 3 callbacks:
    std::uint8_t (*handle_case2)(RequestDispatchState* state,
                                 const WorkerRequestPayload* payload,
                                 void* user_data) = nullptr; // VA 0x4a1cd0
    std::uint8_t (*handle_case3)(RequestDispatchState* state,
                                 const WorkerRequestPayload* payload,
                                 void* user_data) = nullptr; // VA 0x4a2130
    // Case 4 callback:
    void (*apply_sampler_state)(RequestDispatchState* state,
                                std::uint32_t stage,
                                std::uint32_t arg2,
                                std::uint32_t arg3,
                                void* user_data) = nullptr; // VA 0x4adb10
    // Case 5 callback:
    std::uint8_t (*resize_resources_override)(RequestResourcePool* pool,
                                              float scale,
                                              std::uint8_t allow_fallback,
                                              void* user_data) = nullptr;
    // Case 7 callback:
    std::uint8_t (*handle_case7)(WorkerRequestTarget7* target, void* user_data) = nullptr; // VA 0x525560
    // Linked sub-hooks:
    RequestResourcePrepareHooks resource_prepare_hooks{};
    RequestBufferEnsureHooks buffer_ensure_hooks{};
    RequestCleanupHooks cleanup_hooks{};
    RequestResourceResizeHooks resource_resize_hooks{};
    void* user_data = nullptr;
};

/// Executes one worker frame timing/collect/update/flush step (original VA 0x492860,
/// RVA 0x92860, Decomp/native/worker_frame_step.S): returns 1 immediately when
/// `ctx.active != 0`; otherwise samples QPC three times around linked `collect_slot`,
/// `update_worker(0)`, and linked `flush_slot(0)`, updates `frame_result_24`,
/// `last_counter_ms_98`, `frame_delta_seconds_9c` (divided by 1000.0f), sets
/// `frame_state_90 = 4`, publishes `(flags_0c >> 3) & 1` to `*hooks.global_flag`,
/// and returns `frame_result_24`.
std::uint32_t worker_frame_step(WorkerQueueContext& ctx,
                                const WorkerFrameStepHooks& hooks = {});

/// Destroys the embedded narrow-string storage (+0x00..+0x17) in each 40-byte
/// queued worker record in `[first, last)` (original VA 0x507f60..0x507fa2,
/// RVA 0x107f60, Decomp/native/narrow_record40_range_destroy.S): returns
/// immediately when `first == last` without touching memory or invoking hooks;
/// otherwise frees the heap pointer at `+0x00` whenever unsigned `capacity >= 16`
/// via `hooks.deallocate_text` (or `::operator delete`), then resets
/// `capacity = 15`, `length = 0`, and `buffer[0] = 0` while preserving
/// `buffer[1..15]` and trailing fields `+0x18..+0x27`.
void destroy_worker_queue_record40_range(WorkerQueuedRecord40* first,
                                         WorkerQueuedRecord40* last,
                                         const WorkerRecord40DestroyHooks& hooks = {});

/// Processes one deferred queue bucket (original VA 0x528930, RVA 0x127930,
/// Decomp/native/worker_queue.S): skips bucket 0 when `check_skip_index0` returns
/// nonzero, lazily allocates the 3-bucket array, copies `*hooks.global_flag` to
/// `bucket.enabled`, clears when disabled, or dispatches every 40-byte entry via
/// linked `dispatch_queue_record` (re-reading begin/end each step) and releases
/// heap strings before resetting counters and `end = begin`.
void process_worker_queue(std::uint32_t bucket_index,
                          const WorkerQueueProcessHooks& hooks = {});

/// Initializes a SecondaryWorkerThread (original VA 0x5a1850, RVA 0x1a0850,
/// Decomp/native/worker_thread_create_b.S): sets vtable 0xa05a8c, initializes the
/// critical section with spin count 0x80001000, sets sentinel fields, creates two
/// auto-reset events, launches `_beginthreadex` with entry 0x48dc50, and maps
/// priority {0,1,2,other} -> {-1,0,1,0} when handle != 0xffffffff, returning `&worker`.
SecondaryWorkerThread* create_secondary_worker_thread(
    SecondaryWorkerThread& worker,
    const SecondaryWorkerThreadHooks& hooks = {});

/// Displays a wide error message box for a worker service error (original VA 0x44f5b0,
/// RVA 0x4f5b0, Decomp/native/worker_wide_service_action.S): queries the service and
/// vtable slot +0xc with flag 1, constructs a local WorkerWideText caption, calls
/// MessageBoxW(nullptr, message, caption, 0x10), and frees the caption buffer if heap.
void show_worker_wide_service_error(const WorkerWideText& message,
                                    const WorkerWideServiceErrorHooks& hooks = {});

/// Alias-aware append of one OpaqueRecord12 into an OpaqueRecord12Vector (original
/// VA 0x4295d0, RVA 0x295d0, Decomp/native/record12_vector_append.S): preserves
/// element index when `value` aliases `[begin, end)`, grows via linked
/// `ensure_opaque_record12_vector_spare`, copies 8+4 bytes when `end` is non-null,
/// and advances `end` by 12. Completes all `Decomp/native/record12_*.S` routines.
bool append_opaque_record12(OpaqueRecord12Vector& vector,
                            const OpaqueRecord12* value,
                            const OpaqueRecord12VectorHooks& hooks = {});

/// Reallocates a RequestRecord68Vector to `capacity` 68-byte records (original
/// VA 0x509dc0, RVA 0x109dc0, Decomp/native/record68_reallocate.S): guards
/// `capacity > 0x03c3c3c3`, allocates `capacity * 68` bytes, copies existing records,
/// frees old storage, and updates `begin`/`capacity_end`/`end`. Completes all
/// `Decomp/native/record68_*.S` routines.
bool reallocate_request_record68_vector(RequestRecord68Vector& vector,
                                        std::uint32_t capacity,
                                        const RequestRecord68VectorHooks& hooks = {});

/// Ensures minimum capacities across a RequestBufferSet (original VA 0x509be0,
/// RVA 0x109be0, Decomp/native/request_buffers_ensure_capacity.S) in exact order:
/// `records68_0c` >= 0x400 via linked `reallocate_request_record68_vector`,
/// `secondary_u32_18` >= 0x1000, and `primary_u32_00` >= 0x200.
bool ensure_request_buffers_capacity(RequestBufferSet& buffers,
                                     const RequestBufferEnsureHooks& hooks = {});

/// Reserves request resource vectors and creates `count` square render-target
/// textures (original VA 0x528d10, RVA 0x127d10,
/// Decomp/native/request_resource_prepare.S): returns immediately for `count <= 0`,
/// reserves `entries_0c` (guarding `> 0x0ccccccc`), `records40_18` (0x4000),
/// `words_24` (0x4000), and `records40_30` (0x40), clears `dirty_flag_44`, and
/// appends each succeeded A8R8G8B8 render-target texture entry.
bool prepare_request_resources(RequestResourcePool& pool,
                               std::int32_t count,
                               const RequestResourcePrepareHooks& hooks = {});

/// Releases and recreates all render-target textures in `pool.entries_0c` at a new
/// scale (original VA 0x528f80, RVA 0x127f80, Decomp/native/resize_resources.S):
/// recursively restores the previous scale with `allow_fallback = 0` and returns 0
/// on failure when `allow_fallback != 0`, and retries the current slot without
/// advancing when `allow_fallback == 0`.
std::uint8_t resize_request_resources(RequestResourcePool& pool,
                                      float new_scale,
                                      std::uint8_t allow_fallback,
                                      const RequestResourceResizeHooks& hooks = {});

/// Releases and zeroes the four auxiliary render-target COM pointers on
/// RequestDispatchState in exact original order (+0x440, +0x43c, +0x448, +0x444;
/// original VA 0x4a1bc0, RVA 0xa1bc0, Decomp/native/request_cleanup.S), returning 1.
std::uint8_t cleanup_request_aux_targets(RequestDispatchState& state,
                                         const RequestCleanupHooks& hooks = {});

/// Dispatches synchronous worker request opcodes 0..7 on RequestDispatchState
/// (original VA 0x4a1900, RVA 0xa1900, Decomp/native/request_dispatch.S), linking
/// `prepare_request_resources`, `ensure_request_buffers_capacity`,
/// `cleanup_request_aux_targets`, and `resize_request_resources`, and returning 0
/// for out-of-range opcodes (> 7).
std::uint8_t dispatch_worker_request(RequestDispatchState& state,
                                     const WorkerRequestPayload& payload,
                                     const RequestDispatchHooks& hooks = {});

// ---------------------------------------------------------------------------
// Remaining worker completion cluster: record12 copy-construct range,
// view-pointer introsort, view-resource constructor, model-viewer resource
// path & full resource initialization, frame update & buffer reset, and main
// application-worker lifecycle/loop
// (Decomp/native/{worker_record12_copy_construct_range,worker_view_pointer_sort,
//  worker_view_resource_construct,worker_resource_initialize,
//  worker_initialize_resources,worker_frame_update,application_worker}.S).
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kWorkerRecord12PoolTableAddress = 0x00baac0cu;
inline constexpr std::uint32_t kWorkerViewResourceVbtable = 0x009fa5d0u;
inline constexpr std::uint32_t kWorkerViewResourceBaseVtable = 0x00ba20bcu;
inline constexpr std::uint32_t kWorkerViewResourceDerivedVtable = 0x009fa5dcu;
inline constexpr std::uint32_t kWorkerViewResourceDefaultFlags = 0x26ffu;
inline constexpr std::uint32_t kAppWorkerSecondaryServiceVtable = 0x00a0103cu;
inline constexpr std::uint32_t kAppWorkerObject4AVtable = 0x00a00fe0u;
inline constexpr std::uint32_t kAppWorkerObject4BVtable = 0x00a0123cu;
inline constexpr std::size_t kWorkerInitializeManagerCount = 10u;

/// Explicit hooks for copy_construct_worker_record12_range (VA 0x41DCB0,
/// Decomp/native/worker_record12_copy_construct_range.S).
/// Supports exact lazy singleton initialization via `pool_slot` +
/// `allocate_pool`/`construct_pool` (original global 0xc0d3d8, 0x58 bytes)
/// or direct `get_pool` lookup, plus rollback via `destroy_one` or linked
/// `destroy_worker_record12`.
struct WorkerRecord12CopyConstructHooks {
    WorkerResourceNamePool** pool_slot = nullptr; // original 0xc0d3d8
    void* (*allocate_pool)(std::size_t bytes, void* user_data) = nullptr;
    WorkerResourceNamePool* (*construct_pool)(void* memory,
                                              std::uint32_t table_address,
                                              void* user_data) = nullptr; // VA 0x417810
    WorkerResourceNamePool* (*get_pool)(void* user_data) = nullptr;
    void (*destroy_one)(WorkerRecord12* record, void* user_data) = nullptr; // VA 0x41dde0
    WorkerRecord12DestroyHooks destroy_hooks{};
    void* user_data = nullptr;
};

/// Partition boundary pair returned by the 3-way partition helper (VA 0x42C400)
/// invoked by worker_view_pointer_sort (VA 0x42C310).
struct WorkerViewPartitionPair {
    WorkerViewSortItem** first = nullptr;
    WorkerViewSortItem** last = nullptr;
};

/// Explicit hooks for worker_view_pointer_sort (VA 0x42C310,
/// Decomp/native/worker_view_pointer_sort.S). When null, the integrated
/// 3-way Dutch-flag partition (via linked `worker_view_pivot_order`),
/// `worker_view_pointer_small_sort`, `worker_view_heap_prepare`, and
/// `worker_view_heap_finish` routines are used directly.
struct WorkerViewPointerSortHooks {
    WorkerViewPartitionPair (*partition)(WorkerViewSortItem** first,
                                         WorkerViewSortItem** last,
                                         std::uintptr_t context,
                                         void* user_data) = nullptr; // VA 0x42c400
    void (*small_sort)(WorkerViewSortItem** first,
                       WorkerViewSortItem** last,
                       void* user_data) = nullptr; // VA 0x42c920
    void (*heap_prepare)(WorkerViewSortItem** first,
                         WorkerViewSortItem** last,
                         void* user_data) = nullptr; // VA 0x42c7d0
    void (*heap_finish)(WorkerViewSortItem** first,
                        WorkerViewSortItem** last,
                        std::uintptr_t context,
                        void* user_data) = nullptr; // VA 0x42c8c0
    void* user_data = nullptr;
};

/// One 0x3c-byte (15-float) directional light block inside WorkerViewResource
/// (original offsets +0x04, +0x40, +0x7c, +0xb8; VA 0x4571F0).
struct WorkerViewLightBlock {
    float direction[3]{}; // default {0.0f, -1.0f, 0.0f}
    float color0[4]{};    // default {1.0f, 1.0f, 1.0f, 1.0f}
    float color1[4]{};    // default {1.0f, 1.0f, 1.0f, 1.0f}
    float color2[4]{};    // default {1.0f, 1.0f, 1.0f, 1.0f}
};
static_assert(sizeof(WorkerViewLightBlock) == 0x3cu, "WorkerViewLightBlock size mismatch");

/// One 0x2c-byte fog/range block inside WorkerViewResource
/// (original offsets +0xf4 and +0x120; VA 0x4571F0).
struct WorkerViewFogBlock {
    float color[4]{};            // default {1.0f, 1.0f, 1.0f, 1.0f}
    float near_distance = 0.0f;  // default 100.0f
    float far_distance = 0.0f;   // default 1000.0f
    float range_param = 0.0f;    // default 100.0f
    float extra[3]{};            // default {0.0f, 0.0f, 0.0f}
    std::uint8_t enabled = 0;    // default 0
    std::uint8_t padding[3]{};
};
static_assert(sizeof(WorkerViewFogBlock) == 0x2cu, "WorkerViewFogBlock size mismatch");

/// Portable representation of the 0x1d4-byte viewport/camera resource
/// constructed by construct_worker_view_resource (VA 0x4571F0,
/// Decomp/native/worker_view_resource_construct.S).
/// Preserves exact prefix field offsets through `priority_188` (+0x188) so the
/// priority key offset matches `kWorkerViewSortKeyOffset`.
struct WorkerViewResource {
    std::uint32_t vbtable_address_00 = 0; // original +0x00 (0x009fa5d0)
    WorkerViewLightBlock lights[4]{};     // original +0x04..+0xf3
    WorkerViewFogBlock fogs[2]{};         // original +0xf4..+0x14b
    std::uint32_t field_14c = 0;          // original +0x14c
    std::uint32_t field_150 = 0;          // original +0x150
    std::uint32_t field_154 = 0;          // original +0x154 (0xc)
    std::uint32_t target_kind_158 = 0;    // original +0x158
    std::int32_t name_handle_15c = -1;    // original +0x15c
    float viewport_width_160 = 0.0f;      // original +0x160
    float viewport_height_164 = 0.0f;     // original +0x164
    float viewport_x_168 = 0.0f;          // original +0x168
    float viewport_y_16c = 0.0f;          // original +0x16c
    float scale_x_170 = 0.0f;             // original +0x170 (1.0f)
    float scale_y_174 = 0.0f;             // original +0x174 (1.0f)
    std::uint32_t field_178 = 0;          // original +0x178
    std::uint32_t field_17c = 0;          // original +0x17c
    std::uint32_t flags_180 = 0;          // original +0x180 (0x26ff)
    std::uint32_t field_184 = 0;          // original +0x184
    std::int32_t priority_188 = 0;        // original +0x188
    std::int32_t rect_left_18c = 0;       // original +0x18c
    std::int32_t rect_top_190 = 0;        // original +0x190
    std::int32_t rect_right_194 = 0;      // original +0x194
    std::int32_t rect_bottom_198 = 0;     // original +0x198
    std::int32_t rect_left_alt_19c = 0;   // original +0x19c
    std::int32_t rect_top_alt_1a0 = 0;    // original +0x1a0
    std::int32_t rect_right_alt_1a4 = 0;  // original +0x1a4
    std::int32_t rect_bottom_alt_1a8 = 0; // original +0x1a8
    WorkerView* view_1ac = nullptr;       // original +0x1ac
    WorkerViewPointerVector children_1b0{}; // original +0x1b0..+0x1bb
    std::uint32_t field_1bc = 0;          // original +0x1bc
    std::uint32_t field_1c0 = 0;          // original +0x1c0
    std::uint8_t flag_1c4 = 0;            // original +0x1c4 (1)
    std::uint8_t flag_1c5 = 0;            // original +0x1c5 (0)
    std::uint8_t flag_1c6 = 0;            // original +0x1c6 (0)
    std::uint32_t virtual_base_vtable_1cc = 0; // original +0x1cc (0xba20bc -> 0x9fa5dc)
    std::uint32_t virtual_base_refcount_1d0 = 0; // original +0x1d0 (0)
};
static_assert(offsetof(WorkerViewResource, priority_188) == kWorkerViewSortKeyOffset,
              "WorkerViewResource priority_188 offset mismatch");

/// Explicit hooks for construct_worker_view_resource (VA 0x4571F0,
/// Decomp/native/worker_view_resource_construct.S).
struct WorkerViewResourceConstructHooks {
    WorkerResourceNamePool* (*get_name_pool)(void* user_data) = nullptr; // VA 0x417270
    void (*remove_name_handle)(WorkerResourceNamePool* pool,
                               std::int32_t handle,
                               void* user_data) = nullptr; // VA 0x41c090
    const std::uint8_t* string_pool_base = nullptr;        // original global 0xbfcb38
    void (*format_label)(InlineNarrowText* out,
                         const char* fmt,
                         const char* name,
                         std::uint32_t target_kind,
                         std::uint32_t arg_14c,
                         void* user_data) = nullptr; // VA 0x4571b0
    void (*deallocate_label)(void* ptr, void* user_data) = nullptr;
    WorkerPointerVectorPair** view_list_slot = nullptr; // original global 0xbfcb48
    void* (*allocate_view_list)(std::size_t bytes, void* user_data) = nullptr; // 0x18 bytes
    std::uint8_t (*is_view_list_deferred)(void* user_data) = nullptr; // 0xc0d408 vtable +0x168
    void (*query_target_dimensions)(std::uint32_t target_kind,
                                    float* out_width,
                                    float* out_height,
                                    void* user_data) = nullptr; // 0xc0d408 vtable +0x10
    void (*on_length_error)(const char* message, void* user_data) = nullptr;
    void (*sort_views_override)(WorkerOpaquePointerVector* list,
                                std::uintptr_t context,
                                void* user_data) = nullptr;
    WorkerPointerVectorHooks view_list_hooks{};
    WorkerViewPointerSortHooks sort_hooks{};
    WorkerViewVectorHooks children_vector_hooks{};
    void* user_data = nullptr;
};

/// Explicit hooks for initialize_worker_resource_paths (VA 0x43FD90,
/// Decomp/native/worker_resource_initialize.S).
struct WorkerResourcePathInitHooks {
    void (*deallocate_text)(void* ptr, void* user_data) = nullptr;
    void* (*allocate_text)(std::size_t bytes, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Explicit hooks for initialize_worker_resources (VA 0x43F480,
/// Decomp/native/worker_initialize_resources.S).
struct WorkerInitializeResourcesHooks {
    /// Returns the WorkerQuadVectors (+0x4) of resource manager `index` (0..9)
    /// in exact original order: 0x417540 (0x400), 0x417150 (0x200),
    /// 0x4170c0 (0x200), 0x4171e0 (0x20), 0x417270 (0x20), 0x417300 (0x20),
    /// 0x417390 (0x140), 0x417420 (0x400), 0x4174b0 (0x28), 0x4176f0 (0x200).
    WorkerQuadVectors* (*get_manager_quad)(std::size_t index, void* user_data) = nullptr;
    bool (*reserve_quad_override)(WorkerQuadVectors* quad,
                                  std::uint32_t capacity,
                                  void* user_data) = nullptr;
    WorkerQuadVectorReserveHooks quad_hooks{};
    WorkerRecord12Vector** record12_vector_slot = nullptr; // original 0xc0d404
    void* (*allocate_record12_vector)(std::size_t bytes, void* user_data) = nullptr; // 0x10 bytes
    bool (*reallocate_record12_override)(WorkerRecord12Vector* vec,
                                         std::uint32_t capacity,
                                         void* user_data) = nullptr;
    WorkerRecord12VectorHooks record12_hooks{};
    void (*set_clear_color)(const float color[4],
                            std::uint32_t arg,
                            void* user_data) = nullptr; // 0xc0d408 vtable +0x20
    WorkerState* worker_state = nullptr;                // original 0xbfbaac
    void (*update_parameter_override)(WorkerState* state,
                                      float target,
                                      float duration,
                                      std::uint32_t mode,
                                      std::int32_t channel,
                                      std::int32_t sub_index,
                                      void* user_data) = nullptr; // VA 0x4248e0
    void (*normalize_vec3)(float vec[3], void* user_data) = nullptr; // VA 0x426d90
    WorkerViewResource** view_resource_slot = nullptr;               // original object+0x00
    void* (*allocate_view_resource)(std::size_t bytes, void* user_data) = nullptr; // 0x1d4 bytes
    WorkerViewResource* (*construct_view_resource_override)(void* memory,
                                                            WorkerResourceNameHandle name_handle,
                                                            std::int32_t priority,
                                                            std::uint32_t capacity,
                                                            std::uint32_t arg_14c,
                                                            std::uint32_t target_kind,
                                                            int init_vb,
                                                            void* user_data) = nullptr;
    void (*release_view_resource)(WorkerViewResource* res, void* user_data) = nullptr;
    WorkerViewResourceConstructHooks view_resource_hooks{};
    WorkerResourceNameHandleHooks name_handle_hooks{};
    void* (*allocate_view)(std::size_t bytes, void* user_data) = nullptr; // 0xfc bytes
    WorkerView* (*construct_view_override)(void* memory,
                                           int init_vb,
                                           void* user_data) = nullptr;
    void (*release_view)(WorkerView* view, void* user_data) = nullptr;
    WorkerViewConstructHooks view_construct_hooks{};
    float (*sine)(float angle, void* user_data) = nullptr;   // VA 0x41f4d0
    float (*cosine)(float angle, void* user_data) = nullptr; // VA 0x41f4a0
    void (*initialize_core)(ApplicationWorkerObject* object, void* user_data) = nullptr; // VA 0x440120
    void* user_data = nullptr;
};

/// Record entry inspected during capture matching in worker_frame_update
/// (VA 0x4987C0, Decomp/native/worker_frame_update.S).
struct WorkerFrameRecord {
    float field_78 = 0.0f;       // original +0x78
    float field_7c = 0.0f;       // original +0x7c
    float field_80 = 0.0f;       // original +0x80 (fdim - 1.0f)
    float field_84 = 0.0f;       // original +0x84 (fdim - 1.0f)
    float field_88 = 0.0f;       // original +0x88 (fdim)
    float field_8c = 0.0f;       // original +0x8c (fdim)
    Matrix3x4 matrix_a0{};       // original +0xa0..+0xcf
    Matrix3x4 matrix_d0{};       // original +0xd0..+0xff
    float field_100 = 0.0f;      // original +0x100 (90.0f)
    float field_104 = 0.0f;      // original +0x104 (90.0f)
    float field_108 = 0.0f;      // original +0x108 (1.0f)
    std::uint32_t id_5d4 = 0;    // original +0x5d4
    std::uint32_t flag_5dc = 0;  // original +0x5dc (must be 0 to match)
};

/// Active output frame slot populated by worker_frame_update (original
/// `ctx+0x2ccc`, VA 0x4987C0).
struct WorkerFrameSlot {
    WorkerFrameRecord** records_begin = nullptr; // original +0x00
    WorkerFrameRecord** records_end = nullptr;   // original +0x04
    std::uint32_t quad_60[4]{};                  // original +0x60..+0x6f
    std::uint32_t field_70 = 0;                  // original +0x70
    std::uint32_t field_74 = 0;                  // original +0x74
    std::uint32_t field_78 = 0;                  // original +0x78
    std::uint32_t field_7c = 0;                  // original +0x7c
    std::uint32_t field_80 = 0;                  // original +0x80
    std::uint32_t field_84 = 0;                  // original +0x84
    std::uint32_t field_88 = 0;                  // original +0x88
    std::uint32_t field_8c = 0;                  // original +0x8c
    std::uint8_t mode_flag_90 = 0;               // original +0x90
    WorkerTextBuffer* text_buffer_94 = nullptr;  // original +0x94
    std::uint8_t byte_98 = 0;                    // original +0x98
    std::uint8_t byte_99 = 0;                    // original +0x99
    std::uint8_t byte_9a = 0;                    // original +0x9a
    char capture_name_9b[256]{};                 // original +0x9b..+0x19a
    std::uint32_t tail_19c = 0;                  // original +0x19c
    std::uint32_t tail_1a0 = 0;                  // original +0x1a0
    std::uint8_t flag_1a4 = 0;                   // original +0x1a4
    std::uint32_t tail_1a8 = 0;                  // original +0x1a8
};

/// Portable frame-update & buffer-reset context (VAs 0x4987C0 and 0x498C20,
/// Decomp/native/worker_frame_update.S).
struct WorkerFrameUpdateContext {
    std::uint32_t field_0c = 0;                         // original +0x0c
    std::uint32_t field_10 = 0;                         // original +0x10
    std::uint32_t field_1c = 0;                         // original +0x1c
    std::uint32_t field_20 = 0;                         // original +0x20
    std::uint32_t field_24 = 0;                         // original +0x24
    std::uint32_t field_28 = 0;                         // original +0x28
    VectorHeader32 vectors_a[2]{};                      // original +0x30, +0x3c
    VectorHeader32 vectors_b[2]{};                      // original +0x48, +0x54
    WorkerRecordRange vectors_c[2]{};                   // original +0x60, +0x6c
    std::uint32_t counter_90[2]{};                      // original +0x90, +0x94
    std::uint32_t field_9c = 0;                         // original +0x9c
    std::uint32_t quad_2928[4]{};                       // original +0x2928..+0x2937
    WorkerTextBuffer text_buffers[kWorkerSlotCount]{};  // original +0x2c9c
    std::uint32_t field_2cc4 = 0;                       // original +0x2cc4
    WorkerFrameSlot* active_slot_2ccc = nullptr;        // original +0x2ccc
    std::uint32_t field_2cd4 = 0;                       // original +0x2cd4
    std::uint32_t active_text_index_2cd8 = 0;           // original +0x2cd8
    std::uint8_t byte_2d13 = 0;                         // original +0x2d13
    std::uint8_t byte_2d14 = 0;                         // original +0x2d14
    std::uint8_t byte_2d15 = 0;                         // original +0x2d15
    char capture_name_2d16[256]{};                      // original +0x2d16
    std::uint32_t capture_scale_2e18 = 0;               // original +0x2e18
    std::uint32_t capture_flags_2e1c = 0;               // original +0x2e1c
    std::uint8_t capture_pending_2e20 = 0;              // original +0x2e20
    Matrix3x4 capture_matrix_2e24{};                    // original +0x2e24..+0x2e53
    std::uint32_t capture_size_2e54 = 0;                // original +0x2e54
    std::uint32_t capture_target_id_2e58 = 0;           // original +0x2e58
};

/// Explicit hooks for worker_frame_update (VA 0x4987C0,
/// Decomp/native/worker_frame_update.S).
struct WorkerFrameUpdateHooks {
    WorkerPointerVectorPair** view_list_slot = nullptr; // original global 0xbfcb48
    void* (*allocate_view_list)(std::size_t bytes, void* user_data) = nullptr;
    WorkerPointerVectorHooks view_list_hooks{};
    void (*render_view)(WorkerFrameUpdateContext* ctx,
                        WorkerViewResource* view,
                        void* user_data) = nullptr; // VA 0x4979f0
    void (*finalize_primary_pass)(WorkerFrameUpdateContext* ctx,
                                  void* user_data) = nullptr; // VA 0x498cc0
    std::uint32_t graphics_width_1b8 = 0;                     // original [0xbfcc44]+0x1b8
    std::uint32_t graphics_height_1bc = 0;                    // original [0xbfcc44]+0x1bc
    void* user_data = nullptr;
};

/// Explicit hooks for worker_frame_reset_buffers (VA 0x498C20,
/// Decomp/native/worker_frame_update.S).
struct WorkerFrameResetBuffersHooks {
    std::uint32_t worker_thread_id = 0; // original global 0xbfcc34
    std::uint32_t (*get_current_thread_id)(void* user_data) = nullptr;
    void (*clear_vector_c_override)(WorkerRecordRange* range, void* user_data) = nullptr; // VA 0x49a940
    WorkerReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

/// Runtime owner object passed in `ECX` to run_application_worker
/// (VA 0x5282E0, Decomp/native/application_worker.S).
struct ApplicationWorkerRuntime {
    const char* command_line = nullptr; // original +0x10
};

/// Window state queried each frame by run_application_worker (original 0xbfcc28).
struct ApplicationWorkerWindowState {
    std::uint32_t hwnd_primary_04 = 0;   // original +0x04
    std::uint32_t hwnd_secondary_08 = 0; // original +0x08
    std::uint8_t flag_29 = 0;            // original +0x29 (edge-triggered, cleared each frame)
};

/// Application focus/quit state updated each frame by run_application_worker
/// (original 0xbfcbbc).
struct ApplicationWorkerAppState {
    std::uint8_t quit_flag_2d = 0;  // original +0x2d
    std::uint8_t is_focused_2e = 0; // original +0x2e
    std::uint8_t is_iconic_2f = 0;  // original +0x2f
};

/// Secondary service object lazily allocated at 0xbfcd3c (0x1064 bytes) by
/// run_application_worker (VA 0x5282E0).
struct ApplicationWorkerSecondaryService {
    std::uint32_t vtable_00 = 0;      // set to kAppWorkerSecondaryServiceVtable (0xa0103c)
    SecondaryWorkerThread thread{};   // original +0x14
};

/// Explicit hooks for run_application_worker (VA 0x5282E0,
/// Decomp/native/application_worker.S). All global singletons, Win32/COM/Parse
/// imports, and subsystem callbacks are injected explicitly with no mutable
/// global state.
struct ApplicationWorkerRunHooks {
    // Thread / COM / allocation
    std::uint32_t* main_thread_id_slot = nullptr; // original 0xbfcc38
    std::uint32_t (*get_current_thread_id)(void* user_data) = nullptr;
    void (*co_initialize_ex)(void* reserved, std::uint32_t coinit, void* user_data) = nullptr;
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;

    // Lazy singletons
    WorkerQueueContext** queue_context_slot = nullptr; // original 0xbfcc40 (0x2e5c bytes)
    WorkerQueueContext* (*construct_queue_context)(void* mem, void* user_data) = nullptr; // VA 0x4914e0
    void (*init_51b910)(void* user_data) = nullptr;
    void** sound_manager_slot = nullptr; // original 0xbfcd40 (0x770 bytes)
    void* (*construct_sound_manager)(void* mem, void* user_data) = nullptr; // VA 0x56fe10
    void (*construct_transient_48)(void* mem, void* user_data) = nullptr;   // VA 0x5747c0
    void (*init_56faa0)(void* user_data) = nullptr;
    ApplicationWorkerSecondaryService** secondary_service_slot = nullptr; // original 0xbfcd3c (0x1064 bytes)
    void (*construct_secondary_base)(ApplicationWorkerSecondaryService* svc, void* user_data) = nullptr; // VA 0x48bd40
    SecondaryWorkerThread* (*create_secondary_thread_override)(SecondaryWorkerThread* thread,
                                                               void* user_data) = nullptr; // VA 0x5a1850
    SecondaryWorkerThreadHooks secondary_thread_hooks{};
    std::uint32_t** obj_bfcd34_slot = nullptr; // original 0xbfcd34 (4 bytes, vtable 0xa00fe0)
    std::uint32_t** obj_c0d578_slot = nullptr; // original 0xc0d578 (mirrored when non-null)
    void** worker_global_record_slot = nullptr; // original 0xbfcb34 (0x86c bytes)
    void* (*construct_worker_global_record)(void* mem, void* user_data) = nullptr; // VA 0x424a30
    WorkerState** worker_state_slot = nullptr;                                     // original 0xbfbaac (0x234 bytes)
    WorkerState* (*construct_worker_state_override)(void* mem, void* user_data) = nullptr; // VA 0x4242e0
    void** obj_bfbaa4_slot = nullptr;                                                      // original 0xbfbaa4 (0x74 bytes)
    void* (*construct_obj_74)(void* mem, void* user_data) = nullptr;                       // VA 0x41fc30
    WorkerQueueBucket** queue_buckets_slot = nullptr;                                      // original 0xbfcc6c (3 x 0x18)
    WorkerQueueBucket* (*allocate_queue_buckets)(void* user_data) = nullptr;

    // Startup sequence
    void* obj_bfcc2c = nullptr;
    void (*init_48cf60)(void* obj_bfcc2c, void* user_data) = nullptr;
    void (*init_491fd0)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    void (*start_queue_thread)(WorkerQueueContext* ctx, std::uint32_t arg, void* user_data) = nullptr; // +0xac vtable +0x04
    WorkerRecordVectorBank* record_bank_bfcc74 = nullptr;
    bool (*reserve_record_vectors_override)(WorkerRecordVectorBank* bank, void* user_data) = nullptr; // VA 0x51db50
    WorkerRecordVectorReserveHooks record_reserve_hooks{};
    void* vfs_bfcd2c = nullptr;
    std::uint8_t (*init_vfs_55e740)(void* vfs, void* user_data) = nullptr;
    const WorkerWideText* vfs_error_message_30 = nullptr;
    void (*show_vfs_error_override)(void* vfs, void* user_data) = nullptr; // VA 0x44f5b0
    WorkerWideServiceErrorHooks wide_error_hooks{};

    // Command-line & online/service bootstrap
    std::uint8_t* steam_reset_flag_bfcbba = nullptr;
    void* obj_bfb610 = nullptr;
    std::uint8_t* bfb610_flag_1e2 = nullptr;
    void* bfb610_sub_d4 = nullptr;
    std::uint8_t (*init_4150f0)(void* obj_bfb610, void* user_data) = nullptr;
    void** obj_bfcd30_field10_slot = nullptr;
    void* (*acquire_bc9158)(void* user_data) = nullptr;
    void* (*get_bc9134)(void* user_data) = nullptr;
    void (*reset_steam_54)(void* steam_svc, std::uint32_t flag, void* user_data) = nullptr;
    void (*init_510ee0)(void* user_data) = nullptr;
    void (*init_sound_571480)(void* sound_mgr, void* user_data) = nullptr;
    std::uint32_t** obj_bfcd44_slot = nullptr; // 4 bytes, vtable 0xa0123c
    ApplicationWorkerObject** app_worker_singleton_slot = nullptr; // original 0xbfcbb0
    ApplicationWorkerObject* (*init_app_worker_singleton_override)(const char* cmdline,
                                                                   void* user_data) = nullptr; // VA 0x5280b0
    ApplicationWorkerSingletonHooks app_worker_singleton_hooks{};
    std::uint8_t* scenelink_flag_bfcbb8 = nullptr;
    void* (*get_game_service)(void* user_data) = nullptr; // VA 0x6d86bb
    void (*game_init_04)(void* game_service, void* user_data) = nullptr;
    std::uint8_t* sound_muted_3b0 = nullptr;
    ApplicationWorker** game_service_worker_04_slot = nullptr;
    ApplicationWorker* (*create_app_worker_override)(void* mem,
                                                     void* game_service,
                                                     void* user_data) = nullptr; // VA 0x528120
    ApplicationWorkerHooks create_app_worker_hooks{};

    // Frame loop
    float (*tick_timer_14)(WorkerQueueContext* ctx, void* user_data) = nullptr;
    ApplicationWorkerAppState* app_state_bfcbbc = nullptr;
    ApplicationWorkerWindowState* window_state_bfcc28 = nullptr;
    std::int32_t (*is_iconic)(std::uint32_t hwnd, void* user_data) = nullptr;
    std::uint32_t (*get_foreground_window)(void* user_data) = nullptr;
    void (*update_48d090)(void* obj_bfcc2c, float scaled_dt, void* user_data) = nullptr;
    std::uint8_t (*game_check_10)(void* game_service, void* user_data) = nullptr;
    void (*on_window_flag_29)(ApplicationWorkerAppState* app, void* user_data) = nullptr;
    void (*update_model_viewer_43f800)(ApplicationWorkerObject* mv,
                                       std::uint32_t frame_result,
                                       float dt,
                                       void* user_data) = nullptr;
    void (*game_update_08)(void* game_service,
                           std::uint32_t frame_result,
                           float dt,
                           void* user_data) = nullptr;
    void (*update_worker_state_424380)(WorkerState* state,
                                       std::uint32_t frame_result,
                                       float dt,
                                       void* user_data) = nullptr;
    void (*update_sound_571d10)(void* sound_mgr,
                                std::uint32_t frame_result,
                                float dt,
                                void* user_data) = nullptr;
    std::uint32_t (*frame_step_override)(WorkerQueueContext* ctx, void* user_data) = nullptr; // VA 0x492860
    WorkerFrameStepHooks frame_step_hooks{};
    void (*vfs_tick_561170)(void* vfs, void* user_data) = nullptr;
    AsyncWorkerResourceList* async_list_c0055c = nullptr;
    void (*update_async_override)(AsyncWorkerResourceList* list, void* user_data) = nullptr; // VA 0x59efd0
    WorkerResourceStateUpdateHooks async_update_hooks{};
    void (*network_parse_tick)(void* user_data) = nullptr;
    std::uint8_t (*poll_bfb610_d4_28)(void* sub_d4, void* user_data) = nullptr;
    void (*callback_bc9150)(void* user_data) = nullptr;
    void (*process_queue_override)(std::uint32_t bucket_index, void* user_data) = nullptr; // VA 0x528930
    WorkerQueueProcessHooks queue_process_hooks{};

    // Shutdown sequence
    void (*app_worker_stop_08)(ApplicationWorker* app_worker, void* user_data) = nullptr;
    std::int32_t (*set_event)(std::uint32_t handle, void* user_data) = nullptr;
    WorkerReleaseOwner** ref_c00ab0_slot = nullptr;
    WorkerReleaseHooks ref_c00ab0_release_hooks{};
    void (*shutdown_secondary_14)(ApplicationWorkerSecondaryService* svc, void* user_data) = nullptr;
    void (*stop_app_worker_override)(WorkerQueueContext* ctx, void* user_data) = nullptr; // VA 0x491f50
    ApplicationWorkerStopHooks stop_app_worker_hooks{};
    void (*shutdown_bc9148)(void* user_data) = nullptr;
    void (*shutdown_vfs_55f3b0)(void* vfs, void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Forward copy-constructs `[first, last)` of WorkerRecord12 entries into
/// `destination` (original VA 0x41DCB0, RVA 0x1DCB0,
/// Decomp/native/worker_record12_copy_construct_range.S): retains nonnegative
/// pool handles (lazily allocating/constructing the 0x58-byte pool singleton
/// when `pool_slot` is provided and null), retains non-null vbtable(+4)
/// objects, rolls back `[initial_destination, built_end)` via
/// `destroy_worker_record12` on exception, and returns the advanced pointer.
WorkerRecord12* copy_construct_worker_record12_range(
    const WorkerRecord12* first,
    const WorkerRecord12* last,
    WorkerRecord12* destination,
    const WorkerRecord12CopyConstructHooks& hooks = {});

/// Introsort over half-open `[first, last)` of WorkerViewSortItem* pointers
/// ordered by signed priority at +0x188 (original VA 0x42C310, RVA 0x2C310,
/// Decomp/native/worker_view_pointer_sort.S): partitions ranges > 32 elements
/// while `ideal > 0` with `ideal = (ideal/2) + (ideal/2)/2`, recurses on the
/// smaller partition and tail-loops on the larger, falls back to linked
/// `worker_view_heap_prepare` + `worker_view_heap_finish` when `ideal <= 0`,
/// and finishes ranges `2..32` via linked `worker_view_pointer_small_sort`.
void worker_view_pointer_sort(WorkerViewSortItem** first,
                              WorkerViewSortItem** last,
                              std::int32_t ideal,
                              std::uintptr_t context = 0u,
                              const WorkerViewPointerSortHooks& hooks = {});

/// Constructs a 0x1d4-byte WorkerViewResource in place (original VA 0x4571F0,
/// RVA 0x571F0, Decomp/native/worker_view_resource_construct.S): initializes
/// virtual base metadata, 4 default light blocks, 2 default fog blocks,
/// retains and later destroys the by-value `name_handle`, formats/frees the
/// camera label, registers into the global `WorkerPointerVectorPair` (deferred
/// or active + linked `worker_view_pointer_sort`), computes initial viewport
/// rect/dimensions, reserves `children_1b0` to `initial_capacity` via linked
/// `reallocate_worker_view_pointer_vector`, and returns `&resource`.
WorkerViewResource* construct_worker_view_resource(
    WorkerViewResource& resource,
    WorkerResourceNameHandle name_handle,
    std::int32_t priority_188,
    std::uint32_t initial_capacity,
    std::uint32_t arg_14c,
    std::uint32_t target_kind_158,
    int initialize_virtual_base,
    const WorkerViewResourceConstructHooks& hooks = {});

/// Splits a model-viewer command/asset path around `"/graphics/"`, stripping
/// `".bdae"` and `".anim"` suffixes into `object.text_88` (model) and
/// `object.text_a0` (animation) and mirroring whichever is populated if the
/// other is empty (original VA 0x43FD90, RVA 0x3FD90,
/// Decomp/native/worker_resource_initialize.S).
void initialize_worker_resource_paths(ApplicationWorkerObject& object,
                                      const InlineNarrowText& input_path,
                                      const WorkerResourcePathInitHooks& hooks = {});

/// Initializes all 10 resource manager quad-vector tables, global record12
/// vector (>= 0x20), clear colour `{0.1, 0.2, 0.3, 1.0}`, WorkerState channel
/// 0 parameter ramp, `"mainview"` WorkerViewResource, WorkerView camera with
/// 60-degree FOV and far plane 3000.0f, light 0 defaults, core resources
/// (`0x440120`), and copies `view->transforms[0]` into
/// `object.embedded.transform` (original VA 0x43F480, RVA 0x3F480,
/// Decomp/native/worker_initialize_resources.S).
void initialize_worker_resources(ApplicationWorkerObject& object,
                                 const WorkerInitializeResourcesHooks& hooks = {});

/// Executes one active-frame update pass (original VA 0x4987C0, RVA 0x987C0,
/// Decomp/native/worker_frame_update.S): ensures the global view list, filters
/// and dispatches active viewports by `mode_flag` (`0x1000` / `0x60000000` /
/// `flag_1c4` / `field_1c0`), finalizes primary pass when `mode_flag == 0`,
/// copies active frame fields and capture metadata into `active_slot_2ccc`,
/// scales/commits any matching pending capture record, and resets capture state
/// (including restoring `capture_matrix_2e24` to identity).
void worker_frame_update(WorkerFrameUpdateContext& ctx,
                         std::uint8_t mode_flag,
                         const WorkerFrameUpdateHooks& hooks = {});

/// Resets per-thread frame scratch vectors and text-buffer cursor on
/// `WorkerFrameUpdateContext` (original VA 0x498C20, RVA 0x98C20,
/// Decomp/native/worker_frame_update.S): selects bank `1` on the worker thread
/// (`GetCurrentThreadId() == worker_thread_id`) or `0` otherwise, resets
/// `vectors_a`/`vectors_b`, clears `vectors_c` via linked `clear_record_range`,
/// sets `counter_90[bank] = 4`, and zeroes `field_2cc4` or
/// `text_buffers[active_text_index_2cd8].used`.
void worker_frame_reset_buffers(WorkerFrameUpdateContext& ctx,
                                const WorkerFrameResetBuffersHooks& hooks = {});

/// Runs the main application worker lifecycle: COM/thread setup, lazy singleton
/// construction, subsystem startup, VFS failure teardown, command-line switch
/// parsing (`-steamreset`, `-modelviewer`, `.bdae`, `-scenelink`, `-mutesound`,
/// `-nosound`), frame loop, and graceful shutdown (original VA 0x5282E0,
/// RVA 0x1272E0, Decomp/native/application_worker.S). Returns 0 on normal
/// shutdown or -1 on early initialization failure.
std::int32_t run_application_worker(ApplicationWorkerRuntime& runtime,
                                    const ApplicationWorkerRunHooks& hooks = {});

// ---------------------------------------------------------------------------
// Display request transactions & application entrypoints:
// - handle_display_request_case2 (VA 0x4a1cd0, Decomp/native/request_case2.S)
// - handle_display_request_case3 (VA 0x4a2130, Decomp/native/request_case3.S)
// - exe_entry (VA 0x4fd6d0, Decomp/native/exe_entry.S)
// - run_application_entry (VA 0x5cfc90, Decomp/native/application_entry.S)
// ---------------------------------------------------------------------------

inline constexpr const char* kApplicationMutexName = "OCTANE"; // .rdata 0x00a062fc
inline constexpr std::uint32_t kApplicationErrorAlreadyExists = 0xb7u; // ERROR_ALREADY_EXISTS
inline constexpr std::uint32_t kApplicationMessageBoxErrorFlags = 0x10u; // MB_ICONERROR
inline constexpr const char* kApplicationTimerErrorCaption = "Error"; // .rdata 0x00a06304
inline constexpr const char* kApplicationTimerErrorMessage =
    "This game requires that a high-resolution performance counter is available, however none "
    "was detected. The game will now exit."; // .rdata 0x00a06310
inline constexpr double kApplicationFrequencyDivisor = 1000000.0; // .rdata 0x00a06760
inline constexpr std::uint32_t kApplicationServiceAllocBytes = 0x148u;
inline constexpr char16_t kApplicationMissingPackfileMessage[30] =
    u"Failed to find data packfile!"; // .rdata 0x00a008cc
inline constexpr std::uint32_t kApplicationMissingPackfileLength = 29u; // 0x1d

/// Exact 56-byte (0x38) 32-bit D3DPRESENT_PARAMETERS snapshot at +0x1b8..+0x1ef
/// (VA 0x4a1cd0, Decomp/native/request_case2.S).
struct DisplayPresentParams {
    std::uint32_t backbuffer_width = 0;            // +0x00 (object +0x1b8)
    std::uint32_t backbuffer_height = 0;           // +0x04 (object +0x1bc)
    std::uint32_t backbuffer_format = 0;           // +0x08 (object +0x1c0)
    std::uint32_t backbuffer_count = 0;            // +0x0c (object +0x1c4)
    std::uint32_t multisample_type = 0;            // +0x10 (object +0x1c8)
    std::uint32_t multisample_quality = 0;         // +0x14 (object +0x1cc)
    std::uint32_t swap_effect = 0;                 // +0x18 (object +0x1d0)
    std::uint32_t device_window_handle = 0;        // +0x1c (object +0x1d4)
    std::uint32_t windowed = 0;                    // +0x20 (object +0x1d8)
    std::uint32_t enable_auto_depth_stencil = 0;   // +0x24 (object +0x1dc)
    std::uint32_t auto_depth_stencil_format = 0;   // +0x28 (object +0x1e0)
    std::uint32_t flags = 0;                       // +0x2c (object +0x1e4)
    std::uint32_t fullscreen_refresh_rate_hz = 0;  // +0x30 (object +0x1e8)
    std::uint32_t presentation_interval = 0;       // +0x34 (object +0x1ec)
};
static_assert(sizeof(DisplayPresentParams) == 0x38u, "DisplayPresentParams size mismatch");
static_assert(offsetof(DisplayPresentParams, multisample_type) == 0x10u,
              "DisplayPresentParams multisample_type offset mismatch");
static_assert(offsetof(DisplayPresentParams, windowed) == 0x20u,
              "DisplayPresentParams windowed offset mismatch");
static_assert(offsetof(DisplayPresentParams, fullscreen_refresh_rate_hz) == 0x30u,
              "DisplayPresentParams fullscreen_refresh_rate_hz offset mismatch");

/// Win32 RECT output populated by GetWindowRect (IAT 0x92d524).
struct DisplayWindowRect {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t right = 0;
    std::int32_t bottom = 0;
};

/// Window singleton fields accessed at global 0x00bfcc28 by request_case2/case3.
struct DisplayWindowRecord {
    void* hwnd_04 = nullptr;      // +0x04
    std::int32_t saved_left_0c = 0; // +0x0c
    std::int32_t saved_top_10 = 0;  // +0x10
};

/// Display request payload passed to request_case2 (VA 0x4a1cd0) and
/// request_case3 (VA 0x4a2130).
struct DisplayRequestPayload {
    std::uint32_t opcode_00 = 0;            // +0x00
    std::uint32_t view_width_04 = 0;        // +0x04
    std::uint32_t view_height_08 = 0;       // +0x08
    std::uint32_t backbuffer_width_0c = 0;  // +0x0c
    std::uint32_t backbuffer_height_10 = 0; // +0x10
    std::uint32_t reserved_14 = 0;          // +0x14
    std::uint32_t multisample_18 = 0;       // +0x18
    std::uint8_t fullscreen_1c = 0;         // +0x1c
    std::uint8_t flag_1d = 0;               // +0x1d
};

/// Partial graphics/display owner state mutated by request_case2 (VA 0x4a1cd0)
/// and request_case3 (VA 0x4a2130).
struct DisplayRequestState {
    void* device_78 = nullptr;                     // +0x078 (IDirect3DDevice9*)
    DisplayPresentParams present_1b8{};            // +0x1b8..+0x1ef
    std::uint32_t primary_view_width_23c = 0;      // +0x23c
    std::uint32_t primary_view_height_240 = 0;     // +0x240
    std::uint32_t primary_backbuffer_width_244 = 0;  // +0x244
    std::uint32_t primary_backbuffer_height_248 = 0; // +0x248
    std::uint32_t primary_refresh_rate_24c = 0;    // +0x24c
    std::uint32_t primary_multisample_250 = 0;     // +0x250
    std::uint32_t secondary_view_width_254 = 0;    // +0x254
    std::uint32_t secondary_view_height_258 = 0;   // +0x258
    std::uint32_t secondary_backbuffer_width_25c = 0;  // +0x25c
    std::uint32_t secondary_backbuffer_height_260 = 0; // +0x260
    std::uint32_t secondary_refresh_rate_264 = 0;  // +0x264
    std::uint32_t secondary_multisample_268 = 0;   // +0x268
    std::uint32_t adapter_refresh_rate_274 = 0;    // +0x274
    float primary_ratio_x_4a4 = 0.0f;              // +0x4a4
    float primary_ratio_y_4a8 = 0.0f;              // +0x4a8
    float secondary_ratio_x_4ac = 0.0f;            // +0x4ac
    float secondary_ratio_y_4b0 = 0.0f;            // +0x4b0
    std::uint8_t primary_flag_4ba = 0;             // +0x4ba
    std::uint8_t secondary_flag_4bb = 0;           // +0x4bb
    std::uint8_t fullscreen_4bf = 0;               // +0x4bf
};

/// Explicit hooks for handle_display_request_case2 (VA 0x4a1cd0).
struct DisplayRequestCase2Hooks {
    DisplayWindowRecord* window_singleton = nullptr; // global 0x00bfcc28
    void* viewport_manager = nullptr;                // global 0x00bfcd0c
    void (*release_device)(DisplayRequestState* state, void* user_data) = nullptr; // VA 0x4a6330
    std::int32_t (*get_window_rect)(void* hwnd,
                                    DisplayWindowRect* out_rect,
                                    void* user_data) = nullptr; // IAT 0x92d524
    std::int32_t (*reset_device)(void* device,
                                 DisplayPresentParams* params,
                                 void* user_data) = nullptr; // device vtable +0x40
    void (*set_window_mode)(DisplayWindowRecord* window,
                            std::uint32_t width,
                            std::uint32_t height,
                            std::uint8_t fullscreen,
                            void* user_data) = nullptr; // VA 0x48cb30
    void (*update_viewport_dimensions)(void* viewport_manager,
                                       std::uint32_t width,
                                       std::uint32_t height,
                                       void* user_data) = nullptr; // VA 0x53d2d0
    std::uint8_t (*restore_device)(DisplayRequestState* state,
                                   void* user_data) = nullptr; // VA 0x4a6560
    void (*set_viewport_size)(DisplayRequestState* state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr; // VA 0x4a22e0
    void (*apply_device_defaults)(DisplayRequestState* state,
                                  void* user_data) = nullptr; // VA 0x4a5b00
    void* user_data = nullptr;
};

/// Explicit hooks for handle_display_request_case3 (VA 0x4a2130).
struct DisplayRequestCase3Hooks {
    DisplayWindowRecord* window_singleton = nullptr; // global 0x00bfcc28
    void (*configure_secondary_window)(DisplayWindowRecord* window,
                                       std::uint32_t width,
                                       std::uint32_t height,
                                       std::uint8_t fullscreen,
                                       void* user_data) = nullptr; // VA 0x48cc70
    void* user_data = nullptr;
};

/// Explicit hooks for exe_entry (VA 0x4fd6d0, Decomp/native/exe_entry.S).
struct ExeEntryHooks {
    std::int32_t (*cor_exe_main)(void* user_data) = nullptr; // IAT 0x0092d690 (mscoree!_CorExeMain)
    void* user_data = nullptr;
};

/// Portable MSVC-style narrow SSO string (threshold capacity < 16 inline, >= 16 heap;
/// VA 0x5cfc90, Decomp/native/application_entry.S).
struct WorkerNarrowText {
    char inline_buf[16]{};
    char* heap_buf = nullptr;
    std::uint32_t length = 0;
    std::uint32_t capacity = 15;

    char* data() { return capacity >= 16u ? heap_buf : inline_buf; }
    const char* data() const { return capacity >= 16u ? heap_buf : inline_buf; }
};

/// Stage/VFS object accessed via global 0x00bfcd2c in run_application_entry.
struct ApplicationStageObject {
    WorkerWideText directory_18{}; // original +0x18..+0x2f
    WorkerWideText error_30{};     // original +0x30..+0x47
};

/// Graphics object fields mutated in run_application_entry shutdown (global 0x00bfcc44).
struct ApplicationGraphicsObject {
    void* events_460[2]{};      // original +0x460, +0x464
    std::uint8_t stop_ba0 = 0;  // original +0xba0
};

/// Services/lifetime object fields accessed in run_application_entry (global 0x00bfcbbc).
struct ApplicationLifetimeState {
    std::uint8_t stop_2d = 0; // original +0x2d
};

/// Worker thread handle object accessed in run_application_entry (global 0x00bfccfc).
struct ApplicationWorkerHandle {
    void* thread_handle_08 = nullptr; // original +0x08
    char* command_line_10 = nullptr;  // original +0x10 (borrowed pointer; not cleared on cleanup)
};

/// Explicit global slots mutated by run_application_entry (VA 0x5cfc90).
struct ApplicationEntryGlobals {
    void* mutex_handle_c0d610 = nullptr;                // 0x00c0d610
    std::int64_t qpc_frequency_c00b48 = 0;              // 0x00c00b48..0x00c00b4f
    double qpc_freq_per_us_c00b50 = 0.0;                // 0x00c00b50
    std::uint32_t main_thread_id_bfcc3c = 0;            // 0x00bfcc3c
    std::uint8_t init_once_flag_c0d428 = 0;             // 0x00c0d428
    void* service_bfcc2c = nullptr;                     // 0x00bfcc2c
    ApplicationStageObject* stage_bfcd2c = nullptr;     // 0x00bfcd2c
    void* directory_service_bfcd08 = nullptr;           // 0x00bfcd08
    ApplicationGraphicsObject* graphics_bfcc44 = nullptr; // 0x00bfcc44
    ApplicationLifetimeState* services_bfcbbc = nullptr;  // 0x00bfcbbc
    ApplicationWorkerHandle* worker_bfccfc = nullptr;     // 0x00bfccfc
};

/// Explicit hooks for run_application_entry (VA 0x5cfc90,
/// Decomp/native/application_entry.S).
struct ApplicationEntryHooks {
    // Win32 / OS imports
    void* (*create_mutex_a)(void* security,
                            std::int32_t initial_owner,
                            const char* name,
                            void* user_data) = nullptr; // IAT 0x0092d034
    std::uint32_t (*get_last_error)(void* user_data) = nullptr; // IAT 0x0092d108
    std::int32_t (*close_handle)(void* handle, void* user_data) = nullptr; // IAT 0x0092d0d4
    std::int32_t (*query_performance_frequency)(std::int64_t* out_frequency,
                                                void* user_data) = nullptr; // IAT 0x0092d0f0
    double (*frequency_to_double)(std::int64_t frequency, void* user_data) = nullptr; // VA 0x8f92ef
    std::uint32_t (*get_current_thread_id)(void* user_data) = nullptr; // IAT 0x0092d0ec
    std::int32_t (*co_initialize_ex)(void* reserved,
                                     std::uint32_t coinit,
                                     void* user_data) = nullptr; // IAT 0x0092d698
    std::int32_t (*message_box_a)(void* hwnd,
                                  const char* text,
                                  const char* caption,
                                  std::uint32_t flags,
                                  void* user_data) = nullptr; // IAT 0x0092d598
    std::int32_t (*message_box_w)(void* hwnd,
                                  const char16_t* text,
                                  const char16_t* caption,
                                  std::uint32_t flags,
                                  void* user_data) = nullptr; // IAT 0x0092d594
    std::int32_t (*set_dll_directory_w)(const char16_t* path,
                                        void* user_data) = nullptr; // IAT 0x0092d074
    std::uint32_t (*wait_for_single_object)(void* handle,
                                            std::uint32_t timeout_ms,
                                            void* user_data) = nullptr; // IAT 0x0092d124
    std::int32_t (*set_event)(void* handle, void* user_data) = nullptr; // IAT 0x0092d120

    // Allocators & string helpers
    void* (*allocate_bytes)(std::size_t bytes, void* user_data) = nullptr; // IAT 0x0092d4b4
    void (*deallocate_bytes)(void* ptr, void* user_data) = nullptr;        // IAT 0x0092d4b0
    void (*construct_command_string)(WorkerNarrowText* out,
                                     const char* command_line,
                                     void* user_data) = nullptr; // VA 0x415b00
    char* (*transform_command_string)(char* first,
                                      char* last,
                                      char* dest,
                                      void* user_data) = nullptr; // VA 0x5c2740 + tolower 0x92d4d4
    void (*assign_stage_error_44f9b0)(WorkerWideText* target,
                                      const char16_t* text,
                                      std::uint32_t count,
                                      void* user_data) = nullptr; // VA 0x44f9b0
    void (*copy_stage_error_44fb30)(WorkerWideText* target,
                                    const WorkerWideText* source,
                                    std::uint32_t offset,
                                    std::uint32_t count,
                                    void* user_data) = nullptr; // VA 0x44fb30
    void (*construct_wide_44f490)(WorkerWideText* out,
                                  const char16_t* source,
                                  void* user_data) = nullptr; // VA 0x44f490

    // Startup & runtime helpers
    void (*initialize_once_452d30)(void* user_data) = nullptr;          // VA 0x452d30
    void (*initialize_lifetime_service_44ebe0)(void* user_data) = nullptr; // VA 0x44ebe0
    void* (*construct_service_48ce90)(void* storage, void* user_data) = nullptr; // VA 0x48ce90
    void (*ensure_stage_5cfbe0)(void* user_data) = nullptr;             // VA 0x5cfbe0
    bool (*check_stage_560310)(ApplicationStageObject* stage, void* user_data) = nullptr; // VA 0x560310
    void* (*get_messages_6d86bb)(void* user_data) = nullptr;            // VA 0x6d86bb
    const char16_t* (*messages_get_title_slot0c)(void* messages,
                                                 std::int32_t flag,
                                                 void* user_data) = nullptr; // vtable +0x0c
    void (*messages_init_slot00)(void* messages, void* user_data) = nullptr; // vtable +0x00
    void (*ensure_directory_service_5cfc60)(void* user_data) = nullptr; // VA 0x5cfc60
    void (*setup_directory_service_535ec0)(void* directory_service,
                                           void* user_data) = nullptr;  // VA 0x535ec0
    bool (*check_startup_510f30)(void* user_data) = nullptr;            // VA 0x510f30
    void (*ensure_graphics_5cfb60)(void* user_data) = nullptr;          // VA 0x5cfb60
    bool (*start_graphics_4a0480)(ApplicationGraphicsObject* graphics,
                                  void* instance,
                                  const char* command_line,
                                  std::int32_t show_command,
                                  void* user_data) = nullptr; // VA 0x4a0480
    void* (*services_get_error_handler_slot40)(ApplicationLifetimeState* services,
                                               void* user_data) = nullptr; // vtable +0x40
    void (*error_handler_invoke_slot00)(void* handler, void* user_data) = nullptr; // vtable +0x00
    void (*ensure_worker_5cfb10)(void* user_data) = nullptr;            // VA 0x5cfb10
    bool (*worker_start_slot04)(ApplicationWorkerHandle* worker,
                                std::int32_t arg,
                                void* user_data) = nullptr; // vtable +0x04
    void (*pump_messages_48ce10)(void* user_data) = nullptr;            // VA 0x48ce10
    void (*run_frame_4a0af0)(ApplicationGraphicsObject* graphics,
                             void* user_data) = nullptr; // VA 0x4a0af0
    void (*shutdown_graphics_4a08e0)(ApplicationGraphicsObject* graphics,
                                     void* user_data) = nullptr; // VA 0x4a08e0
    void* user_data = nullptr;
};

/// Executes primary display request case 2 transaction (original VA 0x4a1cd0,
/// RVA 0xa1cd0, Decomp/native/request_case2.S): checks 6 primary display fields
/// for a flag-only fast path; otherwise releases resources, saves windowed
/// coordinates when currently windowed, snapshots and updates the 56-byte
/// `present_1b8` parameters (mapping multisample `2..16 -> value`, else `0`),
/// resets the device with rollback on Reset or `restore_device` failure, commits
/// window mode / fullscreen flag / unsigned-to-float ratios / viewport size /
/// flag_4ba / device defaults, and returns true on success.
bool handle_display_request_case2(DisplayRequestState& state,
                                  const DisplayRequestPayload& request,
                                  const DisplayRequestCase2Hooks& hooks = {});

/// Executes secondary display request case 3 update (original VA 0x4a2130,
/// RVA 0xa2130, Decomp/native/request_case3.S): compares 6 secondary display
/// settings (including `fullscreen_4bf`, which is deliberately not modified),
/// updates secondary dimensions/refresh/multisample, invokes
/// `configure_secondary_window`, recomputes secondary unsigned-to-float ratios
/// from reloaded state dimensions, always writes `secondary_flag_4bb`, and
/// returns true.
bool handle_display_request_case3(DisplayRequestState& state,
                                  const DisplayRequestPayload& request,
                                  const DisplayRequestCase3Hooks& hooks = {});

/// PE entrypoint forwarding thunk to `mscoree!_CorExeMain` (original VA
/// 0x4fd6d0, RVA 0xfd6d0, Decomp/native/exe_entry.S).
std::int32_t exe_entry(const ExeEntryHooks& hooks = {});

/// Runs top-level WinMain application startup, main message/frame loop, and
/// ordered event shutdown (original VA 0x5cfc90, RVA 0x1cfc90,
/// Decomp/native/application_entry.S): single-instance `"OCTANE"` mutex check
/// (`-2` on `ERROR_ALREADY_EXISTS`), QPF timer setup (`-1` on failure), COM and
/// one-time init, lowercase command-line string, service allocation, stage
/// packfile verification (with localized `MessageBoxW` error path), DLL
/// directory and graphics/worker startup, message/frame polling loop, ordered
/// event signalling and worker join, graphics shutdown, and heap string cleanup.
std::int32_t run_application_entry(void* instance,
                                   void* previous_instance,
                                   const char* command_line,
                                   std::int32_t show_command,
                                   ApplicationEntryGlobals& globals,
                                   const ApplicationEntryHooks& hooks = {});

} // namespace rr::recovered::worker
