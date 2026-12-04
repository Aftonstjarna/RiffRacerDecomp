#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer first-party worker
// request handoff, slot/record/reference lifecycle, queue dispatch, and
// stop/prepare cleanup pipeline:
//   - worker-request               (VA 0x4A1870, RVA 0xA1870, source-247)
//   - worker-record-reset          (VA 0x4909E0, RVA 0x909E0, source-1164)
//   - worker-slot-reset            (VA 0x490D30, RVA 0x90D30, source-1147)
//   - worker-collect-slot          (VA 0x492610, RVA 0x92610, source-1988)
//   - worker-flush-slot            (VA 0x492730, RVA 0x92730, source-1996)
//   - worker-stop-cleanup          (VA 0x498E00, RVA 0x98E00, source-2013)
//   - worker-prepare-cleanup       (VA 0x498F50, RVA 0x98F50, source-2005)
//   - worker-queue-record-dispatch (VA 0x499120, RVA 0x99120, source-1243)
//   - worker-reference-range-clear (VA 0x499710, RVA 0x99710, source-1163)
//   - worker-record-range-clear    (VA 0x49A940, RVA 0x9A940, source-1125)
//
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::worker {

// Verified 32-bit Game.exe constants and layout offsets (image base 0x400000).
inline constexpr std::uint32_t kWaitInfinite = 0xffffffffu;
inline constexpr std::uint32_t kUnitFloatBits = 0x3f800000u;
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
inline constexpr std::uint32_t kQueueCtxEventC0Offset = 0x00c0u;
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
    std::uint32_t event_c0 = 0;                                        // original +0x00c0
    std::uint32_t event_c4 = 0;                                        // original +0x00c4
    std::uint32_t event_c8 = 0;                                        // original +0x00c8
    std::uint32_t saved_cc = 0;                                        // original +0x00cc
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

} // namespace rr::recovered::worker
