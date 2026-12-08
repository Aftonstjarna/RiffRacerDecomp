#include "worker.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <type_traits>
#include <vector>

namespace rr::recovered::worker {

namespace {

inline void invoke_release_owner(WorkerReleaseOwner* owner, const WorkerReleaseHooks& hooks) {
    if (!owner) {
        return;
    }
    if (hooks.release_owner) {
        hooks.release_owner(owner, 1, hooks.user_data);
    } else if (owner->release) {
        owner->release(owner, 1, owner->release_user_data);
    }
}

inline WorkerReleaseOwner* resolve_vb0_owner(WorkerVb0Object* object) {
    auto* base = reinterpret_cast<std::uint8_t*>(object);
    return reinterpret_cast<WorkerReleaseOwner*>(base + object->vbtable[1]);
}

inline WorkerReleaseOwner* resolve_vb4_owner(WorkerVb4Object* object) {
    auto* base = reinterpret_cast<std::uint8_t*>(&object->vbtable);
    return reinterpret_cast<WorkerReleaseOwner*>(base + object->vbtable[1]);
}

inline void decrement_and_release(WorkerReleaseOwner* owner, const WorkerReleaseHooks& hooks) {
    --owner->references; // Preserve original 32-bit unsigned wraparound.
    if (owner->references == 0u) {
        invoke_release_owner(owner, hooks);
    }
}

inline void set_identity_matrix3x4(Matrix3x4& matrix) {
    for (std::size_t i = 0; i < 12u; ++i) {
        matrix.values[i] = (i == 0u || i == 4u || i == 8u) ? 1.0f : 0.0f;
    }
}

inline void order_view_pair(WorkerViewSortItem** a, WorkerViewSortItem** b) {
    if ((*b)->priority < (*a)->priority) {
        WorkerViewSortItem* const tmp = *a;
        *a = *b;
        *b = tmp;
    }
}

inline void order_view_three(WorkerViewSortItem** a,
                             WorkerViewSortItem** b,
                             WorkerViewSortItem** c) {
    order_view_pair(a, b);
    order_view_pair(b, c);
    order_view_pair(a, b);
}

static_assert(std::is_standard_layout_v<WorkerView>, "WorkerView must be standard layout");
constexpr std::ptrdiff_t kDefaultWorkerViewVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(WorkerView, virtual_vtable)),
};

} // namespace

// Original VA 0x4A1870, RVA 0xA1870 (135 bytes), source-247.
std::uint8_t worker_request(WorkerThreadState& state,
                            void* payload,
                            const WorkerRequestHooks& hooks) {
    if (state.shutting_down != 0u) {
        return 0u;
    }
    if (hooks.wait_for_multiple_objects) {
        (void)hooks.wait_for_multiple_objects(
            kWorkerSlotCount, state.completion_events, 1, kWaitInfinite, hooks.user_data);
    }
    state.pending_request = payload;
    // Preserve three distinct reads of state.selected across the three OS calls.
    const std::uint32_t reset_index = state.selected;
    state.request_result = 0u;
    state.request_active = 1u;
    if (hooks.reset_event) {
        (void)hooks.reset_event(state.completion_events[reset_index], hooks.user_data);
    }
    if (hooks.set_event) {
        (void)hooks.set_event(state.work_events[state.selected], hooks.user_data);
    }
    if (hooks.wait_for_single_object) {
        (void)hooks.wait_for_single_object(
            state.completion_events[state.selected], kWaitInfinite, hooks.user_data);
    }
    const std::uint8_t result = state.request_result;
    state.request_active = 0u;
    return result;
}

// Original VA 0x49A940, RVA 0x9A940 (65 bytes), source-1125.
void clear_record_range(WorkerRecordRange& range, const WorkerReleaseHooks& hooks) {
    RetainedWorkerRecord* cursor = range.begin;
    RetainedWorkerRecord* const limit = range.end;
    while (cursor != limit) {
        WorkerVb0Object* object = cursor->object;
        if (object != nullptr) {
            decrement_and_release(resolve_vb0_owner(object), hooks);
        }
        ++cursor;
    }
    // Reload range.begin because a release callback may have modified it.
    range.end = range.begin;
}

// Original VA 0x499710, RVA 0x99710 (69 bytes), source-1163.
void clear_reference_range(WorkerReferenceRange& range, const WorkerReleaseHooks& hooks) {
    WorkerVb4Object** current = range.begin;
    WorkerVb4Object** const last = range.end;
    while (current != last) {
        WorkerVb4Object* entry = *current;
        if (entry != nullptr) {
            decrement_and_release(resolve_vb4_owner(entry), hooks);
        }
        ++current;
    }
    // Reload range.begin because a release callback may have modified it.
    range.end = range.begin;
}

// Original VA 0x4909E0, RVA 0x909E0 (132 bytes), source-1164.
void reset_worker_record(WorkerRecord& record, const WorkerReleaseHooks& hooks) {
    // First two cursors reset before reference release (observable inside callbacks).
    record.current_1 = record.start_1;
    record.current_2 = record.start_2;
    clear_reference_range(record.references, hooks);
    record.current_3 = record.start_3;
    record.current_4 = record.start_4;
    record.current_5 = record.start_5;
    record.current_6 = record.start_6;
    record.cleared_5f8 = 0u;
    record.cleared_5f4 = 0u;
    record.value_600 = kRecordResetByte600;
    record.value_5f0 = kUnitFloatBits;
    for (std::size_t i = 0; i < 4; ++i) {
        record.cleared_28c[i] = 0u;
    }
    record.cleared_29c = 0u;
}

// Original VA 0x490D30, RVA 0x90D30 (211 bytes), source-1147.
void reset_worker_slot(WorkerSlot& slot) {
    slot.record_ptrs.end = slot.record_ptrs.begin;
    for (std::size_t i = 0; i < kWorkerSlotTripleCount - 1u; ++i) {
        slot.extra_records[i].end = slot.extra_records[i].begin;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        slot.unit_bits[i] = kUnitFloatBits;
    }
    for (std::size_t i = 0; i < 9; ++i) {
        slot.state_prefix[i] = 0u;
    }
    slot.state_90 = 0u;
    slot.flush = 0u;
    slot.flag1 = 0u;
    slot.flag2 = 0u;
    slot.state_suffix[0] = 0u;
    slot.state_suffix[1] = 0u;
    slot.tail_19c = 0u;
    slot.tail_1a0 = 0u;
    slot.flag_1a4 = 0u;
    slot.tail_1a8 = 0u;
}

// Original VA 0x499120, RVA 0x99120 (130 bytes), source-1243.
void dispatch_queue_record(WorkerQueueContext& ctx,
                           std::uint32_t first,
                           const char* text,
                           std::uint32_t second,
                           std::uint32_t vector_index,
                           const WorkerDispatchHooks& hooks) {
    if (ctx.active != 0u) {
        return;
    }
    WorkerTextBuffer& buffer = ctx.text_buffers[ctx.record_index];
    const std::uint32_t length = static_cast<std::uint32_t>(std::strlen(text) + 1u);
    char* destination = buffer.data + buffer.used;
    buffer.used += length;
    std::memcpy(destination, text, length);

    const WorkerQueueRecord record{first, second, destination};
    WorkerQueueRecordVector& vector = ctx.queue_vectors[vector_index];
    if (hooks.append_queue_record) {
        hooks.append_queue_record(&vector, &record, hooks.user_data);
    } else if (vector.end != nullptr && vector.end < vector.capacity_end) {
        *vector.end = record;
        ++vector.end;
    }
}

// Original VA 0x492610, RVA 0x92610 (273 bytes), source-1988.
std::uint32_t collect_slot(WorkerQueueContext& ctx,
                           WorkerThreadState& owner,
                           const WorkerCollectHooks& hooks) {
    const std::uint32_t index = ctx.slot_index;
    if (owner.shutting_down == 0u && hooks.wait_for_single_object) {
        (void)hooks.wait_for_single_object(
            owner.completion_events[index], kWaitInfinite, hooks.user_data);
    }
    const std::uint32_t result = owner.results[index];
    // Re-read slot_index after waiting, as the wait callback may have updated it.
    ctx.current_slot = &ctx.slots[ctx.slot_index];
    std::uint32_t i = 0u;
    if (ctx.current_slot->record_ptrs.end != ctx.current_slot->record_ptrs.begin) {
        do {
            WorkerRecord* record = ctx.current_slot->record_ptrs.begin[i];
            if (hooks.reset_record) {
                hooks.reset_record(record, hooks.user_data);
            } else if (record != nullptr) {
                reset_worker_record(*record, hooks.release_hooks);
            }
            if (ctx.recycled.end == ctx.recycled.capacity && hooks.ensure_spare) {
                hooks.ensure_spare(&ctx.recycled, hooks.user_data);
            }
            if (ctx.recycled.end != nullptr) {
                *ctx.recycled.end = record;
            }
            ++ctx.recycled.end;
            ++i;
        } while (i < static_cast<std::uint32_t>(
                         ctx.current_slot->record_ptrs.end - ctx.current_slot->record_ptrs.begin));
    }
    if (hooks.reset_slot) {
        hooks.reset_slot(ctx.current_slot, hooks.user_data);
    } else {
        reset_worker_slot(*ctx.current_slot);
    }
    return result;
}

// Original VA 0x492730, RVA 0x92730 (292 bytes), source-1996.
void flush_slot(WorkerQueueContext& ctx,
                WorkerThreadState& events,
                WorkerClock& clock,
                std::uint8_t flag,
                const WorkerFlushHooks& hooks) {
    ctx.current_slot->flush = flag;
    ctx.current_slot->flag1 = ctx.flag1;
    ctx.current_slot->flag2 = ctx.flag2;
    if (flag != 0u) {
        ctx.cursor34 = ctx.cursor30;
        clear_record_range(ctx.retained_records, hooks.release_hooks);
        ctx.queue_vectors[0].end = ctx.queue_vectors[0].begin;
        ctx.queue_vectors[1].end = ctx.queue_vectors[1].begin;
    }
    const std::uint32_t selected = ctx.slot_index;
    events.published_slots[selected] = ctx.current_slot;
    if (hooks.reset_event) {
        (void)hooks.reset_event(events.completion_events[selected], hooks.user_data);
    }
    if (hooks.set_event) {
        (void)hooks.set_event(events.work_events[selected], hooks.user_data);
    }
    if (++ctx.slot_index >= kWorkerSlotCount) {
        ctx.slot_index = 0u;
    }
    ctx.current_slot = nullptr;
    if (++clock.index >= kWorkerRingCount) {
        clock.index = 0u;
    }
    if (hooks.advance_clock) {
        hooks.advance_clock(&clock, hooks.user_data);
    } else if (clock.advance) {
        clock.advance(&clock, clock.advance_user_data);
    }
    // Re-read clock.index after the advance callback.
    const std::uint32_t observed_clock_index = clock.index;
    ++ctx.record_index;
    ctx.clock_index = observed_clock_index;
    if (ctx.record_index >= kWorkerRingCount) {
        ctx.record_index = 0u;
    }
    ctx.text_buffers[ctx.record_index].used = 0u;
    ++ctx.flush_count;
}

// Original VA 0x498F50, RVA 0x98F50 (301 bytes), source-2005.
void prepare_cleanup(WorkerQueueContext& ctx, const WorkerPrepareCleanupHooks& hooks) {
    std::uint32_t saved = 0u;
    if (ctx.active != 0u) {
        saved = ctx.saved_cc;
        if (hooks.wait_for_single_object) {
            (void)hooks.wait_for_single_object(ctx.event_c8, kWaitInfinite, hooks.user_data);
        }
        if (hooks.set_event) {
            (void)hooks.set_event(ctx.event_c0, hooks.user_data);
        }
        if (hooks.wait_for_single_object) {
            (void)hooks.wait_for_single_object(ctx.event_c4, kWaitInfinite, hooks.user_data);
        }
        if (hooks.reset_event) {
            (void)hooks.reset_event(ctx.event_c8, hooks.user_data);
        }
        ctx.saved_cc = 0u;
        ctx.active = 0u;
    }
    ctx.slots[0].flush = 1u;
    ctx.slots[1].flush = 1u;
    for (unsigned i = 0; i != kWorkerSlotCount; ++i) {
        if (hooks.collect) {
            hooks.collect(&ctx, hooks.user_data);
        } else if (hooks.thread_state) {
            (void)collect_slot(ctx, *hooks.thread_state, hooks.collect_hooks);
        }
        if (hooks.flush) {
            hooks.flush(&ctx, 1u, hooks.user_data);
        } else if (hooks.thread_state && hooks.clock) {
            flush_slot(ctx, *hooks.thread_state, *hooks.clock, 1u, hooks.flush_hooks);
        }
    }
    if (hooks.cleanup_list != nullptr && *hooks.cleanup_list != nullptr) {
        WorkerCleanupList* list = *hooks.cleanup_list;
        const std::uint32_t count = static_cast<std::uint32_t>(list->end - list->begin);
        for (std::uint32_t i = 0u; i < count; ++i) {
            list->begin[i]->mark = 1u;
        }
    }
    ctx.cursor34 = ctx.cursor30;
    clear_record_range(ctx.retained_records, hooks.release_hooks);
    ctx.queue_vectors[0].end = ctx.queue_vectors[0].begin;
    ctx.queue_vectors[1].end = ctx.queue_vectors[1].begin;
    if (saved != 0u && ctx.active == 0u) {
        ctx.active = 1u;
        ctx.saved_cc = saved;
        if (hooks.set_event) {
            (void)hooks.set_event(ctx.event_c0, hooks.user_data);
        }
    }
}

// Original VA 0x498E00, RVA 0x98E00 (322 bytes), source-2013.
void stop_cleanup(WorkerQueueContext& ctx, const WorkerStopCleanupHooks& hooks) {
    if (hooks.prepare) {
        hooks.prepare(&ctx, hooks.user_data);
    } else {
        prepare_cleanup(ctx, hooks.prepare_hooks);
    }
    ctx.cleaning = 1u;
    WorkerResourceRegistry* registry = (hooks.registry != nullptr) ? *hooks.registry : nullptr;
    if (registry == nullptr && hooks.create_registry) {
        registry = hooks.create_registry(hooks.user_data);
        if (hooks.registry != nullptr) {
            *hooks.registry = registry;
        }
    }
    if (registry != nullptr) {
        for (WorkerResourceGroup** group = registry->begin; group != registry->end; ++group) {
            WorkerResourceGroup* current = *group;
            if (current->retain != 0u) {
                continue;
            }
            const std::uint32_t count = static_cast<std::uint32_t>(current->end - current->begin);
            for (std::uint32_t i = 0u; i < count; ++i) {
                WorkerResourceEntry* resource = current->begin[i];
                if (resource == nullptr) {
                    continue;
                }
                WorkerVb4Object* reference = resource->reference;
                if (reference != nullptr) {
                    decrement_and_release(resolve_vb4_owner(reference), hooks.release_hooks);
                    resource->reference = nullptr;
                }
                if (hooks.mark_pool_chain) {
                    hooks.mark_pool_chain(resource, hooks.user_data);
                }
            }
        }
    }
    ctx.cleaning = 0u;
}

const char* narrow_text_c_str(const InlineNarrowText& text) {
    if (text.capacity >= 16u) {
        const char* ptr = nullptr;
        std::memcpy(&ptr, text.buffer, sizeof(ptr));
        return ptr;
    }
    return reinterpret_cast<const char*>(text.buffer);
}

// Original VA 0x48DC50, RVA 0x8DC50 (15 bytes), source-237.
std::uint32_t worker_dispatch(void* argument) {
    return static_cast<WorkerRunnable*>(argument)->run();
}

// Original VA 0x48DBB0, RVA 0x8DBB0 (16 bytes), source-238.
void destroy_worker_thread(WorkerThreadBase& worker, const WorkerLifecycleHooks& hooks) {
    const std::uint32_t saved_handle = worker.handle;
    worker.vtable = kWorkerBaseVtable;
    if (hooks.close_handle) {
        (void)hooks.close_handle(saved_handle, hooks.user_data);
    }
}

// Original VA 0x48DB80, RVA 0x8DB80 (44 bytes), source-240.
WorkerThreadBase* delete_worker_thread(WorkerThreadBase& worker,
                                       std::uint32_t flags,
                                       const WorkerLifecycleHooks& hooks) {
    const std::uint32_t saved_handle = worker.handle;
    worker.vtable = kWorkerBaseVtable;
    if (hooks.close_handle) {
        (void)hooks.close_handle(saved_handle, hooks.user_data);
    }
    if ((flags & 1u) != 0u && hooks.delete_storage) {
        hooks.delete_storage(&worker, hooks.user_data);
    }
    return &worker;
}

// Original VA 0x48DBC0, RVA 0x8DBC0 (130 bytes), source-242.
bool start_worker_thread(WorkerThreadBase& worker,
                         bool suspended,
                         const WorkerStartHooks& hooks) {
    worker.handle = hooks.begin_thread
                        ? hooks.begin_thread(nullptr,
                                             0u,
                                             hooks.entry,
                                             &worker,
                                             suspended ? kCreateSuspendedFlag : 0u,
                                             &worker.thread_id,
                                             hooks.user_data)
                        : kInvalidThreadHandle;
    // Preserve the original's -1 sentinel; zero is treated as success.
    if (worker.handle == kInvalidThreadHandle) {
        return false;
    }
    std::int32_t priority = 0;
    if (worker.priority_mode == 0u) {
        priority = -1;
    } else if (worker.priority_mode == 2u) {
        priority = 1;
    }
    if (hooks.set_thread_priority) {
        (void)hooks.set_thread_priority(worker.handle, priority, hooks.user_data);
    }
    return true;
}

// Original VA 0x528120, RVA 0x127120, source-1972.
ApplicationWorker* create_application_worker(ApplicationWorker& worker,
                                             std::uint32_t owner_value,
                                             const ApplicationWorkerHooks& hooks) {
    worker.owner = owner_value;
    worker.thread.vtable = kWorkerBaseVtable;
    worker.thread.priority_mode = 1u;
    worker.thread.handle = 0u;
    worker.thread.thread_id = 0u;
    worker.outer_vtable = kAppWorkerOuterVtable;
    worker.thread.vtable = kAppWorkerInnerVtable;
    worker.stop = 0u;
    worker.completion_event = hooks.create_event
                                  ? hooks.create_event(nullptr, 1, 0, nullptr, hooks.user_data)
                                  : 0u;
    worker.request_event = hooks.create_event
                               ? hooks.create_event(nullptr, 1, 0, nullptr, hooks.user_data)
                               : 0u;
    worker.thread.handle = hooks.begin_thread
                               ? hooks.begin_thread(nullptr,
                                                    0u,
                                                    hooks.entry,
                                                    &worker.thread,
                                                    0u,
                                                    &worker.thread.thread_id,
                                                    hooks.user_data)
                               : kInvalidThreadHandle;
    // Preserve the original's -1 sentinel; callback may have mutated priority_mode.
    if (worker.thread.handle != kInvalidThreadHandle) {
        std::int32_t priority = 0;
        if (worker.thread.priority_mode == 0u) {
            priority = -1;
        } else if (worker.thread.priority_mode == 2u) {
            priority = 1;
        }
        if (hooks.set_thread_priority) {
            (void)hooks.set_thread_priority(worker.thread.handle, priority, hooks.user_data);
        }
    }
    if (hooks.wait_for_single_object) {
        (void)hooks.wait_for_single_object(worker.completion_event, kWaitInfinite, hooks.user_data);
    }
    return &worker;
}

// Original VA 0x4242E0, RVA 0x242E0 (150 bytes), source-410.
WorkerState* construct_worker_state(WorkerState& state) {
    for (std::size_t pair = 0; pair < 12u; ++pair) {
        const std::size_t i = pair * 2u;
        state.values[i] = 0.6f;
        state.zero_words_a[i] = 0u;
        state.zero_words_b[i] = 0u;
        state.state_words[i] = 2u;
        state.flag_bytes[pair * 3u] = 0u;
        state.records[pair].words[0] = 0u;

        state.values[i + 1u] = 0.6f;
        state.zero_words_a[i + 1u] = 0u;
        state.zero_words_b[i + 1u] = 0u;
        state.state_words[i + 1u] = 2u;
        state.flag_bytes[pair * 3u + 1u] = 0u;
        state.records[pair].words[1] = 0u;

        state.flag_bytes[pair * 3u + 2u] = 0u;
        state.records[pair].words[2] = 0u;
    }
    return &state;
}

// Original VA 0x482BC0, RVA 0x82BC0, source-2000.
WorkerEmbedded* construct_worker_embedded(WorkerEmbedded& embedded,
                                          const WorkerEmbeddedHooks& hooks) {
    auto set_identity = [](Matrix3x4& matrix) {
        for (std::size_t i = 0; i < 12u; ++i) {
            matrix.values[i] = (i == 0u || i == 4u || i == 8u) ? 1.0f : 0.0f;
        }
    };
    embedded.vtable = kWorkerEmbeddedVtable;
    set_identity(embedded.transform);
    for (std::size_t i = 0; i < 7u; ++i) {
        embedded.unknown_34[i] = 0u;
    }
    embedded.unknown_50 = 10.0f;
    for (std::size_t i = 0; i < 3u; ++i) {
        embedded.unknown_54[i] = 0u;
    }
    embedded.flags_60 = 1u;
    for (std::size_t i = 0; i < 3u; ++i) {
        embedded.unknown_64[i] = 0u;
    }
    set_identity(embedded.transform);
    if (hooks.get_manager) {
        WorkerEmbeddedManager* manager = hooks.get_manager(hooks.user_data);
        if (manager != nullptr) {
            if (hooks.append_worker) {
                hooks.append_worker(&manager->workers, &embedded, hooks.user_data);
            } else if (manager->workers.end != nullptr &&
                       manager->workers.end < manager->workers.capacity_end) {
                *manager->workers.end = &embedded;
                ++manager->workers.end;
            }
        }
    }
    return &embedded;
}

// Original VA 0x418010, RVA 0x18010, source-1710.
WorkerResourceNameHandle* construct_resource_name_handle(
    WorkerResourceNameHandle& handle,
    const char* name,
    const WorkerResourceNameHandleHooks& hooks) {
    handle.index = -1;
    if (name == nullptr || name[0] == '\0') {
        return &handle;
    }

    InlineNarrowText temporary{};
    if (hooks.normalize_name) {
        hooks.normalize_name(&temporary, name, hooks.user_data);
    }

    std::int32_t resolved = hooks.lookup_name
                                ? hooks.lookup_name(narrow_text_c_str(temporary), hooks.user_data)
                                : -1;
    if (resolved < 0 && hooks.insert_name) {
        // Recompute c_str() for insertion just as the original does.
        resolved = hooks.insert_name(narrow_text_c_str(temporary), hooks.user_data);
    }

    handle.index = resolved;

    if (hooks.get_pool) {
        WorkerResourceNamePool* pool = hooks.get_pool(hooks.user_data);
        if (pool != nullptr) {
            const std::int32_t slot =
                static_cast<std::int32_t>(pool->index_map[static_cast<std::ptrdiff_t>(resolved)]);
            ++pool->records[static_cast<std::ptrdiff_t>(slot)].references;
        }
    }

    if (temporary.capacity >= 16u && hooks.release_temporary) {
        void* heap_pointer = nullptr;
        std::memcpy(&heap_pointer, temporary.buffer, sizeof(heap_pointer));
        hooks.release_temporary(heap_pointer, hooks.user_data);
    }

    return &handle;
}

// Original VA 0x43F140, RVA 0x3F140 (104 bytes), source-1903.
void set_worker_resource_handle(WorkerManagedResource& resource,
                                const WorkerResourceNameHandle& source,
                                const WorkerResourceHandleSetHooks& hooks) {
    std::int32_t old = resource.handle;
    if (old != source.index) {
        if (old >= 0 && hooks.get_pool) {
            WorkerResourceNamePool* pool = hooks.get_pool(hooks.user_data);
            if (pool != nullptr) {
                const std::int32_t slot =
                    static_cast<std::int32_t>(pool->index_map[static_cast<std::ptrdiff_t>(old)]);
                WorkerResourceNameRecord& record =
                    pool->records[static_cast<std::ptrdiff_t>(slot)];
                --record.references; // Unsigned 32-bit wraparound matches i386.
                if (record.references == 0u) {
                    // Reload handle and re-fetch pool just as original does.
                    old = resource.handle;
                    WorkerResourceNamePool* remove_pool = hooks.get_pool(hooks.user_data);
                    if (hooks.remove_handle) {
                        hooks.remove_handle(remove_pool, old, hooks.user_data);
                    }
                }
            }
        }
        // Reload source.index because remove_handle may have mutated it.
        const std::int32_t next_handle = source.index;
        resource.handle = next_handle;
        if (next_handle >= 0 && hooks.get_pool) {
            WorkerResourceNamePool* pool = hooks.get_pool(hooks.user_data);
            if (pool != nullptr) {
                const std::int32_t slot = static_cast<std::int32_t>(
                    pool->index_map[static_cast<std::ptrdiff_t>(next_handle)]);
                ++pool->records[static_cast<std::ptrdiff_t>(slot)].references;
            }
        }
    }
    if (hooks.mark_chain) {
        hooks.mark_chain(&resource, hooks.user_data);
    }
}

// Original VA 0x5C1060 (inlined in VA 0x59EFD0), source-1712.
void commit_worker_resource_result(AsyncWorkerResource& resource, std::int32_t value) {
    resource.saved_result = resource.result_source;
    resource.completed = 1u;
    resource.result = value;
    resource.state = 0;
}

// Original VA 0x59EFD0, RVA 0x19DFD0 (222 bytes), source-1712.
void update_worker_resource_states(AsyncWorkerResourceList& list,
                                   const WorkerResourceStateUpdateHooks& hooks) {
    auto element_count = [&list]() -> std::uint32_t {
        return static_cast<std::uint32_t>(list.end - list.begin);
    };
    if (element_count() == 0u) {
        return;
    }

    std::uint32_t index = 0u;
    do {
        AsyncWorkerResource* const item = list.begin[index];
        const std::int32_t item_state = item->state;

        if (item_state == 1) {
            const std::int32_t query =
                item->interface.vtable->query_state(&item->interface, item->interface.user_data);
            if (query == 1) {
                // Still waiting; leave state, result flags, and fields untouched.
            } else if (query == 3) {
                if (hooks.begin_transfer) {
                    hooks.begin_transfer(item, hooks.user_data);
                }
                item->state = 2; // Written after begin_transfer returns.
            } else {
                const std::int32_t value =
                    item->interface.vtable->result_code(&item->interface, item->interface.user_data);
                commit_worker_resource_result(*item, value);
            }
        } else if (item_state == 2) {
            const std::int32_t poll = item->interface.vtable->poll_transfer(
                &item->interface, 0, item->interface.user_data);
            if (poll == 2) {
                const std::int32_t value =
                    item->interface.vtable->result_code(&item->interface, item->interface.user_data);
                commit_worker_resource_result(*item, value);
            } else if (poll == 1) {
                if (hooks.continue_transfer) {
                    hooks.continue_transfer(item, hooks.user_data);
                }
            }
        }

        ++index;
    } while (index < element_count());
}

// Original VA 0x454790, RVA 0x54790 (486 bytes), source-2205.
WorkerView* construct_worker_view(WorkerView& view,
                                  int initialize_virtual_base,
                                  const WorkerViewConstructHooks& hooks) {
    if (initialize_virtual_base != 0) {
        view.vbtable = kDefaultWorkerViewVbtable;
        view.virtual_vtable = kWorkerViewVirtualBaseInitVtable;
        view.virtual_count = 0u;
    }
    if (view.vbtable != nullptr) {
        auto* const slot = reinterpret_cast<std::uint8_t*>(&view) + view.vbtable[1];
        const std::uint32_t vtable_value = kWorkerViewVirtualVtable;
        std::memcpy(slot, &vtable_value, sizeof(vtable_value));
    }
    view.near_value = kWorkerViewNearPlane;
    view.far_value = kWorkerViewFarPlane;
    for (std::size_t i = 0; i < 12u; ++i) {
        view.unknown_10_3c[i] = 0u;
    }
    for (std::size_t m = 0; m < 3u; ++m) {
        set_identity_matrix3x4(view.transforms[m]);
    }
    view.parameter_e0 = kWorkerViewDefaultFov;
    view.parameter_e4 = kWorkerViewDefaultFov;
    view.scale_e8 = 1.0f;
    view.flag_ec = 0u;
    view.scale_f0 = 1.0f;
    // The original sets transforms[0] to identity a second time.
    set_identity_matrix3x4(view.transforms[0]);
    view.parameter_d4 = kWorkerViewDefaultFov;
    view.sine_d8 = hooks.sine ? hooks.sine(kWorkerViewHalfFovAngle, hooks.user_data)
                              : std::sin(kWorkerViewHalfFovAngle);
    view.cosine_dc = hooks.cosine ? hooks.cosine(kWorkerViewHalfFovAngle, hooks.user_data)
                                  : std::cos(kWorkerViewHalfFovAngle);
    const std::int32_t display_mode =
        hooks.display_query ? hooks.display_query(0, hooks.user_data) : 0;
    view.aspect = (display_mode != 0) ? kWorkerViewAspect4x3 : kWorkerViewAspect16x9;
    return &view;
}

// Original VA 0x421E00, RVA 0x21E00 (76 bytes), source-2216.
void release_worker_view(WorkerViewBinding& view, const WorkerViewReleaseHooks& hooks) {
    if (view.resource != nullptr) {
        for (std::size_t i = 0; i < 4u; ++i) {
            if (view.slots[i] != nullptr && hooks.remove_slot != nullptr) {
                // Reload view.resource on each iteration just as original mov ecx,[ebx+0x14].
                hooks.remove_slot(view.resource, view.slots[i], hooks.user_data);
            }
        }
    }
    // Reload view.resource after remove_slot callbacks; keep it live during final release.
    WorkerVb0Object* const resource = view.resource;
    if (resource != nullptr) {
        decrement_and_release(resolve_vb0_owner(resource), hooks.release_hooks);
        view.resource = nullptr;
    }
}

// Original VA 0x43F030, RVA 0x3F030 (51 bytes), source-1509.
WorkerVb0Object** copy_worker_view_pointer_range(WorkerVb0Object* const* first,
                                                 WorkerVb0Object* const* last,
                                                 WorkerVb0Object** output) {
    // Integer address arithmetic preserves the original null-output single-element case.
    std::uintptr_t destination = reinterpret_cast<std::uintptr_t>(output);
    while (first != last) {
        if (destination != 0u) {
            WorkerVb0Object* const object = *first;
            *reinterpret_cast<WorkerVb0Object**>(destination) = object;
            if (object != nullptr) {
                ++resolve_vb0_owner(object)->references;
            }
        }
        ++first;
        destination += sizeof(WorkerVb0Object*);
    }
    return reinterpret_cast<WorkerVb0Object**>(destination);
}

// Original VA 0x43EE20, RVA 0x3EE20 (53 bytes), source-1525.
void destroy_worker_view_pointer_range(WorkerVb0Object** first,
                                       WorkerVb0Object** last,
                                       const WorkerReleaseHooks& hooks) {
    while (first != last) {
        WorkerVb0Object* const view = *first++;
        if (view != nullptr) {
            decrement_and_release(resolve_vb0_owner(view), hooks);
        }
    }
}

// Original VA 0x43EE60, RVA 0x3EE60 (226 bytes), source-1981.
bool reallocate_worker_view_pointer_vector(WorkerViewPointerVector& vector,
                                           std::uint32_t capacity,
                                           const WorkerViewVectorHooks& hooks) {
    auto release_storage = [&hooks](void* ptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(ptr, hooks.user_data);
        } else {
            ::operator delete(ptr);
        }
    };

    WorkerVb0Object** replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kWorkerViewVectorMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes =
            static_cast<std::size_t>(capacity) * sizeof(WorkerVb0Object*);
        replacement = hooks.allocate != nullptr
                          ? static_cast<WorkerVb0Object**>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<WorkerVb0Object**>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    try {
        (void)copy_worker_view_pointer_range(vector.begin, vector.end, replacement);
    } catch (...) {
        release_storage(replacement);
        throw;
    }

    const std::ptrdiff_t count = vector.begin != nullptr ? (vector.end - vector.begin) : 0;
    if (vector.begin != nullptr) {
        destroy_worker_view_pointer_range(vector.begin, vector.end, hooks.release_hooks);
        // Reload vector.begin after destroy callbacks, matching original push dword ptr [edi].
        release_storage(vector.begin);
    }
    vector.begin = replacement;
    vector.capacity_end = replacement != nullptr ? replacement + capacity : nullptr;
    vector.end = replacement != nullptr ? replacement + count : nullptr;
    return true;
}

// Original VA 0x43ED80, RVA 0x3ED80 (51 bytes), source-2223.
void release_worker_view_pointer_vector_storage(WorkerViewPointerVector& vector,
                                                const WorkerViewVectorHooks& hooks) {
    if (vector.begin == nullptr) {
        return;
    }
    destroy_worker_view_pointer_range(vector.begin, vector.end, hooks.release_hooks);
    // Reload vector.begin after destroy callbacks; pass even if null.
    WorkerVb0Object** const storage = vector.begin;
    if (hooks.deallocate != nullptr) {
        hooks.deallocate(storage, hooks.user_data);
    } else {
        ::operator delete(storage);
    }
    vector.begin = nullptr;
    vector.end = nullptr;
    vector.capacity_end = nullptr;
}

// Original VA 0x42C5C0, RVA 0x2C5C0 (526 bytes), source-1553.
void worker_view_pivot_order(WorkerViewSortItem** first,
                             WorkerViewSortItem** middle,
                             WorkerViewSortItem** last) {
    const std::ptrdiff_t span = last - first;
    if (span > 40) {
        const std::ptrdiff_t step = (span + 1) / 8;
        order_view_three(first, first + step, first + 2 * step);
        order_view_three(middle - step, middle, middle + step);
        order_view_three(last - 2 * step, last - step, last);
        order_view_three(first + step, middle, last - step);
    } else {
        order_view_three(first, middle, last);
    }
}

// Original VA 0x42CA50, RVA 0x2CA50 (86 bytes), source-1542.
void worker_view_heap_push(WorkerViewSortItem** heap,
                           std::int32_t hole,
                           std::int32_t top,
                           WorkerViewSortItem* const* value) {
    // Reload *value on every comparison and store because value may alias heap.
    while (top < hole) {
        const std::int32_t parent = (hole - 1) / 2;
        WorkerViewSortItem* const parent_item = heap[parent];
        if (parent_item->priority >= (*value)->priority) {
            break;
        }
        heap[hole] = parent_item;
        hole = parent;
    }
    heap[hole] = *value;
}

// Original VA 0x42C9D0, RVA 0x2C9D0 (114 bytes), source-1547.
void worker_view_heap_sift(WorkerViewSortItem** heap,
                           std::int32_t hole,
                           std::int32_t length,
                           WorkerViewSortItem* const* value) {
    const std::int32_t top = hole;
    std::int32_t child = hole * 2 + 2;
    // Selects the right child on equal priorities.
    while (child < length) {
        if (heap[child]->priority < heap[child - 1]->priority) {
            --child;
        }
        heap[hole] = heap[child];
        hole = child;
        child = hole * 2 + 2;
    }
    if (child == length) {
        heap[hole] = heap[length - 1];
        hole = length - 1;
    }
    worker_view_heap_push(heap, hole, top, value);
}

// Original VA 0x42C7D0, RVA 0x2C7D0 (229 bytes), source-1549.
void worker_view_heap_prepare(WorkerViewSortItem** first, WorkerViewSortItem** last) {
    const std::ptrdiff_t count = last - first;
    for (std::ptrdiff_t parent = count / 2; parent > 0;) {
        --parent;
        WorkerViewSortItem* value = first[parent];
        worker_view_heap_sift(first,
                              static_cast<std::int32_t>(parent),
                              static_cast<std::int32_t>(count),
                              &value);
    }
}

// Original VA 0x42C8C0, RVA 0x2C8C0 (90 bytes), source-1546.
void worker_view_heap_finish(WorkerViewSortItem** first,
                             WorkerViewSortItem** last,
                             std::uintptr_t context) {
    (void)context;
    while (last - first > 1) {
        --last;
        WorkerViewSortItem* value = *last;
        *last = *first;
        worker_view_heap_sift(first, 0, static_cast<std::int32_t>(last - first), &value);
    }
}

// Original VA 0x42C920, RVA 0x2C920 (172 bytes), source-1535.
void worker_view_pointer_small_sort(WorkerViewSortItem** first, WorkerViewSortItem** last) {
    if (first == last) {
        return;
    }
    for (WorkerViewSortItem** current = first + 1; current != last; ++current) {
        WorkerViewSortItem* const item = *current;
        WorkerViewSortItem** hole = current;
        while (hole != first && item->priority < (*(hole - 1))->priority) {
            *hole = *(hole - 1);
            --hole;
        }
        *hole = item;
    }
}

// Original VA 0x51A450, RVA 0x11A450 (111 bytes), source-1910.
bool reallocate_worker_byte_vector(WorkerByteVector& vector,
                                   std::uint32_t capacity,
                                   const WorkerByteVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        replacement = hooks.allocate != nullptr
                          ? static_cast<std::uint8_t*>(hooks.allocate(capacity, hooks.user_data))
                          : static_cast<std::uint8_t*>(::operator new(capacity, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    const std::size_t copy_size = static_cast<std::size_t>(
        reinterpret_cast<std::uintptr_t>(vector.end) -
        reinterpret_cast<std::uintptr_t>(vector.begin));
    if (hooks.move_bytes != nullptr) {
        // The original calls memmove unconditionally, even for zero bytes.
        (void)hooks.move_bytes(replacement, vector.begin, copy_size, hooks.user_data);
    } else if (copy_size != 0u) {
        std::memmove(replacement, vector.begin, copy_size);
    }

    // Reload begin and end after move_bytes, matching the original assembly.
    std::uint8_t* const old = vector.begin;
    const std::size_t size = static_cast<std::size_t>(
        reinterpret_cast<std::uintptr_t>(vector.end) - reinterpret_cast<std::uintptr_t>(old));
    if (old != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old, hooks.user_data);
        } else {
            ::operator delete(old);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end =
        reinterpret_cast<std::uint8_t*>(base + static_cast<std::uintptr_t>(capacity));
    vector.end = reinterpret_cast<std::uint8_t*>(base + static_cast<std::uintptr_t>(size));
    return true;
}

// Original VA 0x519D50, RVA 0x119D50, source-1216.
bool ensure_worker_byte_vector_spare(WorkerByteVector& vector,
                                     std::uint32_t count,
                                     const WorkerByteVectorHooks& hooks) {
    // 32-bit unsigned arithmetic matches the original i386 pointer differences.
    const std::uint32_t begin = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(vector.begin));
    const std::uint32_t end = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(vector.end));
    const std::uint32_t limit = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(vector.capacity_end));
    if (static_cast<std::uint32_t>(limit - end) >= count) {
        return true;
    }

    if (static_cast<std::uint32_t>(begin - end - 1u) < count) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kWorkerVectorTooLongMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t required = static_cast<std::uint32_t>(end - begin + count);
    const std::uint32_t capacity = static_cast<std::uint32_t>(limit - begin);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown =
        (0xffffffffu - half < capacity) ? 0u : static_cast<std::uint32_t>(capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reallocate_override != nullptr) {
        hooks.reallocate_override(&vector, grown, hooks.user_data);
        return true;
    }
    return reallocate_worker_byte_vector(vector, grown, hooks);
}

// Original VA 0x5C20E0, RVA 0x1C20E0, source-1210.
bool append_worker_byte_vector(WorkerByteVector& vector,
                               const std::uint8_t* source,
                               const WorkerByteVectorHooks& hooks) {
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(source);
    const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(vector.begin);
    const bool internal =
        address >= start && address < reinterpret_cast<std::uintptr_t>(vector.end);
    const std::uintptr_t offset = address - start;

    if (vector.end == vector.capacity_end) {
        if (hooks.ensure_spare_override != nullptr) {
            hooks.ensure_spare_override(&vector, 1u, hooks.user_data);
        } else if (!ensure_worker_byte_vector_spare(vector, 1u, hooks)) {
            return false;
        }
    }

    if (vector.end != nullptr) {
        const std::uint8_t* const input =
            internal ? reinterpret_cast<const std::uint8_t*>(
                           reinterpret_cast<std::uintptr_t>(vector.begin) + offset)
                     : source;
        *vector.end = *input;
    }
    // Preserve advancing even a null end pointer without UB pointer arithmetic.
    vector.end = reinterpret_cast<std::uint8_t*>(reinterpret_cast<std::uintptr_t>(vector.end) + 1u);
    return true;
}

// Original VA 0x4571B0, RVA 0x571B0, source-1508.
InlineNarrowText* construct_worker_empty_string(InlineNarrowText* destination) {
    destination->capacity = 15u;
    destination->length = 0u;
    destination->buffer[0] = 0u;
    return destination;
}

// Original VA 0x5C21D0, RVA 0x1C21D0, source-1268.
InlineNarrowText* compose_worker_string(InlineNarrowText* output,
                                        InlineNarrowText* left,
                                        const InlineNarrowText* right,
                                        const WorkerStringComposeHooks& hooks) {
    InlineNarrowText* const appended =
        hooks.append_substring != nullptr
            ? hooks.append_substring(left, right, 0u, 0xffffffffu, hooks.user_data)
            : left;
    if (hooks.move_construct != nullptr) {
        (void)hooks.move_construct(output, appended, hooks.user_data);
    }
    return output;
}

// Original VA 0x5C2140, RVA 0x1C2140, source-1292.
InlineNarrowText* replace_worker_narrow_range(InlineNarrowText& target,
                                              const char* first,
                                              const char* last,
                                              const char* source_first,
                                              const char* source_last,
                                              const WorkerNarrowRangeReplaceHooks& hooks) {
    const char* const base = narrow_text_c_str(target);
    const std::uint32_t offset =
        first != nullptr ? static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(first) -
                                                      reinterpret_cast<std::uintptr_t>(base))
                         : 0u;
    const std::uint32_t count =
        last != nullptr ? static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(last) -
                                                     reinterpret_cast<std::uintptr_t>(first))
                        : 0u;
    if (source_first == source_last) {
        if (hooks.erase != nullptr) {
            (void)hooks.erase(&target, offset, count, hooks.user_data);
        }
    } else if (hooks.replace != nullptr) {
        const std::uint32_t source_count = static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(source_last) -
            reinterpret_cast<std::uintptr_t>(source_first));
        (void)hooks.replace(&target, offset, count, source_first, source_count, hooks.user_data);
    }
    return &target;
}

// Original VA 0x41DDE0, RVA 0x1DDE0, source-1964.
void destroy_worker_record12(WorkerRecord12& record, const WorkerRecord12DestroyHooks& hooks) {
    if (record.object != nullptr) {
        decrement_and_release(resolve_vb4_owner(record.object), hooks.release_hooks);
    }
    // Load handle after object release callback, which may mutate record.handle.
    std::int32_t handle = record.handle;
    if (handle >= 0) {
        if (hooks.get_pool != nullptr) {
            WorkerResourceNamePool* const pool = hooks.get_pool(hooks.user_data);
            if (pool != nullptr) {
                const std::int32_t dense = static_cast<std::int32_t>(
                    pool->index_map[static_cast<std::ptrdiff_t>(handle)]);
                WorkerResourceNameRecord& entry =
                    pool->records[static_cast<std::ptrdiff_t>(dense)];
                --entry.references; // Unsigned 32-bit wraparound matches i386.
                if (entry.references == 0u) {
                    handle = record.handle;
                    WorkerResourceNamePool* const remove_pool = hooks.get_pool(hooks.user_data);
                    if (hooks.remove_handle != nullptr) {
                        hooks.remove_handle(remove_pool, handle, hooks.user_data);
                    }
                }
            }
        }
        record.handle = -1;
    }
}

// Original VA 0x41DB40, RVA 0x1DB40, source-2020.
void destroy_worker_record12_range(WorkerRecord12* first,
                                   WorkerRecord12* last,
                                   const WorkerRecord12DestroyHooks& hooks) {
    for (; first != last; ++first) {
        destroy_worker_record12(*first, hooks);
    }
}

// Original VA 0x41DA10, RVA 0x1DA10, source-1984.
bool reallocate_worker_record12_vector(WorkerRecord12Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecord12VectorHooks& hooks) {
    auto release_storage = [&hooks](void* ptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(ptr, hooks.user_data);
        } else {
            ::operator delete(ptr);
        }
    };

    WorkerRecord12* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kWorkerRecord12VectorMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes = static_cast<std::size_t>(capacity) * sizeof(WorkerRecord12);
        replacement = hooks.allocate != nullptr
                          ? static_cast<WorkerRecord12*>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<WorkerRecord12*>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    try {
        if (hooks.copy_construct != nullptr) {
            hooks.copy_construct(vector.begin, vector.end, replacement, capacity, hooks.user_data);
        } else {
            WorkerRecord12CopyConstructHooks copy_hooks{};
            copy_hooks.get_pool = hooks.destroy_hooks.get_pool;
            copy_hooks.destroy_hooks = hooks.destroy_hooks;
            copy_hooks.user_data = hooks.destroy_hooks.user_data;
            (void)copy_construct_worker_record12_range(
                vector.begin, vector.end, replacement, copy_hooks);
        }
    } catch (...) {
        release_storage(replacement);
        throw;
    }

    const std::ptrdiff_t count = vector.begin != nullptr ? (vector.end - vector.begin) : 0;
    if (vector.begin != nullptr) {
        if (hooks.destroy_range != nullptr) {
            hooks.destroy_range(vector.begin,
                                vector.end,
                                static_cast<std::int32_t>(count),
                                hooks.user_data);
        } else {
            destroy_worker_record12_range(vector.begin, vector.end, hooks.destroy_hooks);
        }
        // Reload vector.begin after destroy_range, matching the original push.
        release_storage(vector.begin);
    }

    vector.begin = replacement;
    vector.capacity_end = replacement != nullptr ? (replacement + capacity) : nullptr;
    vector.end = replacement != nullptr ? (replacement + count) : nullptr;
    return true;
}

// Original VA 0x41C5E0, RVA 0x1C5E0, source-1982.
bool reallocate_worker_pair_vector(WorkerPairVector& vector,
                                   std::uint32_t capacity,
                                   const WorkerPairVectorHooks& hooks) {
    auto release_storage = [&hooks](void* ptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(ptr, hooks.user_data);
        } else {
            ::operator delete(ptr);
        }
    };

    WorkerPair* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kWorkerPairVectorMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes = static_cast<std::size_t>(capacity) * sizeof(WorkerPair);
        replacement = hooks.allocate != nullptr
                          ? static_cast<WorkerPair*>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<WorkerPair*>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    try {
        (void)copy_construct_worker_pair_range(vector.begin, vector.end, replacement, hooks);
    } catch (...) {
        release_storage(replacement);
        throw;
    }

    const std::ptrdiff_t count = vector.begin != nullptr ? (vector.end - vector.begin) : 0;
    if (vector.begin != nullptr) {
        if (hooks.release_name != nullptr) {
            for (WorkerPair* source = vector.begin; source != vector.end; ++source) {
                hooks.release_name(&source->name_offset, hooks.user_data);
            }
        }
        // Reload vector.begin after release_name callbacks.
        release_storage(vector.begin);
    }

    vector.begin = replacement;
    vector.capacity_end = replacement != nullptr ? (replacement + capacity) : nullptr;
    vector.end = replacement != nullptr ? (replacement + count) : nullptr;
    return true;
}

namespace {

// Signed 32-bit byte distance divided toward zero by `stride`, matching i386
// sub + cdq + idiv without UB on the most negative 32-bit difference.
std::int32_t signed_record_count_32(std::uintptr_t end_addr,
                                    std::uintptr_t begin_addr,
                                    std::uint32_t stride) {
    const std::uint32_t difference =
        static_cast<std::uint32_t>(end_addr) - static_cast<std::uint32_t>(begin_addr);
    return difference < 0x80000000u
               ? static_cast<std::int32_t>(difference / stride)
               : -static_cast<std::int32_t>((0u - difference) / stride);
}

void* allocate_record_storage(std::uint32_t bytes, const WorkerRecordVectorHooks& hooks) {
    if (hooks.allocate != nullptr) {
        return hooks.allocate(bytes, hooks.user_data);
    }
    return ::operator new(static_cast<std::size_t>(bytes), std::nothrow);
}

void deallocate_record_storage(void* ptr, const WorkerRecordVectorHooks& hooks) {
    if (hooks.deallocate != nullptr) {
        hooks.deallocate(ptr, hooks.user_data);
    } else {
        ::operator delete(ptr);
    }
}

void copy_chunk_snapshot(std::uint8_t* to, const std::uint8_t* from, std::size_t count) {
    std::uint8_t temp[16];
    for (std::size_t i = 0u; i < count; ++i) {
        temp[i] = from[i];
    }
    for (std::size_t i = 0u; i < count; ++i) {
        to[i] = temp[i];
    }
}

} // namespace

// Original VA 0x520C40, RVA 0x120C40, source-736.
void* copy_worker_record32_range(const void* begin, const void* end, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    while (source != finish) {
        if (output != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(source);
            auto* to = reinterpret_cast<std::uint8_t*>(output);
            copy_chunk_snapshot(to, from, 16u);
            for (std::size_t offset = 16u; offset < 32u; offset += 4u) {
                copy_chunk_snapshot(to + offset, from + offset, 4u);
            }
        }
        source += 32u;
        output += 32u;
    }
    return reinterpret_cast<void*>(output);
}

// Original VA 0x520A60, RVA 0x120A60, source-1341.
void* transfer_worker_record40_range(const void* begin, const void* end, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t target = reinterpret_cast<std::uintptr_t>(destination);
    while (source != finish) {
        if (target != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(source);
            auto* to = reinterpret_cast<std::uint8_t*>(target);
            copy_chunk_snapshot(to, from, 16u);
            for (std::size_t offset = 16u; offset < 40u; offset += 4u) {
                copy_chunk_snapshot(to + offset, from + offset, 4u);
            }
        }
        source += 40u;
        target += 40u;
    }
    return reinterpret_cast<void*>(target);
}

// Original VA 0x520AD0, RVA 0x120AD0, source-1332.
void* transfer_worker_record56_range(const void* first, const void* last, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != end) {
        if (dst != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(src);
            auto* to = reinterpret_cast<std::uint8_t*>(dst);
            copy_chunk_snapshot(to, from, 16u);
            for (std::size_t offset = 16u; offset < 52u; offset += 4u) {
                copy_chunk_snapshot(to + offset, from + offset, 4u);
            }
            // Bytes [54..55] are padding and remain untouched in destination.
            to[52] = from[52];
            to[53] = from[53];
        }
        src += 56u;
        dst += 56u;
    }
    return reinterpret_cast<void*>(dst);
}

// Original VA 0x520B60, RVA 0x120B60, source-1325.
void* construct_worker_record64_range(const void* first, const void* last, void* destination) {
    std::uintptr_t in = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t out = reinterpret_cast<std::uintptr_t>(destination);
    while (in != end) {
        if (out != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(in);
            auto* to = reinterpret_cast<std::uint8_t*>(out);
            copy_chunk_snapshot(to, from, 16u);
            // The 48-byte member constructor (record48-zero-copy-construct)
            // zeroes bytes [16..63] before three sequential 16-byte snapshots.
            for (std::size_t i = 0u; i < 48u; ++i) {
                to[16u + i] = 0u;
            }
            for (std::size_t offset = 16u; offset < 64u; offset += 16u) {
                copy_chunk_snapshot(to + offset, from + offset, 16u);
            }
        }
        in += 64u;
        out += 64u;
    }
    return reinterpret_cast<void*>(out);
}

// Original VA 0x520BB0, RVA 0x120BB0, source-1318.
void* move_worker_record84_range(const void* begin, const void* end, void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t stop = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != stop) {
        if (dst != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(src);
            auto* to = reinterpret_cast<std::uint8_t*>(dst);
            for (std::size_t offset = 0u; offset < 48u; offset += 16u) {
                copy_chunk_snapshot(to + offset, from + offset, 16u);
            }
            for (std::size_t offset = 48u; offset < 84u; offset += 4u) {
                copy_chunk_snapshot(to + offset, from + offset, 4u);
            }
        }
        src += 84u;
        dst += 84u;
    }
    return reinterpret_cast<void*>(dst);
}

// Original VA 0x520080, RVA 0x120080, source-1916.
bool reallocate_worker_record32_vector(WorkerRecord32Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord32VectorMaxCapacity) {
            replacement = static_cast<std::uint8_t*>(
                allocate_record_storage(capacity * 32u, hooks));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)copy_worker_record32_range(vector.begin, vector.end, replacement);

    // Reload container pointers after copy and before delete; update fields after delete.
    std::uint8_t* const old_begin = vector.begin;
    const std::uintptr_t occupied =
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(old_begin)) &
        ~std::uintptr_t(31u);
    if (old_begin != nullptr) {
        deallocate_record_storage(old_begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.end = reinterpret_cast<std::uint8_t*>(base + occupied);
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity * 32u)));
    vector.begin = replacement;
    return true;
}

// Original VA 0x51FC10, RVA 0x11FC10, source-1951.
bool reallocate_worker_record40_vector(WorkerRecord40Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord40VectorMaxCapacity) {
            replacement = static_cast<std::uint8_t*>(
                allocate_record_storage(capacity * 40u, hooks));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)transfer_worker_record40_range(vector.begin, vector.end, replacement);

    std::uint8_t* const old_begin = vector.begin;
    const std::int32_t count = signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.end),
        reinterpret_cast<std::uintptr_t>(old_begin),
        40u);
    if (old_begin != nullptr) {
        deallocate_record_storage(old_begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity * 40u)));
    vector.end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(count) * 40u));
    return true;
}

// Original VA 0x51FD40, RVA 0x11FD40, source-1969.
bool reallocate_worker_record56_vector(WorkerRecord56Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord56VectorMaxCapacity) {
            replacement = static_cast<std::uint8_t*>(
                allocate_record_storage(capacity * 56u, hooks));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)transfer_worker_record56_range(vector.begin, vector.end, replacement);

    std::uint8_t* const old_begin = vector.begin;
    const std::int32_t count = signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.end),
        reinterpret_cast<std::uintptr_t>(old_begin),
        56u);
    if (old_begin != nullptr) {
        deallocate_record_storage(old_begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity * 56u)));
    vector.end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(count) * 56u));
    return true;
}

// Original VA 0x51FF50, RVA 0x11FF50, source-1947.
bool reallocate_worker_record84_vector(WorkerRecord84Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord84VectorMaxCapacity) {
            replacement = static_cast<std::uint8_t*>(
                allocate_record_storage(capacity * 84u, hooks));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)move_worker_record84_range(vector.begin, vector.end, replacement);

    std::uint8_t* const old_begin = vector.begin;
    const std::int32_t count = signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.end),
        reinterpret_cast<std::uintptr_t>(old_begin),
        84u);
    if (old_begin != nullptr) {
        deallocate_record_storage(old_begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity * 84u)));
    vector.end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(count) * 84u));
    return true;
}

// Original VA 0x41DB10, RVA 0x1DB10, source-534.
void record12_default_initialize(void* destination, std::uint32_t count) {
    std::uintptr_t address = reinterpret_cast<std::uintptr_t>(destination);
    const std::uint32_t zero = 0u;
    const std::uint32_t invalid_handle = 0xffffffffu;
    while (count != 0u) {
        if (address != 0u) {
            auto* record = reinterpret_cast<std::uint8_t*>(address);
            std::memcpy(record + 0u, &zero, sizeof(zero));
            std::memcpy(record + 4u, &invalid_handle, sizeof(invalid_handle));
            std::memcpy(record + 8u, &zero, sizeof(zero));
        }
        address += 12u;
        --count;
    }
}

// Original VA 0x437ED0, RVA 0x37ED0, source-554.
void record12_zero_initialize(void* destination, std::uint32_t count) {
    std::uintptr_t address = reinterpret_cast<std::uintptr_t>(destination);
    const std::uint32_t zero = 0u;
    while (count != 0u) {
        if (address != 0u) {
            auto* record = reinterpret_cast<std::uint8_t*>(address);
            std::memcpy(record + 0u, &zero, sizeof(zero));
            std::memcpy(record + 4u, &zero, sizeof(zero));
            std::memcpy(record + 8u, &zero, sizeof(zero));
        }
        address += 12u;
        --count;
    }
}

// Original VA 0x43E7A0, RVA 0x3E7A0, source-595.
void* copy_assign_record12_range(const void* first, const void* last, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    while (source != finish) {
        const auto* from = reinterpret_cast<const std::uint8_t*>(source);
        auto* to = reinterpret_cast<std::uint8_t*>(output);
        // Preserve the original two-stage MOVQ + MOV32 transfer for overlapping ranges.
        copy_chunk_snapshot(to, from, 8u);
        copy_chunk_snapshot(to + 8u, from + 8u, 4u);
        source += 12u;
        output += 12u;
    }
    return reinterpret_cast<void*>(output);
}

// Original VA 0x437FE0, RVA 0x37FE0, source-639.
void* copy_construct_record12_range(const void* first, const void* last, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    while (source != finish) {
        if (output != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(source);
            auto* to = reinterpret_cast<std::uint8_t*>(output);
            // Ordered 32-bit word stores preserve forward overlap propagation.
            copy_chunk_snapshot(to, from, 4u);
            copy_chunk_snapshot(to + 4u, from + 4u, 4u);
            copy_chunk_snapshot(to + 8u, from + 8u, 4u);
        }
        source += 12u;
        output += 12u;
    }
    return reinterpret_cast<void*>(output);
}

// Original VA 0x42BB40, RVA 0x2BB40, source-967.
void* copy_record12_range(const void* begin, const void* end, void* destination) {
    std::uintptr_t source = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t finish = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    while (source != finish) {
        if (output != 0u) {
            const auto* from = reinterpret_cast<const std::uint8_t*>(source);
            auto* to = reinterpret_cast<std::uint8_t*>(output);
            // MOVQ snapshots 8 bytes before storing; the trailing 4 bytes are read after.
            copy_chunk_snapshot(to, from, 8u);
            copy_chunk_snapshot(to + 8u, from + 8u, 4u);
        }
        source += 12u;
        output += 12u;
    }
    return reinterpret_cast<void*>(output);
}

// Original VA 0x5A95F0, RVA 0x1A95F0, source-1051.
std::uint32_t select_record12_growth_capacity(const VectorHeader32& header,
                                              std::uint32_t minimum) {
    const std::uint32_t capacity =
        static_cast<std::uint32_t>(signed_record_count_32(header.capacity_end, header.begin, 12u));
    const std::uint32_t half = capacity >> 1u;
    const std::uint32_t grown = (kWorkerRecord12VectorMaxCapacity - half < capacity)
                                    ? 0u
                                    : static_cast<std::uint32_t>(capacity + half);
    return grown < minimum ? minimum : grown;
}

// Original VA 0x429B50, RVA 0x29B50, source-1949.
bool reallocate_opaque_record12_vector(OpaqueRecord12Vector& vector,
                                       std::uint32_t capacity,
                                       const OpaqueRecord12VectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord12VectorMaxCapacity) {
            const std::uint32_t bytes = static_cast<std::uint32_t>(capacity * 12u);
            replacement = hooks.allocate != nullptr
                              ? static_cast<std::uint8_t*>(hooks.allocate(bytes, hooks.user_data))
                              : static_cast<std::uint8_t*>(
                                    ::operator new(static_cast<std::size_t>(bytes), std::nothrow));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)copy_record12_range(vector.begin, vector.end, replacement);

    // Reload container pointers after copy; deallocate old buffer before updating fields.
    std::uint8_t* const old_begin = vector.begin;
    const std::int32_t count = signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.end),
        reinterpret_cast<std::uintptr_t>(old_begin),
        12u);
    if (old_begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(old_begin, hooks.user_data);
        } else {
            ::operator delete(old_begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.begin = replacement;
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity * 12u)));
    vector.end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(count) * 12u));
    return true;
}

// Original VA 0x429BE0, RVA 0x29BE0, source-1948.
bool ensure_opaque_record12_vector_spare(OpaqueRecord12Vector& vector,
                                         const void* unused_slot,
                                         const OpaqueRecord12VectorHooks& hooks) {
    (void)unused_slot;
    const std::uint32_t spare = static_cast<std::uint32_t>(signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.capacity_end),
        reinterpret_cast<std::uintptr_t>(vector.end),
        12u));
    if (spare >= 1u) {
        return true;
    }

    const std::uint32_t size = static_cast<std::uint32_t>(signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.end),
        reinterpret_cast<std::uintptr_t>(vector.begin),
        12u));
    if (static_cast<std::uint32_t>(kWorkerRecord12VectorMaxCapacity - size) < 1u) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kWorkerVectorTooLongMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t capacity = static_cast<std::uint32_t>(signed_record_count_32(
        reinterpret_cast<std::uintptr_t>(vector.capacity_end),
        reinterpret_cast<std::uintptr_t>(vector.begin),
        12u));
    const std::uint32_t minimum = static_cast<std::uint32_t>(size + 1u);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kWorkerRecord12VectorMaxCapacity - half < capacity)
                              ? 0u
                              : static_cast<std::uint32_t>(capacity + half);
    if (grown < minimum) {
        grown = minimum;
    }

    if (hooks.reallocate_override != nullptr) {
        hooks.reallocate_override(&vector, grown, hooks.user_data);
        return true;
    }
    return reallocate_opaque_record12_vector(vector, grown, hooks);
}

// Original VA 0x43E7D0, RVA 0x3E7D0, source-742.
NestedVector12* assign_nested_vector12_range(const NestedVector12* first,
                                             const NestedVector12* last,
                                             NestedVector12* destination,
                                             const NestedVector12AssignHooks& hooks) {
    while (first != last) {
        if (hooks.assign != nullptr) {
            hooks.assign(destination, first, hooks.user_data);
        } else {
            *destination = *first;
        }
        ++first;
        ++destination;
    }
    return destination;
}

// Original VA 0x490E70, RVA 0x90E70, source-504.
bool copy_nested_record12_pair(NestedRecordPairOwner& owner, void* first, void* second) {
    std::uint8_t* source = owner.nested;
    if (source == nullptr) {
        return false;
    }
    auto* out_first = static_cast<std::uint8_t*>(first);
    copy_chunk_snapshot(out_first, source + 0x70u, 8u);
    copy_chunk_snapshot(out_first + 8u, source + 0x78u, 4u);
    // Reload nested pointer: first output may alias and redirect owner.nested.
    source = owner.nested;
    auto* out_second = static_cast<std::uint8_t*>(second);
    copy_chunk_snapshot(out_second, source + 0x64u, 8u);
    copy_chunk_snapshot(out_second + 8u, source + 0x6cu, 4u);
    return true;
}

namespace {

std::uint32_t signed_sar_32(std::uintptr_t end_addr,
                            std::uintptr_t begin_addr,
                            unsigned shift) {
    const std::uint32_t diff =
        static_cast<std::uint32_t>(end_addr) - static_cast<std::uint32_t>(begin_addr);
    const std::uint32_t sign_mask =
        (diff & 0x80000000u) != 0u ? (~0u << (32u - shift)) : 0u;
    return (diff >> shift) | sign_mask;
}

bool default_reallocate_pointer_vector(WorkerOpaquePointerVector& vector,
                                       std::uint32_t capacity,
                                       const WorkerPointerVectorHooks& hooks) {
    void** replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kWorkerPointerVectorMaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::size_t bytes = static_cast<std::size_t>(capacity) * sizeof(void*);
        replacement = hooks.allocate != nullptr
                          ? static_cast<void**>(hooks.allocate(bytes, hooks.user_data))
                          : static_cast<void**>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    const std::ptrdiff_t count =
        (vector.begin != nullptr && vector.end != nullptr) ? (vector.end - vector.begin) : 0;
    if (count > 0 && replacement != nullptr) {
        std::memcpy(replacement, vector.begin, static_cast<std::size_t>(count) * sizeof(void*));
    }

    if (vector.begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(vector.begin, hooks.user_data);
        } else {
            ::operator delete(vector.begin);
        }
    }

    vector.begin = replacement;
    vector.capacity_end = replacement != nullptr ? (replacement + capacity) : nullptr;
    vector.end = replacement != nullptr ? (replacement + count) : nullptr;
    return true;
}

bool default_reallocate_u16_vector(WorkerU16Vector& vector, std::uint32_t capacity) {
    std::uint16_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity > kWorkerU16VectorMaxCapacity) {
            return false;
        }
        const std::size_t bytes = static_cast<std::size_t>(capacity) * sizeof(std::uint16_t);
        replacement = static_cast<std::uint16_t*>(::operator new(bytes, std::nothrow));
        if (replacement == nullptr) {
            return false;
        }
    }
    const std::ptrdiff_t count =
        (vector.begin != nullptr && vector.end != nullptr) ? (vector.end - vector.begin) : 0;
    if (count > 0 && replacement != nullptr) {
        std::memcpy(replacement,
                    vector.begin,
                    static_cast<std::size_t>(count) * sizeof(std::uint16_t));
    }
    if (vector.begin != nullptr) {
        ::operator delete(vector.begin);
    }
    vector.begin = replacement;
    vector.capacity_end = replacement != nullptr ? (replacement + capacity) : nullptr;
    vector.end = replacement != nullptr ? (replacement + count) : nullptr;
    return true;
}

struct DefaultWorkerViewNode {
    WorkerVb0Object base{};
    WorkerReleaseOwner owner{};
    WorkerView view{};
};
static_assert(std::is_standard_layout_v<WorkerViewParent>,
              "WorkerViewParent must be standard layout");
static_assert(std::is_standard_layout_v<DefaultWorkerViewNode>,
              "DefaultWorkerViewNode must be standard layout");

constexpr std::ptrdiff_t kDefaultWorkerViewParentVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(WorkerViewParent, owner)),
};

constexpr std::ptrdiff_t kDefaultWorkerViewNodeVbtable[2] = {
    0,
    static_cast<std::ptrdiff_t>(offsetof(DefaultWorkerViewNode, owner)),
};

void default_delete_view_parent(WorkerReleaseOwner* owner, int flags, void* user_data) {
    (void)flags;
    (void)user_data;
    auto* const parent = reinterpret_cast<WorkerViewParent*>(
        reinterpret_cast<std::uint8_t*>(owner) - offsetof(WorkerViewParent, owner));
    delete parent;
}

void default_delete_view_node(WorkerReleaseOwner* owner, int flags, void* user_data) {
    (void)flags;
    (void)user_data;
    auto* const node = reinterpret_cast<DefaultWorkerViewNode*>(
        reinterpret_cast<std::uint8_t*>(owner) - offsetof(DefaultWorkerViewNode, owner));
    delete node;
}

void assign_vb0_slot(WorkerVb0Object*& slot,
                     WorkerVb0Object* next,
                     const WorkerReleaseHooks& release_hooks) {
    if (slot == next) {
        return;
    }
    if (slot != nullptr) {
        decrement_and_release(resolve_vb0_owner(slot), release_hooks);
    }
    slot = next;
    if (next != nullptr) {
        ++resolve_vb0_owner(next)->references;
    }
}

} // namespace

// Original VA 0x51FE60, RVA 0x11FE60, Decomp/native/worker_record64_reallocate.S.
bool reallocate_worker_record64_vector(WorkerRecord64Vector& vector,
                                       std::uint32_t capacity,
                                       const WorkerRecordVectorHooks& hooks) {
    std::uint8_t* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kWorkerRecord64VectorMaxCapacity) {
            replacement = static_cast<std::uint8_t*>(
                allocate_record_storage(static_cast<std::uint32_t>(capacity << 6u), hooks));
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    (void)construct_worker_record64_range(vector.begin, vector.end, replacement);

    // Reload container pointers after copy and before delete; update fields after delete.
    std::uint8_t* const old_begin = vector.begin;
    const std::uintptr_t occupied =
        (reinterpret_cast<std::uintptr_t>(vector.end) -
         reinterpret_cast<std::uintptr_t>(old_begin)) &
        ~std::uintptr_t(63u);
    if (old_begin != nullptr) {
        deallocate_record_storage(old_begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    vector.end = reinterpret_cast<std::uint8_t*>(base + occupied);
    vector.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::uintptr_t>(static_cast<std::uint32_t>(capacity << 6u)));
    vector.begin = replacement;
    return true;
}

// Original VA 0x51DB50, RVA 0x11DB50, Decomp/native/worker_reserve_record_vectors.S.
bool reserve_worker_record_vectors(WorkerRecordVectorBank& bank,
                                   const WorkerRecordVectorReserveHooks& hooks) {
    auto reserve40 = [&hooks](WorkerRecord40Vector& vec, std::uint32_t min_cap) -> bool {
        const std::uint32_t cap = static_cast<std::uint32_t>(signed_record_count_32(
            reinterpret_cast<std::uintptr_t>(vec.capacity_end),
            reinterpret_cast<std::uintptr_t>(vec.begin),
            40u));
        if (cap >= min_cap) {
            return true;
        }
        if (hooks.reallocate_40 != nullptr) {
            return hooks.reallocate_40(&vec, min_cap, hooks.user_data);
        }
        return reallocate_worker_record40_vector(vec, min_cap, hooks.record_hooks);
    };
    auto reserve56 = [&hooks](WorkerRecord56Vector& vec, std::uint32_t min_cap) -> bool {
        const std::uint32_t cap = static_cast<std::uint32_t>(signed_record_count_32(
            reinterpret_cast<std::uintptr_t>(vec.capacity_end),
            reinterpret_cast<std::uintptr_t>(vec.begin),
            56u));
        if (cap >= min_cap) {
            return true;
        }
        if (hooks.reallocate_56 != nullptr) {
            return hooks.reallocate_56(&vec, min_cap, hooks.user_data);
        }
        return reallocate_worker_record56_vector(vec, min_cap, hooks.record_hooks);
    };
    auto reserve64 = [&hooks](WorkerRecord64Vector& vec, std::uint32_t min_cap) -> bool {
        const std::uint32_t cap = signed_sar_32(
            reinterpret_cast<std::uintptr_t>(vec.capacity_end),
            reinterpret_cast<std::uintptr_t>(vec.begin),
            6u);
        if (cap >= min_cap) {
            return true;
        }
        if (hooks.reallocate_64 != nullptr) {
            return hooks.reallocate_64(&vec, min_cap, hooks.user_data);
        }
        return reallocate_worker_record64_vector(vec, min_cap, hooks.record_hooks);
    };
    auto reserve84 = [&hooks](WorkerRecord84Vector& vec, std::uint32_t min_cap) -> bool {
        const std::uint32_t cap = static_cast<std::uint32_t>(signed_record_count_32(
            reinterpret_cast<std::uintptr_t>(vec.capacity_end),
            reinterpret_cast<std::uintptr_t>(vec.begin),
            84u));
        if (cap >= min_cap) {
            return true;
        }
        if (hooks.reallocate_84 != nullptr) {
            return hooks.reallocate_84(&vec, min_cap, hooks.user_data);
        }
        return reallocate_worker_record84_vector(vec, min_cap, hooks.record_hooks);
    };
    auto reserve32 = [&hooks](WorkerRecord32Vector& vec, std::uint32_t min_cap) -> bool {
        const std::uint32_t cap = signed_sar_32(
            reinterpret_cast<std::uintptr_t>(vec.capacity_end),
            reinterpret_cast<std::uintptr_t>(vec.begin),
            5u);
        if (cap >= min_cap) {
            return true;
        }
        if (hooks.reallocate_32 != nullptr) {
            return hooks.reallocate_32(&vec, min_cap, hooks.user_data);
        }
        return reallocate_worker_record32_vector(vec, min_cap, hooks.record_hooks);
    };

    for (std::uint32_t i = 0u; i < kWorkerRecordBucketCount; ++i) {
        WorkerRecordVectorBucket& bucket = bank.buckets[i];
        if (!reserve40(bucket.records40_a, 0x20u)) {
            return false;
        }
        if (!reserve40(bucket.records40_b, 0x40u)) {
            return false;
        }
        if (!reserve56(bucket.records56_a, 0x20u)) {
            return false;
        }
        if (!reserve56(bucket.records56_b, 0x20u)) {
            return false;
        }
        if (!reserve64(bucket.records64, 0x20u)) {
            return false;
        }
        if (!reserve84(bucket.records84_a, 0x20u)) {
            return false;
        }
        if (!reserve84(bucket.records84_b, 0x20u)) {
            return false;
        }
        if (!reserve32(bucket.records32, 0x20u)) {
            return false;
        }
    }
    return true;
}

// Original VA 0x41C7C0, RVA 0x1C7C0, Decomp/native/worker_pair_copy_construct_range.S.
WorkerPair* copy_construct_worker_pair_range(const WorkerPair* first,
                                             const WorkerPair* last,
                                             WorkerPair* destination,
                                             const WorkerPairVectorHooks& hooks) {
    const std::uintptr_t initial_dest = reinterpret_cast<std::uintptr_t>(destination);
    std::uintptr_t cursor = initial_dest;
    try {
        while (first != last) {
            if (cursor != 0u) {
                auto* const dst = reinterpret_cast<WorkerPair*>(cursor);
                if (hooks.construct_name != nullptr) {
                    const char* const text = reinterpret_cast<const char*>(
                        hooks.pool_base + first->name_offset + 4u);
                    hooks.construct_name(&dst->name_offset, text, hooks.user_data);
                } else {
                    dst->name_offset = first->name_offset;
                }
                dst->value = first->value;
            }
            cursor += sizeof(WorkerPair);
            ++first;
        }
    } catch (...) {
        if (hooks.release_name != nullptr) {
            for (std::uintptr_t destroy_cur = initial_dest;
                 destroy_cur != cursor;
                 destroy_cur += sizeof(WorkerPair)) {
                if (destroy_cur != 0u) {
                    auto* const pair = reinterpret_cast<WorkerPair*>(destroy_cur);
                    hooks.release_name(&pair->name_offset, hooks.user_data);
                }
            }
        }
        throw;
    }
    return reinterpret_cast<WorkerPair*>(cursor);
}

// Original VA 0x42BFD0, RVA 0x2BFD0, Decomp/native/worker_pair_vector_construct.S.
WorkerPointerVectorPair* construct_worker_pair_vector(WorkerPointerVectorPair& pair,
                                                      const WorkerPointerVectorHooks& hooks) {
    pair.first.begin = nullptr;
    pair.first.end = nullptr;
    pair.first.capacity_end = nullptr;
    pair.second.begin = nullptr;
    pair.second.end = nullptr;
    pair.second.capacity_end = nullptr;

    auto ensure_initial = [&hooks](WorkerOpaquePointerVector& vec) {
        const std::uint32_t cap =
            static_cast<std::uint32_t>(vec.capacity_end - vec.begin);
        if (cap < kWorkerPairVectorInitialReserve) {
            if (hooks.reallocate != nullptr) {
                (void)hooks.reallocate(&vec, kWorkerPairVectorInitialReserve, hooks.user_data);
            } else {
                (void)default_reallocate_pointer_vector(
                    vec, kWorkerPairVectorInitialReserve, hooks);
            }
        }
    };

    ensure_initial(pair.first);
    ensure_initial(pair.second);
    return &pair;
}

// Original VA 0x429CE0, RVA 0x29CE0, Decomp/native/worker_pointer_ensure_spare.S.
bool ensure_worker_pointer_vector_spare(WorkerOpaquePointerVector& vector,
                                        const WorkerPointerVectorHooks& hooks) {
    const std::uint32_t spare =
        static_cast<std::uint32_t>(vector.capacity_end - vector.end);
    if (spare >= 1u) {
        return true;
    }

    const std::uint32_t size = static_cast<std::uint32_t>(vector.end - vector.begin);
    if (static_cast<std::uint32_t>(kWorkerPointerVectorMaxCapacity - size) < 1u) {
        if (hooks.on_length_error != nullptr) {
            hooks.on_length_error(kWorkerVectorTooLongMessage, hooks.user_data);
        }
        return false;
    }

    const std::uint32_t capacity =
        static_cast<std::uint32_t>(vector.capacity_end - vector.begin);
    const std::uint32_t minimum = static_cast<std::uint32_t>(size + 1u);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kWorkerPointerVectorMaxCapacity - half < capacity)
                              ? 0u
                              : static_cast<std::uint32_t>(capacity + half);
    if (grown < minimum) {
        grown = minimum;
    }

    if (hooks.reallocate != nullptr) {
        return hooks.reallocate(&vector, grown, hooks.user_data);
    }
    return default_reallocate_pointer_vector(vector, grown, hooks);
}

// Original VA 0x42C2A0, RVA 0x2C2A0, Decomp/native/worker_pointer_vector_append.S.
bool append_worker_pointer_vector(WorkerOpaquePointerVector& vector,
                                  void* const* value_ptr,
                                  const WorkerPointerVectorHooks& hooks) {
    const std::uintptr_t val_addr = reinterpret_cast<std::uintptr_t>(value_ptr);
    const std::uintptr_t begin_addr = reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t end_addr = reinterpret_cast<std::uintptr_t>(vector.end);

    auto grow = [&vector, &hooks]() -> bool {
        if (hooks.ensure_spare_override != nullptr) {
            return hooks.ensure_spare_override(&vector, hooks.user_data);
        }
        return ensure_worker_pointer_vector_spare(vector, hooks);
    };

    if (val_addr < end_addr && begin_addr <= val_addr) {
        const std::ptrdiff_t index = value_ptr - vector.begin;
        if (vector.end == vector.capacity_end) {
            if (!grow()) {
                return false;
            }
        }
        void** const dest = vector.end;
        if (dest != nullptr) {
            *dest = vector.begin[index];
        }
        vector.end = reinterpret_cast<void**>(
            reinterpret_cast<std::uintptr_t>(vector.end) + sizeof(void*));
        return true;
    }

    if (vector.end == vector.capacity_end) {
        if (!grow()) {
            return false;
        }
    }
    void** const dest = vector.end;
    if (dest != nullptr) {
        *dest = *value_ptr;
    }
    vector.end = reinterpret_cast<void**>(
        reinterpret_cast<std::uintptr_t>(vector.end) + sizeof(void*));
    return true;
}

// Original VA 0x440CC0, RVA 0x40CC0, Decomp/native/worker_quad_vector_reserve.S.
bool reserve_worker_quad_vectors(WorkerQuadVectors& quad,
                                 std::uint32_t requested_capacity,
                                 const WorkerQuadVectorReserveHooks& hooks) {
    auto reserve_u16 = [requested_capacity, &hooks](WorkerU16Vector& vec) -> bool {
        const std::uint32_t cap = static_cast<std::uint32_t>(vec.capacity_end - vec.begin);
        if (cap >= requested_capacity) {
            return true;
        }
        if (requested_capacity > kWorkerU16VectorMaxCapacity) {
            if (hooks.on_length_error != nullptr) {
                hooks.on_length_error(kWorkerVectorTooLongMessage, hooks.user_data);
            }
            return false;
        }
        if (hooks.reallocate_u16 != nullptr) {
            return hooks.reallocate_u16(&vec, requested_capacity, hooks.user_data);
        }
        return default_reallocate_u16_vector(vec, requested_capacity);
    };

    // Original order: u16_0 (+0x00), u16_2 (+0x18), u16_1 (+0x0c), pairs (+0x24).
    if (!reserve_u16(quad.u16_0)) {
        return false;
    }
    if (!reserve_u16(quad.u16_2)) {
        return false;
    }
    if (!reserve_u16(quad.u16_1)) {
        return false;
    }

    const std::uint32_t pair_cap =
        static_cast<std::uint32_t>(quad.pairs.capacity_end - quad.pairs.begin);
    if (pair_cap < requested_capacity) {
        if (requested_capacity > kWorkerPairVectorMaxCapacity) {
            if (hooks.on_length_error != nullptr) {
                hooks.on_length_error(kWorkerVectorTooLongMessage, hooks.user_data);
            }
            return false;
        }
        if (hooks.reallocate_pairs != nullptr) {
            return hooks.reallocate_pairs(&quad.pairs, requested_capacity, hooks.user_data);
        }
        return reallocate_worker_pair_vector(quad.pairs, requested_capacity, hooks.pair_hooks);
    }
    return true;
}

// Original VA 0x4248E0, RVA 0x248E0, Decomp/native/worker_resource_parameter_update.S.
void update_worker_resource_parameter(WorkerState& state,
                                      float target_value,
                                      float duration,
                                      std::uint32_t mode,
                                      std::int32_t channel,
                                      std::int32_t sub_index) {
    std::int32_t start = 0;
    std::int32_t limit = 0;
    if (sub_index == 2) {
        start = 0;
        limit = 2;
    } else {
        if (sub_index == std::numeric_limits<std::int32_t>::max()) {
            return;
        }
        start = sub_index;
        limit = sub_index + 1;
    }

    const float base_rate = 1.0f / duration; // 0xa06558 == 1.0f
    std::uint32_t target_bits = 0u;
    std::memcpy(&target_bits, &target_value, sizeof(target_bits));

    for (std::int32_t idx = start; idx < limit; ++idx) {
        const std::size_t slot = static_cast<std::size_t>(channel * 2 + idx);
        float current_value = 0.0f;
        std::memcpy(&current_value, &state.zero_words_a[slot], sizeof(current_value));

        const bool unchanged =
            (current_value == target_value) && (mode == state.state_words[slot]);
        if (!unchanged) {
            state.state_words[slot] = mode;
        }

        state.zero_words_b[slot] = target_bits;
        state.values[slot] = (current_value > target_value) ? (base_rate * -1.0f) : base_rate;

        if (!unchanged) {
            state.flag_bytes[static_cast<std::size_t>(channel * 3 + idx)] = 1u;
            state.flag_bytes[static_cast<std::size_t>(channel * 3 + 2)] = 1u;
        }
    }
}

// Original VA 0x421E50, RVA 0x21E50, Decomp/native/worker_view_initialize.S.
void initialize_worker_view_owner(WorkerViewBinding& binding,
                                  std::uint8_t flag,
                                  const WorkerViewInitializeHooks& hooks) {
    if (hooks.release_override != nullptr) {
        hooks.release_override(&binding, hooks.user_data);
    } else {
        release_worker_view(binding, hooks.release_hooks);
    }

    WorkerViewParent* new_parent = nullptr;
    if (hooks.allocate_parent != nullptr || hooks.construct_parent != nullptr) {
        void* const raw_parent =
            hooks.allocate_parent != nullptr
                ? hooks.allocate_parent(0x1d4u, hooks.user_data)
                : ::operator new(sizeof(WorkerViewParent), std::nothrow);
        if (raw_parent != nullptr) {
            WorkerResourceNameHandle temp_handle{};
            if (hooks.construct_name_override != nullptr) {
                hooks.construct_name_override(&temp_handle, hooks.default_name, hooks.user_data);
            } else {
                (void)construct_resource_name_handle(
                    temp_handle, hooks.default_name, hooks.name_handle_hooks);
            }
            if (hooks.construct_parent != nullptr) {
                new_parent = hooks.construct_parent(
                    raw_parent, temp_handle, 0x7fffffff, 4u, 0u, 0u, 1u, hooks.user_data);
            } else {
                new_parent = ::new (raw_parent) WorkerViewParent{};
                new_parent->base.vbtable = kDefaultWorkerViewParentVbtable;
                new_parent->owner.release = default_delete_view_parent;
                new_parent->owner.references = 0u;
            }
        }
    } else {
        WorkerResourceNameHandle temp_handle{};
        if (hooks.construct_name_override != nullptr) {
            hooks.construct_name_override(&temp_handle, hooks.default_name, hooks.user_data);
        } else {
            (void)construct_resource_name_handle(
                temp_handle, hooks.default_name, hooks.name_handle_hooks);
        }
        new_parent = new (std::nothrow) WorkerViewParent{};
        if (new_parent != nullptr) {
            new_parent->base.vbtable = kDefaultWorkerViewParentVbtable;
            new_parent->owner.release = default_delete_view_parent;
            new_parent->owner.references = 0u;
        }
    }

    WorkerVb0Object* const parent_obj =
        new_parent != nullptr ? &new_parent->base : nullptr;
    assign_vb0_slot(binding.resource, parent_obj, hooks.release_hooks.release_hooks);

    if (binding.resource == nullptr) {
        return;
    }

    WorkerVb0Object* new_view = nullptr;
    if (hooks.allocate_view != nullptr || hooks.construct_view_override != nullptr) {
        void* const raw_view =
            hooks.allocate_view != nullptr
                ? hooks.allocate_view(0xfcu, hooks.user_data)
                : ::operator new(sizeof(DefaultWorkerViewNode), std::nothrow);
        if (raw_view != nullptr) {
            if (hooks.construct_view_override != nullptr) {
                new_view = hooks.construct_view_override(raw_view, 1, hooks.user_data);
            } else {
                auto* const node = ::new (raw_view) DefaultWorkerViewNode{};
                node->base.vbtable = kDefaultWorkerViewNodeVbtable;
                node->owner.release = default_delete_view_node;
                node->owner.references = 0u;
                (void)construct_worker_view(node->view, 1, hooks.view_construct_hooks);
                new_view = &node->base;
            }
        }
    } else {
        auto* const node = new (std::nothrow) DefaultWorkerViewNode{};
        if (node != nullptr) {
            node->base.vbtable = kDefaultWorkerViewNodeVbtable;
            node->owner.release = default_delete_view_node;
            node->owner.references = 0u;
            (void)construct_worker_view(node->view, 1, hooks.view_construct_hooks);
            new_view = &node->base;
        }
    }

    auto* const active_parent = reinterpret_cast<WorkerViewParent*>(binding.resource);
    assign_vb0_slot(active_parent->view, new_view, hooks.release_hooks.release_hooks);

    active_parent->mode_180 = 4u;
    active_parent->flag_1c4 = flag;

    for (std::size_t i = 0u; i < 4u; ++i) {
        if (binding.slots[i] != nullptr && hooks.attach_slot != nullptr) {
            hooks.attach_slot(binding.resource, binding.slots[i], hooks.user_data);
        }
    }
}

// Original VA 0x43F310, RVA 0x3F310, Decomp/native/application_worker_construct.S.
ApplicationWorkerObject* construct_application_worker_object(
    ApplicationWorkerObject& object,
    const char* name,
    const ApplicationWorkerConstructHooks& hooks) {
    object.field_00 = 0u;

    std::size_t constructed_slots = 0u;
    try {
        for (; constructed_slots < 4u; ++constructed_slots) {
            if (hooks.construct_slot != nullptr) {
                hooks.construct_slot(&object.slots[constructed_slots], hooks.user_data);
            }
        }
    } catch (...) {
        if (hooks.destroy_slot != nullptr) {
            while (constructed_slots > 0u) {
                --constructed_slots;
                hooks.destroy_slot(&object.slots[constructed_slots], hooks.user_data);
            }
        }
        throw;
    }

    for (std::uint32_t& word : object.fields_54_6c) {
        word = 0u;
    }
    (void)construct_worker_empty_string(&object.name_70);
    (void)construct_worker_empty_string(&object.text_88);
    (void)construct_worker_empty_string(&object.text_a0);

    (void)construct_worker_embedded(object.embedded, hooks.embedded_hooks);

    object.vtable_128 = kApplicationWorkerSubVtable;
    object.field_12c = 0u;
    object.field_130 = 0u;
    object.field_134 = 0u;
    object.field_138 = 0u;
    object.field_13a = 0u;

    if (name != nullptr) {
        const std::uint32_t length =
            (name[0] == '\0') ? 0u : static_cast<std::uint32_t>(std::strlen(name));
        if (hooks.assign_name != nullptr) {
            hooks.assign_name(&object.name_70, name, length, hooks.user_data);
        } else if (length < sizeof(object.name_70.buffer)) {
            if (length > 0u) {
                std::memcpy(object.name_70.buffer, name, length);
            }
            object.name_70.buffer[length] = 0u;
            object.name_70.length = length;
            object.name_70.capacity = 15u;
        }
        if (hooks.prepare_name != nullptr) {
            hooks.prepare_name(&object.name_70, hooks.user_data);
        }
        if (hooks.initialize_resource != nullptr) {
            hooks.initialize_resource(&object, &object.name_70, hooks.user_data);
        }
    }

    if (hooks.initialize_resources != nullptr) {
        hooks.initialize_resources(&object, hooks.user_data);
    }

    return &object;
}

// Original VA 0x5280B0, RVA 0x1270B0, Decomp/native/application_worker_initialize_singleton.S.
ApplicationWorkerObject* initialize_application_worker_singleton(
    const char* name,
    const ApplicationWorkerSingletonHooks& hooks) {
    if (hooks.singleton_slot == nullptr) {
        return nullptr;
    }
    if (*hooks.singleton_slot != nullptr) {
        return *hooks.singleton_slot;
    }

    void* const raw = hooks.allocate != nullptr
                          ? hooks.allocate(sizeof(ApplicationWorkerObject), hooks.user_data)
                          : ::operator new(sizeof(ApplicationWorkerObject), std::nothrow);
    ApplicationWorkerObject* constructed = nullptr;
    if (raw != nullptr) {
        if (hooks.construct_override != nullptr) {
            constructed = hooks.construct_override(raw, name, hooks.user_data);
        } else {
            auto* const object = ::new (raw) ApplicationWorkerObject{};
            constructed = construct_application_worker_object(*object, name, hooks.construct_hooks);
        }
    }
    *hooks.singleton_slot = constructed;
    return constructed;
}

// Original VA 0x491F50, RVA 0x91F50, Decomp/native/application_worker_stop.S.
void stop_application_worker(WorkerQueueContext& ctx,
                             const ApplicationWorkerStopHooks& hooks) {
    const std::uint32_t event_handle = ctx.event_c0;
    ctx.stop_requested = 1u;
    if (hooks.set_event != nullptr) {
        (void)hooks.set_event(event_handle, hooks.user_data);
    }
    if (hooks.wait_for_single_object != nullptr) {
        (void)hooks.wait_for_single_object(ctx.thread_handle, kWaitInfinite, hooks.user_data);
    }
    if (hooks.stop_cleanup_override != nullptr) {
        hooks.stop_cleanup_override(&ctx, hooks.user_data);
    } else {
        stop_cleanup(ctx, hooks.stop_cleanup_hooks);
    }
    if (hooks.on_stopped != nullptr) {
        hooks.on_stopped(&ctx, hooks.user_data);
    }
    std::uint32_t payload[10]{};
    payload[0] = kWorkerStopRequestCode;
    if (hooks.notify_request_override != nullptr) {
        (void)hooks.notify_request_override(hooks.thread_state, payload, hooks.user_data);
    } else if (hooks.thread_state != nullptr) {
        (void)worker_request(*hooks.thread_state, payload, hooks.request_hooks);
    }
}

namespace {

constexpr std::uint32_t kWorkerThreadEntryAddress = 0x0048dc50u;

} // namespace

// Original VA 0x507f60..0x507fa2, RVA 0x107f60, Decomp/native/narrow_record40_range_destroy.S.
void destroy_worker_queue_record40_range(WorkerQueuedRecord40* first,
                                         WorkerQueuedRecord40* last,
                                         const WorkerRecord40DestroyHooks& hooks) {
    if (first == last) {
        return;
    }
    for (WorkerQueuedRecord40* it = first; it != last; ++it) {
        if (it->text.capacity >= 16u) {
            void* heap_ptr = nullptr;
            std::memcpy(&heap_ptr, it->text.buffer, sizeof(heap_ptr));
            if (hooks.deallocate_text != nullptr) {
                hooks.deallocate_text(heap_ptr, hooks.user_data);
            } else {
                ::operator delete(heap_ptr);
            }
        }
        it->text.capacity = 15u;
        it->text.length = 0u;
        it->text.buffer[0] = 0u;
    }
}

namespace {

bool default_reallocate_request_u32_vector(RequestU32Vector& vec, std::uint32_t capacity) {
    std::uint32_t* new_storage = nullptr;
    if (capacity != 0u) {
        if (capacity > 0x3fffffffu) {
            return false;
        }
        new_storage = static_cast<std::uint32_t*>(
            ::operator new(static_cast<std::size_t>(capacity) * sizeof(std::uint32_t),
                           std::nothrow));
        if (new_storage == nullptr) {
            return false;
        }
    }
    const std::size_t count =
        (vec.begin != nullptr && vec.end != nullptr)
            ? static_cast<std::size_t>(vec.end - vec.begin)
            : 0u;
    if (count != 0u && new_storage != nullptr) {
        std::memcpy(new_storage, vec.begin, count * sizeof(std::uint32_t));
    }
    if (vec.begin != nullptr) {
        ::operator delete(vec.begin);
    }
    vec.begin = new_storage;
    vec.end = new_storage != nullptr ? new_storage + count : nullptr;
    vec.capacity_end = new_storage != nullptr ? new_storage + capacity : nullptr;
    return true;
}

bool default_reallocate_request_texture_entries(RequestTextureEntryVector& vec,
                                                std::uint32_t capacity) {
    RequestTextureEntry* new_storage = nullptr;
    if (capacity != 0u) {
        if (capacity > kRequestTextureEntryMaxCapacity) {
            return false;
        }
        new_storage = new (std::nothrow) RequestTextureEntry[capacity]{};
        if (new_storage == nullptr) {
            return false;
        }
    }
    const std::size_t count =
        (vec.begin != nullptr && vec.end != nullptr)
            ? static_cast<std::size_t>(vec.end - vec.begin)
            : 0u;
    for (std::size_t i = 0u; i < count && new_storage != nullptr; ++i) {
        new_storage[i] = vec.begin[i];
    }
    delete[] vec.begin;
    vec.begin = new_storage;
    vec.end = new_storage != nullptr ? new_storage + count : nullptr;
    vec.capacity_end = new_storage != nullptr ? new_storage + capacity : nullptr;
    return true;
}

bool default_reallocate_request_record40_vector(WorkerRecord40Vector& vec,
                                                std::uint32_t capacity) {
    return reallocate_worker_record40_vector(vec, capacity);
}

std::uint8_t* default_copy_record68_range(const std::uint8_t* first,
                                          const std::uint8_t* last,
                                          std::uint8_t* destination) {
    const std::uint8_t* src = first;
    std::uint8_t* dst = destination;
    while (src != last) {
        if (dst != nullptr) {
            std::memcpy(dst, src, sizeof(RequestRecord68));
        }
        src += sizeof(RequestRecord68);
        dst = reinterpret_cast<std::uint8_t*>(
            reinterpret_cast<std::uintptr_t>(dst) + sizeof(RequestRecord68));
    }
    return dst;
}

} // namespace

// Original VA 0x492860, RVA 0x92860, Decomp/native/worker_frame_step.S.
std::uint32_t worker_frame_step(WorkerQueueContext& ctx,
                                const WorkerFrameStepHooks& hooks) {
    if (ctx.active != 0u) {
        return 1u;
    }

    auto sample_counter_ms = [&hooks]() -> std::uint32_t {
        std::int64_t counter = 0;
        if (hooks.query_performance_counter != nullptr) {
            hooks.query_performance_counter(&counter, hooks.user_data);
        }
        const double scaled = static_cast<double>(counter) / hooks.frequency;
        return static_cast<std::uint32_t>(static_cast<std::int64_t>(scaled));
    };

    const std::uint32_t t0 = sample_counter_ms();

    std::uint32_t collected = 0u;
    if (hooks.collect_override != nullptr) {
        collected = hooks.collect_override(&ctx, hooks.user_data);
    } else if (hooks.thread_state != nullptr) {
        collected = collect_slot(ctx, *hooks.thread_state, hooks.collect_hooks);
    }
    if (collected == 0u) {
        collected = 1u;
    }
    ctx.frame_result_24 = collected;

    const std::uint32_t t1 = sample_counter_ms();

    if (hooks.update_worker != nullptr) {
        hooks.update_worker(&ctx, 0u, hooks.user_data);
    }

    const std::uint32_t t2 = sample_counter_ms();

    const std::uint32_t delta_ms =
        static_cast<std::uint32_t>(t2 - ctx.last_counter_ms_98 - t1 + t0);
    ctx.last_counter_ms_98 = t2;
    const double delta_double = static_cast<double>(delta_ms);
    ctx.frame_delta_seconds_9c = static_cast<float>(delta_double) / kWorkerFrameStepDivisorMs;

    if (hooks.flush_override != nullptr) {
        hooks.flush_override(&ctx, 0u, hooks.user_data);
    } else if (hooks.thread_state != nullptr && hooks.clock != nullptr) {
        flush_slot(ctx, *hooks.thread_state, *hooks.clock, 0u, hooks.flush_hooks);
    }

    ctx.frame_state_90 = kWorkerFrameStepDoneState;
    if (hooks.global_flag != nullptr) {
        *hooks.global_flag = static_cast<std::uint8_t>((ctx.flags_0c >> 3u) & 1u);
    }
    return ctx.frame_result_24;
}

// Original VA 0x528930, RVA 0x127930, Decomp/native/worker_queue.S.
void process_worker_queue(std::uint32_t bucket_index,
                          const WorkerQueueProcessHooks& hooks) {
    if (bucket_index == 0u && hooks.check_skip_index0 != nullptr) {
        if (hooks.check_skip_index0(hooks.context, hooks.user_data) != 0u) {
            return;
        }
    }

    if (hooks.buckets_slot == nullptr) {
        return;
    }

    WorkerQueueBucket* buckets = *hooks.buckets_slot;
    if (buckets == nullptr) {
        buckets = hooks.allocate_buckets != nullptr
                      ? hooks.allocate_buckets(hooks.user_data)
                      : new (std::nothrow) WorkerQueueBucket[3]{};
        *hooks.buckets_slot = buckets;
        if (buckets == nullptr) {
            return;
        }
    }

    WorkerQueueBucket& bucket = buckets[bucket_index];
    const std::uint8_t enabled = hooks.global_flag != nullptr ? *hooks.global_flag : 0u;
    bucket.enabled = enabled;

    if (enabled == 0u) {
        bucket.counter_04 = 0u;
        bucket.counter_08 = 0u;
        if (hooks.destroy_entry_range != nullptr) {
            hooks.destroy_entry_range(bucket.begin, bucket.end, hooks.user_data);
        } else {
            destroy_worker_queue_record40_range(
                bucket.begin, bucket.end, {hooks.deallocate_text, hooks.user_data});
        }
        bucket.end = bucket.begin;
    }

    if (bucket.enabled == 0u) {
        return;
    }

    std::size_t index = 0u;
    while (bucket.begin != nullptr && bucket.end != nullptr &&
           index < static_cast<std::size_t>(bucket.end - bucket.begin)) {
        WorkerQueuedRecord40& entry = bucket.begin[index];
        const char* const text = narrow_text_c_str(entry.text);
        if (hooks.dispatch_override != nullptr) {
            hooks.dispatch_override(hooks.context, entry.first_20, text, entry.second_1c,
                                    bucket_index, hooks.user_data);
        } else if (hooks.context != nullptr) {
            dispatch_queue_record(*hooks.context, entry.first_20, text, entry.second_1c,
                                  bucket_index, hooks.dispatch_hooks);
        }
        ++index;
    }

    bucket.counter_04 = 0u;
    bucket.counter_08 = 0u;
    destroy_worker_queue_record40_range(
        bucket.begin, bucket.end, {hooks.deallocate_text, hooks.user_data});
    bucket.end = bucket.begin;
}

// Original VA 0x5a1850, RVA 0x1a0850, Decomp/native/worker_thread_create_b.S.
SecondaryWorkerThread* create_secondary_worker_thread(
    SecondaryWorkerThread& worker,
    const SecondaryWorkerThreadHooks& hooks) {
    worker.thread_id = 0u;
    worker.priority = 0u;
    worker.thread_handle = 0u;
    worker.vtable_address = kSecondaryWorkerThreadVtable;

    if (hooks.initialize_critical_section_and_spin_count != nullptr) {
        (void)hooks.initialize_critical_section_and_spin_count(
            worker.critical_section, kSecondaryWorkerSpinCount, hooks.user_data);
    }

    worker.field_30 = 0xffffffffu;
    worker.field_34 = 0xffffffffu;
    worker.field_38 = 0u;
    worker.field_3c = 0u;
    worker.field_40 = 0u;
    worker.field_44 = 0u;
    worker.field_1048 = 0u;
    worker.flag_104c = 0u;
    worker.flag_104d = 0u;

    worker.event_28 = hooks.create_event != nullptr
                          ? hooks.create_event(nullptr, 0, 0, nullptr, hooks.user_data)
                          : 0u;
    worker.event_2c = hooks.create_event != nullptr
                          ? hooks.create_event(nullptr, 0, 0, nullptr, hooks.user_data)
                          : 0u;

    const std::uint32_t handle =
        hooks.begin_thread != nullptr
            ? hooks.begin_thread(nullptr, 0u, kWorkerThreadEntryAddress, &worker, 0u,
                                 &worker.thread_id, hooks.user_data)
            : kInvalidThreadHandle;
    worker.thread_handle = handle;

    if (handle != kInvalidThreadHandle && hooks.set_thread_priority != nullptr) {
        int win32_priority = 0;
        switch (worker.priority) {
        case 0u:
            win32_priority = -1;
            break;
        case 1u:
            win32_priority = 0;
            break;
        case 2u:
            win32_priority = 1;
            break;
        default:
            win32_priority = 0;
            break;
        }
        (void)hooks.set_thread_priority(handle, win32_priority, hooks.user_data);
    }

    return &worker;
}

// Original VA 0x44f5b0, RVA 0x4f5b0, Decomp/native/worker_wide_service_action.S.
void show_worker_wide_service_error(const WorkerWideText& message,
                                    const WorkerWideServiceErrorHooks& hooks) {
    void* const service =
        hooks.get_service != nullptr ? hooks.get_service(hooks.user_data) : nullptr;
    const char16_t* const raw_title =
        hooks.get_service_title != nullptr
            ? hooks.get_service_title(service, 1u, hooks.user_data)
            : u"";

    WorkerWideText title_str{};
    if (hooks.construct_wide_string != nullptr) {
        hooks.construct_wide_string(&title_str, raw_title, hooks.user_data);
    } else if (raw_title != nullptr) {
        std::size_t len = 0u;
        while (raw_title[len] != u'\0') {
            ++len;
        }
        if (len < 8u) {
            for (std::size_t i = 0u; i <= len; ++i) {
                title_str.inline_buf[i] = raw_title[i];
            }
            title_str.length = static_cast<std::uint32_t>(len);
            title_str.capacity = 7u;
        } else {
            title_str.heap_buf = new char16_t[len + 1u];
            for (std::size_t i = 0u; i <= len; ++i) {
                title_str.heap_buf[i] = raw_title[i];
            }
            title_str.length = static_cast<std::uint32_t>(len);
            title_str.capacity = static_cast<std::uint32_t>(len);
        }
    }

    const char16_t* const title_ptr =
        title_str.capacity >= 8u ? title_str.heap_buf : title_str.inline_buf;
    const char16_t* const message_ptr =
        message.capacity >= 8u ? message.heap_buf : message.inline_buf;

    if (hooks.message_box_w != nullptr) {
        (void)hooks.message_box_w(nullptr, message_ptr, title_ptr, kMessageBoxIconError,
                                  hooks.user_data);
    }

    if (title_str.capacity >= 8u) {
        if (hooks.deallocate_wide != nullptr) {
            hooks.deallocate_wide(title_str.heap_buf, hooks.user_data);
        } else {
            delete[] title_str.heap_buf;
        }
    }
}

// Original VA 0x4295d0, RVA 0x295d0, Decomp/native/record12_vector_append.S.
bool append_opaque_record12(OpaqueRecord12Vector& vector,
                            const OpaqueRecord12* value,
                            const OpaqueRecord12VectorHooks& hooks) {
    const std::uintptr_t val_addr = reinterpret_cast<std::uintptr_t>(value);
    const std::uintptr_t begin_addr = reinterpret_cast<std::uintptr_t>(vector.begin);
    const std::uintptr_t end_addr = reinterpret_cast<std::uintptr_t>(vector.end);

    const bool aliased = (val_addr < end_addr && begin_addr <= val_addr);
    const std::ptrdiff_t index =
        aliased ? (static_cast<std::ptrdiff_t>(val_addr - begin_addr) / 12) : 0;

    if (vector.end == vector.capacity_end) {
        if (!ensure_opaque_record12_vector_spare(vector, vector.end, hooks)) {
            return false;
        }
    }

    const std::uint8_t* const src =
        aliased ? (vector.begin + index * 12) : reinterpret_cast<const std::uint8_t*>(value);
    if (vector.end != nullptr && src != nullptr) {
        std::memcpy(vector.end, src, 8u);
        std::memcpy(vector.end + 8, src + 8, 4u);
    }
    vector.end = reinterpret_cast<std::uint8_t*>(
        reinterpret_cast<std::uintptr_t>(vector.end) + 12u);
    return true;
}

// Original VA 0x509dc0, RVA 0x109dc0, Decomp/native/record68_reallocate.S.
bool reallocate_request_record68_vector(RequestRecord68Vector& vector,
                                        std::uint32_t capacity,
                                        const RequestRecord68VectorHooks& hooks) {
    std::uint8_t* new_storage = nullptr;
    if (capacity != 0u) {
        if (capacity > kRequestRecord68MaxCapacity) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        const std::uint32_t bytes = capacity * static_cast<std::uint32_t>(sizeof(RequestRecord68));
        void* const raw = hooks.allocate != nullptr
                              ? hooks.allocate(bytes, hooks.user_data)
                              : ::operator new(bytes, std::nothrow);
        if (raw == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
        new_storage = static_cast<std::uint8_t*>(raw);
    }

    if (hooks.copy_range != nullptr) {
        (void)hooks.copy_range(vector.begin, vector.end, new_storage, hooks.user_data);
    } else {
        (void)default_copy_record68_range(vector.begin, vector.end, new_storage);
    }

    const std::ptrdiff_t count =
        (vector.end - vector.begin) / static_cast<std::ptrdiff_t>(sizeof(RequestRecord68));
    if (vector.begin != nullptr) {
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(vector.begin, hooks.user_data);
        } else {
            ::operator delete(vector.begin);
        }
    }

    vector.begin = new_storage;
    vector.capacity_end =
        new_storage != nullptr
            ? new_storage + static_cast<std::size_t>(capacity) * sizeof(RequestRecord68)
            : nullptr;
    vector.end =
        new_storage != nullptr
            ? new_storage + count * static_cast<std::ptrdiff_t>(sizeof(RequestRecord68))
            : nullptr;
    return true;
}

// Original VA 0x509be0, RVA 0x109be0, Decomp/native/request_buffers_ensure_capacity.S.
bool ensure_request_buffers_capacity(RequestBufferSet& buffers,
                                     const RequestBufferEnsureHooks& hooks) {
    const std::size_t cap68 =
        (buffers.records68_0c.begin != nullptr && buffers.records68_0c.capacity_end != nullptr)
            ? static_cast<std::size_t>(buffers.records68_0c.capacity_end -
                                       buffers.records68_0c.begin) /
                  sizeof(RequestRecord68)
            : 0u;
    if (cap68 < kRequestBufferMinRecord68) {
        const bool ok =
            hooks.reallocate_record68_override != nullptr
                ? hooks.reallocate_record68_override(&buffers.records68_0c,
                                                     kRequestBufferMinRecord68,
                                                     hooks.user_data)
                : reallocate_request_record68_vector(buffers.records68_0c,
                                                     kRequestBufferMinRecord68,
                                                     hooks.record68_hooks);
        if (!ok) {
            return false;
        }
    }

    const std::size_t cap_secondary =
        (buffers.secondary_u32_18.begin != nullptr &&
         buffers.secondary_u32_18.capacity_end != nullptr)
            ? static_cast<std::size_t>(buffers.secondary_u32_18.capacity_end -
                                       buffers.secondary_u32_18.begin)
            : 0u;
    if (cap_secondary < kRequestBufferMinSecondaryU32) {
        const bool ok =
            hooks.reallocate_u32 != nullptr
                ? hooks.reallocate_u32(&buffers.secondary_u32_18,
                                       kRequestBufferMinSecondaryU32,
                                       hooks.user_data)
                : default_reallocate_request_u32_vector(buffers.secondary_u32_18,
                                                        kRequestBufferMinSecondaryU32);
        if (!ok) {
            return false;
        }
    }

    const std::size_t cap_primary =
        (buffers.primary_u32_00.begin != nullptr &&
         buffers.primary_u32_00.capacity_end != nullptr)
            ? static_cast<std::size_t>(buffers.primary_u32_00.capacity_end -
                                       buffers.primary_u32_00.begin)
            : 0u;
    if (cap_primary < kRequestBufferMinPrimaryU32) {
        const bool ok =
            hooks.reallocate_u32 != nullptr
                ? hooks.reallocate_u32(&buffers.primary_u32_00,
                                       kRequestBufferMinPrimaryU32,
                                       hooks.user_data)
                : default_reallocate_request_u32_vector(buffers.primary_u32_00,
                                                        kRequestBufferMinPrimaryU32);
        if (!ok) {
            return false;
        }
    }

    return true;
}

// Original VA 0x528d10, RVA 0x127d10, Decomp/native/request_resource_prepare.S.
bool prepare_request_resources(RequestResourcePool& pool,
                               std::int32_t count,
                               const RequestResourcePrepareHooks& hooks) {
    if (count <= 0) {
        return true;
    }

    const std::uint32_t ucount = static_cast<std::uint32_t>(count);

    const std::size_t entries_cap =
        (pool.entries_0c.begin != nullptr && pool.entries_0c.capacity_end != nullptr)
            ? static_cast<std::size_t>(pool.entries_0c.capacity_end - pool.entries_0c.begin)
            : 0u;
    if (entries_cap < ucount) {
        if (ucount > kRequestTextureEntryMaxCapacity) {
            if (hooks.on_length_error != nullptr) {
                hooks.on_length_error("vector<T> too long", hooks.user_data);
            }
            return false;
        }
        const bool ok =
            hooks.reallocate_entries != nullptr
                ? hooks.reallocate_entries(&pool.entries_0c, ucount, hooks.user_data)
                : default_reallocate_request_texture_entries(pool.entries_0c, ucount);
        if (!ok) {
            return false;
        }
    }

    const std::size_t cap40_18 =
        (pool.records40_18.begin != nullptr && pool.records40_18.capacity_end != nullptr)
            ? static_cast<std::size_t>(pool.records40_18.capacity_end - pool.records40_18.begin) /
                  sizeof(WorkerRecord40)
            : 0u;
    if (cap40_18 < kRequestResourceMinRecords40Primary) {
        const bool ok =
            hooks.reallocate_records40_18 != nullptr
                ? hooks.reallocate_records40_18(&pool.records40_18,
                                                kRequestResourceMinRecords40Primary,
                                                hooks.user_data)
                : default_reallocate_request_record40_vector(pool.records40_18,
                                                             kRequestResourceMinRecords40Primary);
        if (!ok) {
            return false;
        }
    }

    const std::size_t cap_u32 =
        (pool.words_24.begin != nullptr && pool.words_24.capacity_end != nullptr)
            ? static_cast<std::size_t>(pool.words_24.capacity_end - pool.words_24.begin)
            : 0u;
    if (cap_u32 < kRequestResourceMinU32) {
        const bool ok =
            hooks.reallocate_u32 != nullptr
                ? hooks.reallocate_u32(&pool.words_24, kRequestResourceMinU32, hooks.user_data)
                : default_reallocate_request_u32_vector(pool.words_24, kRequestResourceMinU32);
        if (!ok) {
            return false;
        }
    }

    const std::size_t cap40_30 =
        (pool.records40_30.begin != nullptr && pool.records40_30.capacity_end != nullptr)
            ? static_cast<std::size_t>(pool.records40_30.capacity_end - pool.records40_30.begin) /
                  sizeof(WorkerRecord40)
            : 0u;
    if (cap40_30 < kRequestResourceMinRecords40Secondary) {
        const bool ok =
            hooks.reallocate_records40_30 != nullptr
                ? hooks.reallocate_records40_30(&pool.records40_30,
                                                kRequestResourceMinRecords40Secondary,
                                                hooks.user_data)
                : default_reallocate_request_record40_vector(pool.records40_30,
                                                             kRequestResourceMinRecords40Secondary);
        if (!ok) {
            return false;
        }
    }

    const float scaled = pool.texture_scale_40 * hooks.base_texture_size_a06800;
    pool.dirty_flag_44 = 0u;
    const std::uint32_t tex_size =
        hooks.convert_size != nullptr
            ? hooks.convert_size(scaled, hooks.user_data)
            : static_cast<std::uint32_t>(static_cast<std::int32_t>(scaled));

    for (std::int32_t remaining = count; remaining > 0; --remaining) {
        void* created = nullptr;
        const std::int32_t hr =
            hooks.create_texture != nullptr
                ? hooks.create_texture(hooks.device,
                                       tex_size,
                                       tex_size,
                                       1u,
                                       kRequestTextureUsageRenderTarget,
                                       kRequestTextureFormatA8R8G8B8,
                                       kRequestTexturePoolDefault,
                                       &created,
                                       nullptr,
                                       hooks.user_data)
                : -1;
        if (hr >= 0) {
            RequestTextureEntry entry{};
            entry.texture = created;
            entry.field_04 = 0u;
            entry.field_08 = 0u;
            entry.field_0c = 0u;
            entry.field_10 = 0xffffffffu;
            if (hooks.append_entry != nullptr) {
                hooks.append_entry(&pool.entries_0c, &entry, hooks.user_data);
            } else if (pool.entries_0c.end != nullptr &&
                       pool.entries_0c.end < pool.entries_0c.capacity_end) {
                *pool.entries_0c.end = entry;
                ++pool.entries_0c.end;
            }
        }
    }

    return true;
}

// Original VA 0x528f80, RVA 0x127f80, Decomp/native/resize_resources.S.
std::uint8_t resize_request_resources(RequestResourcePool& pool,
                                      float new_scale,
                                      std::uint8_t allow_fallback,
                                      const RequestResourceResizeHooks& hooks) {
    auto entry_count = [&pool]() -> std::size_t {
        if (pool.entries_0c.begin == nullptr || pool.entries_0c.end == nullptr) {
            return 0u;
        }
        return static_cast<std::size_t>(pool.entries_0c.end - pool.entries_0c.begin);
    };

    for (std::size_t i = 0u; i < entry_count(); ++i) {
        void* const tex = pool.entries_0c.begin[i].texture;
        if (tex != nullptr && hooks.release_texture != nullptr) {
            hooks.release_texture(tex, hooks.user_data);
        }
        pool.entries_0c.begin[i].texture = nullptr;
    }

    const float old_scale = pool.texture_scale_40;
    pool.texture_scale_40 = new_scale;
    const float scaled = new_scale * hooks.base_texture_size_a06800;
    const std::uint32_t tex_size =
        hooks.convert_size != nullptr
            ? hooks.convert_size(scaled, hooks.user_data)
            : static_cast<std::uint32_t>(static_cast<std::int32_t>(scaled));

    std::size_t i = 0u;
    while (i < entry_count()) {
        const std::int32_t hr =
            hooks.create_texture != nullptr
                ? hooks.create_texture(hooks.device,
                                       tex_size,
                                       tex_size,
                                       1u,
                                       kRequestTextureUsageRenderTarget,
                                       kRequestTextureFormatA8R8G8B8,
                                       kRequestTexturePoolDefault,
                                       &pool.entries_0c.begin[i].texture,
                                       nullptr,
                                       hooks.user_data)
                : -1;
        if (hr >= 0) {
            ++i;
        } else if (allow_fallback != 0u) {
            (void)resize_request_resources(pool, old_scale, 0u, hooks);
            return 0u;
        }
        // When allow_fallback == 0 and create_texture fails, original does not
        // advance `i` and retries the same slot.
    }

    return 1u;
}

// Original VA 0x4a1bc0, RVA 0xa1bc0, Decomp/native/request_cleanup.S.
std::uint8_t cleanup_request_aux_targets(RequestDispatchState& state,
                                         const RequestCleanupHooks& hooks) {
    if (state.aux_a_surface_440 != nullptr && hooks.release_com != nullptr) {
        hooks.release_com(state.aux_a_surface_440, hooks.user_data);
    }
    state.aux_a_surface_440 = nullptr;

    if (state.aux_a_texture_43c != nullptr && hooks.release_com != nullptr) {
        hooks.release_com(state.aux_a_texture_43c, hooks.user_data);
    }
    state.aux_a_texture_43c = nullptr;

    if (state.aux_b_surface_448 != nullptr && hooks.release_com != nullptr) {
        hooks.release_com(state.aux_b_surface_448, hooks.user_data);
    }
    state.aux_b_surface_448 = nullptr;

    if (state.aux_b_texture_444 != nullptr && hooks.release_com != nullptr) {
        hooks.release_com(state.aux_b_texture_444, hooks.user_data);
    }
    state.aux_b_texture_444 = nullptr;

    return 1u;
}

// Original VA 0x4a1900, RVA 0xa1900, Decomp/native/request_dispatch.S.
std::uint8_t dispatch_worker_request(RequestDispatchState& state,
                                     const WorkerRequestPayload& payload,
                                     const RequestDispatchHooks& hooks) {
    switch (payload.opcode) {
    case 0u: {
        if (hooks.init_subsystem_5367c0 != nullptr) {
            hooks.init_subsystem_5367c0(state.width_1b8,
                                        state.height_1bc,
                                        payload.arg_16,
                                        &state,
                                        payload.arg_17,
                                        payload.arg_18,
                                        payload.arg_19,
                                        payload.arg_1c,
                                        payload.arg_20,
                                        hooks.user_data);
        }
        if (hooks.init_subsystem_52f560 != nullptr) {
            hooks.init_subsystem_52f560(hooks.user_data);
        }
        if (hooks.prepare_resources_override != nullptr) {
            hooks.prepare_resources_override(hooks.resource_pool,
                                             payload.resource_count_0c,
                                             hooks.user_data);
        } else if (hooks.resource_pool != nullptr) {
            (void)prepare_request_resources(*hooks.resource_pool,
                                            payload.resource_count_0c,
                                            hooks.resource_prepare_hooks);
        }
        if (hooks.init_subsystem_540a00 != nullptr) {
            hooks.init_subsystem_540a00(payload.arg_10, hooks.user_data);
        }
        if (hooks.ensure_buffers_override != nullptr) {
            hooks.ensure_buffers_override(hooks.buffer_set, hooks.user_data);
        } else if (hooks.buffer_set != nullptr) {
            (void)ensure_request_buffers_capacity(*hooks.buffer_set, hooks.buffer_ensure_hooks);
        }

        state.flag_a5c = payload.flag_08;
        state.aux_a_enabled_a5e = payload.arg_19;
        state.aux_b_enabled_a5f = payload.arg_1a;
        state.flag_a60 = payload.arg_1b;
        if (state.aux_b_enabled_a5f != 0u) {
            state.aux_a_enabled_a5e = 1u;
        }
        state.counter_4cc = 0u;

        std::uint8_t result = 1u;
        if (state.aux_a_enabled_a5e != 0u) {
            result = hooks.create_aux_target_a != nullptr
                         ? hooks.create_aux_target_a(&state, hooks.user_data)
                         : 0u;
        }
        if (result != 0u && state.aux_b_enabled_a5f != 0u) {
            result = hooks.create_aux_target_b != nullptr
                         ? hooks.create_aux_target_b(&state, hooks.user_data)
                         : 0u;
        }
        if (state.effect_enabled_a74 != 0u) {
            if (hooks.create_effect_target != nullptr) {
                (void)hooks.create_effect_target(&state, hooks.user_data);
            }
            return 1u;
        }
        return result;
    }

    case 1u: {
        if (hooks.release_buffers_509c50 != nullptr) {
            hooks.release_buffers_509c50(hooks.buffer_set, hooks.user_data);
        }
        if (payload.case1_flag_06 != 0u && hooks.cleanup_subsystem_540bc0 != nullptr) {
            hooks.cleanup_subsystem_540bc0(hooks.user_data);
        }
        if (payload.case1_flag_05 != 0u && hooks.cleanup_subsystem_528e40 != nullptr) {
            hooks.cleanup_subsystem_528e40(hooks.resource_pool, hooks.user_data);
        }
        if (payload.case1_flag_04 != 0u && hooks.cleanup_subsystem_52f5b0 != nullptr) {
            hooks.cleanup_subsystem_52f5b0(hooks.user_data);
        }
        if (hooks.cleanup_subsystem_537530 != nullptr) {
            hooks.cleanup_subsystem_537530(hooks.user_data);
        }
        state.flag_a5c = 0u;
        state.aux_a_enabled_a5e = 0u;
        state.aux_b_enabled_a5f = 0u;
        if (hooks.cleanup_override != nullptr) {
            return hooks.cleanup_override(&state, hooks.user_data);
        }
        return cleanup_request_aux_targets(state, hooks.cleanup_hooks);
    }

    case 2u:
        return hooks.handle_case2 != nullptr
                   ? hooks.handle_case2(&state, &payload, hooks.user_data)
                   : 0u;

    case 3u:
        return hooks.handle_case3 != nullptr
                   ? hooks.handle_case3(&state, &payload, hooks.user_data)
                   : 0u;

    case 4u: {
        if (hooks.manager_setting_260 != nullptr) {
            *hooks.manager_setting_260 = payload.dword_04;
        }
        state.flag_a5d = payload.flag_08;
        const std::uint32_t requested = static_cast<std::uint32_t>(payload.resource_count_0c);
        const std::uint32_t clamped =
            requested > state.max_anisotropy_ec ? state.max_anisotropy_ec : requested;
        state.anisotropy_9a4 = clamped;
        const std::uint8_t filter = static_cast<std::uint8_t>(payload.arg_10 & 0xffu);
        state.sampler_filter_9a8 = filter;
        if (filter == 0u) {
            state.sampler_filter_9a8 = 1u;
            for (std::uint32_t stage = 0u; stage < kRequestDispatchSamplerStageCount; ++stage) {
                if (hooks.apply_sampler_state != nullptr) {
                    hooks.apply_sampler_state(&state, stage, clamped, 0u, hooks.user_data);
                }
            }
            state.sampler_filter_9a8 = 0u;
        }
        return 1u;
    }

    case 5u: {
        float selected = hooks.case5_scales.scale_default_a06558;
        switch (payload.dword_04) {
        case 0u:
            selected = hooks.case5_scales.scale_0_a064e0;
            break;
        case 1u:
            selected = hooks.case5_scales.scale_1_a06508;
            break;
        case 2u:
            selected = hooks.case5_scales.scale_default_a06558;
            break;
        case 3u:
            selected = hooks.case5_scales.scale_3_a06618;
            break;
        case 4u:
            selected = hooks.case5_scales.scale_4_a066f8;
            break;
        default:
            selected = hooks.case5_scales.scale_default_a06558;
            break;
        }
        if (hooks.resize_resources_override != nullptr) {
            return hooks.resize_resources_override(hooks.resource_pool, selected, 1u,
                                                   hooks.user_data);
        }
        if (hooks.resource_pool != nullptr) {
            return resize_request_resources(*hooks.resource_pool, selected, 1u,
                                            hooks.resource_resize_hooks);
        }
        return 0u;
    }

    case 6u:
        state.shutting_down_ba0 = 1u;
        return 1u;

    case 7u: {
        if (payload.target_04 != nullptr) {
            payload.target_04->byte_1e = payload.flag_08;
            payload.target_04->byte_1f = payload.byte_09;
            payload.target_04->byte_20 = payload.byte_0a;
        }
        return hooks.handle_case7 != nullptr
                   ? hooks.handle_case7(payload.target_04, hooks.user_data)
                   : 0u;
    }

    default:
        return 0u;
    }
}

// ---------------------------------------------------------------------------
// Remaining worker completion cluster (7 Decomp/native/*.S files -> 8 routines)
// ---------------------------------------------------------------------------

namespace {

// Exact MSVC 2013 3-way Dutch-flag partition over WorkerViewSortItem* (VA 0x42C400).
WorkerViewPartitionPair default_partition_views(WorkerViewSortItem** first,
                                                WorkerViewSortItem** last) {
    WorkerViewSortItem** mid = first + ((last - first) / 2);
    worker_view_pivot_order(first, mid, last - 1);

    WorkerViewSortItem** pfirst = mid;
    WorkerViewSortItem** plast = mid + 1;

    while (first < pfirst && (*(pfirst - 1))->priority == (*pfirst)->priority) {
        --pfirst;
    }
    while (plast < last && (*plast)->priority == (*pfirst)->priority) {
        ++plast;
    }

    WorkerViewSortItem** gfirst = plast;
    WorkerViewSortItem** glast = pfirst;

    for (;;) {
        for (; gfirst < last; ++gfirst) {
            const std::int32_t pivot = (*pfirst)->priority;
            const std::int32_t cur = (*gfirst)->priority;
            if (pivot < cur) {
                continue;
            }
            if (cur < pivot) {
                break;
            }
            if (plast != gfirst) {
                std::swap(*plast, *gfirst);
            }
            ++plast;
        }

        for (; first < glast; --glast) {
            const std::int32_t pivot = (*pfirst)->priority;
            const std::int32_t cur = (*(glast - 1))->priority;
            if (cur < pivot) {
                continue;
            }
            if (pivot < cur) {
                break;
            }
            --pfirst;
            if (pfirst != glast - 1) {
                std::swap(*pfirst, *(glast - 1));
            }
        }

        if (glast == first && gfirst == last) {
            return WorkerViewPartitionPair{pfirst, plast};
        }

        if (glast == first) {
            if (plast != gfirst) {
                std::swap(*pfirst, *plast);
            }
            ++plast;
            std::swap(*pfirst, *gfirst);
            ++pfirst;
            ++gfirst;
        } else if (gfirst == last) {
            --glast;
            --pfirst;
            if (glast != pfirst) {
                std::swap(*glast, *pfirst);
            }
            --plast;
            std::swap(*pfirst, *plast);
        } else {
            --glast;
            std::swap(*gfirst, *glast);
            ++gfirst;
        }
    }
}

void assign_inline_narrow_text(InlineNarrowText& dst,
                               const char* data,
                               std::uint32_t len,
                               const WorkerResourcePathInitHooks& hooks) {
    if (dst.capacity >= 16u) {
        void* heap_ptr = nullptr;
        std::memcpy(&heap_ptr, dst.buffer, sizeof(heap_ptr));
        if (hooks.deallocate_text != nullptr) {
            hooks.deallocate_text(heap_ptr, hooks.user_data);
        } else {
            ::operator delete(heap_ptr);
        }
        dst.capacity = 15u;
        dst.length = 0u;
        dst.buffer[0] = 0u;
    }

    if (len < 16u) {
        if (len > 0u) {
            std::memcpy(dst.buffer, data, len);
        }
        dst.buffer[len] = 0u;
        dst.length = len;
        dst.capacity = 15u;
    } else {
        const std::uint32_t alloc_cap = len | 15u;
        const std::size_t bytes = static_cast<std::size_t>(alloc_cap) + 1u;
        char* const mem =
            hooks.allocate_text != nullptr
                ? static_cast<char*>(hooks.allocate_text(bytes, hooks.user_data))
                : static_cast<char*>(::operator new(bytes, std::nothrow));
        if (mem != nullptr) {
            std::memcpy(mem, data, len);
            mem[len] = '\0';
            std::memcpy(dst.buffer, &mem, sizeof(mem));
            dst.length = len;
            dst.capacity = alloc_cap;
        } else {
            dst.length = 0u;
            dst.capacity = 15u;
            dst.buffer[0] = 0u;
        }
    }
}

void default_normalize_vec3(float vec[3]) {
    const float len_sq = vec[0] * vec[0] + vec[1] * vec[1] + vec[2] * vec[2];
    if (len_sq > 0.0f) {
        const float inv = 1.0f / std::sqrt(len_sq);
        vec[0] *= inv;
        vec[1] *= inv;
        vec[2] *= inv;
    }
}

Matrix3x4 identity_matrix3x4() {
    Matrix3x4 m{};
    m.values[0] = 1.0f;
    m.values[4] = 1.0f;
    m.values[8] = 1.0f;
    return m;
}

} // namespace

// Original VA 0x41DCB0, RVA 0x1DCB0, Decomp/native/worker_record12_copy_construct_range.S.
WorkerRecord12* copy_construct_worker_record12_range(
    const WorkerRecord12* first,
    const WorkerRecord12* last,
    WorkerRecord12* destination,
    const WorkerRecord12CopyConstructHooks& hooks) {
    WorkerRecord12* const initial_destination = destination;
    WorkerRecord12* built_end = destination;

    try {
        for (const WorkerRecord12* src = first; src != last; ++src) {
            if (built_end != nullptr) {
                built_end->opaque = src->opaque;
                const std::int32_t handle = src->handle;
                built_end->handle = handle;
                if (handle >= 0) {
                    WorkerResourceNamePool* pool = nullptr;
                    if (hooks.pool_slot != nullptr) {
                        pool = *hooks.pool_slot;
                        if (pool == nullptr) {
                            void* const raw =
                                hooks.allocate_pool != nullptr
                                    ? hooks.allocate_pool(0x58u, hooks.user_data)
                                    : ::operator new(sizeof(WorkerResourceNamePool), std::nothrow);
                            if (raw != nullptr) {
                                if (hooks.construct_pool != nullptr) {
                                    pool = hooks.construct_pool(
                                        raw, kWorkerRecord12PoolTableAddress, hooks.user_data);
                                } else {
                                    pool = ::new (raw) WorkerResourceNamePool{};
                                }
                            }
                            *hooks.pool_slot = pool;
                        }
                    } else if (hooks.get_pool != nullptr) {
                        pool = hooks.get_pool(hooks.user_data);
                    }
                    if (pool != nullptr) {
                        const std::int32_t dense = static_cast<std::int32_t>(
                            pool->index_map[static_cast<std::ptrdiff_t>(handle)]);
                        ++pool->records[static_cast<std::ptrdiff_t>(dense)].references;
                    }
                }
                built_end->object = src->object;
                if (src->object != nullptr) {
                    ++resolve_vb4_owner(src->object)->references;
                }
                ++built_end;
            }
        }
    } catch (...) {
        for (WorkerRecord12* it = initial_destination; it != built_end; ++it) {
            if (hooks.destroy_one != nullptr) {
                hooks.destroy_one(it, hooks.user_data);
            } else {
                destroy_worker_record12(*it, hooks.destroy_hooks);
            }
        }
        throw;
    }

    return built_end;
}

// Original VA 0x42C310, RVA 0x2C310, Decomp/native/worker_view_pointer_sort.S.
void worker_view_pointer_sort(WorkerViewSortItem** first,
                              WorkerViewSortItem** last,
                              std::int32_t ideal,
                              std::uintptr_t context,
                              const WorkerViewPointerSortHooks& hooks) {
    std::ptrdiff_t count = last - first;
    while (count > 32) {
        if (ideal <= 0) {
            if (count > 1) {
                if (hooks.heap_prepare != nullptr) {
                    hooks.heap_prepare(first, last, hooks.user_data);
                } else {
                    worker_view_heap_prepare(first, last);
                }
            }
            if (hooks.heap_finish != nullptr) {
                hooks.heap_finish(first, last, context, hooks.user_data);
            } else {
                worker_view_heap_finish(first, last, context);
            }
            return;
        }

        const WorkerViewPartitionPair mid =
            hooks.partition != nullptr
                ? hooks.partition(first, last, context, hooks.user_data)
                : default_partition_views(first, last);

        const std::int32_t half = ideal / 2;
        ideal = half + (half / 2);

        const std::ptrdiff_t left_count = mid.first - first;
        const std::ptrdiff_t right_count = last - mid.last;
        if (left_count < right_count) {
            worker_view_pointer_sort(first, mid.first, ideal, context, hooks);
            first = mid.last;
        } else {
            worker_view_pointer_sort(mid.last, last, ideal, context, hooks);
            last = mid.first;
        }
        count = last - first;
    }

    if (count > 1) {
        if (hooks.small_sort != nullptr) {
            hooks.small_sort(first, last, hooks.user_data);
        } else {
            worker_view_pointer_small_sort(first, last);
        }
    }
}

// Original VA 0x4571F0, RVA 0x571F0, Decomp/native/worker_view_resource_construct.S.
WorkerViewResource* construct_worker_view_resource(
    WorkerViewResource& resource,
    WorkerResourceNameHandle name_handle,
    std::int32_t priority_188,
    std::uint32_t initial_capacity,
    std::uint32_t arg_14c,
    std::uint32_t target_kind_158,
    int initialize_virtual_base,
    const WorkerViewResourceConstructHooks& hooks) {
    if (initialize_virtual_base != 0) {
        resource.vbtable_address_00 = kWorkerViewResourceVbtable;
        resource.virtual_base_vtable_1cc = kWorkerViewResourceBaseVtable;
        resource.virtual_base_refcount_1d0 = 0u;
    }
    resource.virtual_base_vtable_1cc = kWorkerViewResourceDerivedVtable;

    for (WorkerViewLightBlock& light : resource.lights) {
        light.direction[0] = 0.0f;
        light.direction[1] = -1.0f;
        light.direction[2] = 0.0f;
        for (float& c : light.color0) {
            c = 1.0f;
        }
        for (float& c : light.color1) {
            c = 1.0f;
        }
        for (float& c : light.color2) {
            c = 1.0f;
        }
    }

    for (WorkerViewFogBlock& fog : resource.fogs) {
        for (float& c : fog.color) {
            c = 1.0f;
        }
        fog.near_distance = 100.0f;
        fog.far_distance = 1000.0f;
        fog.range_param = 100.0f;
        fog.extra[0] = 0.0f;
        fog.extra[1] = 0.0f;
        fog.extra[2] = 0.0f;
        fog.enabled = 0u;
    }

    resource.field_14c = arg_14c;
    resource.field_150 = 0u;
    resource.field_154 = 0xcu;
    resource.target_kind_158 = target_kind_158;
    resource.name_handle_15c = name_handle.index;

    if (name_handle.index >= 0 && hooks.get_name_pool != nullptr) {
        WorkerResourceNamePool* const pool = hooks.get_name_pool(hooks.user_data);
        if (pool != nullptr) {
            const std::int32_t dense = static_cast<std::int32_t>(
                pool->index_map[static_cast<std::ptrdiff_t>(name_handle.index)]);
            ++pool->records[static_cast<std::ptrdiff_t>(dense)].references;
        }
    }

    resource.viewport_width_160 = 0.0f;
    resource.viewport_height_164 = 0.0f;
    resource.viewport_x_168 = 0.0f;
    resource.viewport_y_16c = 0.0f;
    resource.scale_x_170 = 1.0f;
    resource.scale_y_174 = 1.0f;
    resource.field_178 = 0u;
    resource.field_17c = 0u;
    resource.flags_180 = kWorkerViewResourceDefaultFlags;
    resource.field_184 = 0u;
    resource.priority_188 = priority_188;
    resource.rect_left_18c = 0;
    resource.rect_top_190 = 0;
    resource.rect_left_alt_19c = 0;
    resource.rect_top_alt_1a0 = 0;
    resource.view_1ac = nullptr;
    resource.children_1b0.begin = nullptr;
    resource.children_1b0.end = nullptr;
    resource.children_1b0.capacity_end = nullptr;
    resource.field_1bc = 0u;
    resource.field_1c0 = 0u;
    resource.flag_1c4 = 1u;
    resource.flag_1c5 = 0u;
    resource.flag_1c6 = 0u;

    const char* name_text = "";
    if (name_handle.index >= 0 && hooks.get_name_pool != nullptr) {
        WorkerResourceNamePool* const pool = hooks.get_name_pool(hooks.user_data);
        if (pool != nullptr && hooks.string_pool_base != nullptr) {
            const std::int32_t dense = static_cast<std::int32_t>(
                pool->index_map[static_cast<std::ptrdiff_t>(name_handle.index)]);
            const std::int32_t offset =
                pool->records[static_cast<std::ptrdiff_t>(dense)].pool_offset;
            name_text = reinterpret_cast<const char*>(hooks.string_pool_base + 4 + offset);
        }
    }

    InlineNarrowText label{};
    if (hooks.format_label != nullptr) {
        hooks.format_label(&label, "Viewport Camera (%s) %02d-%02d", name_text, target_kind_158,
                           arg_14c, hooks.user_data);
    } else {
        (void)construct_worker_empty_string(&label);
    }
    if (label.capacity >= 16u) {
        void* heap_ptr = nullptr;
        std::memcpy(&heap_ptr, label.buffer, sizeof(heap_ptr));
        if (hooks.deallocate_label != nullptr) {
            hooks.deallocate_label(heap_ptr, hooks.user_data);
        } else {
            ::operator delete(heap_ptr);
        }
    }

    if (name_handle.index >= 0 && hooks.get_name_pool != nullptr) {
        (void)hooks.get_name_pool(hooks.user_data);
    }

    if (hooks.view_list_slot != nullptr) {
        WorkerPointerVectorPair* list = *hooks.view_list_slot;
        if (list == nullptr) {
            void* const raw =
                hooks.allocate_view_list != nullptr
                    ? hooks.allocate_view_list(0x18u, hooks.user_data)
                    : ::operator new(sizeof(WorkerPointerVectorPair), std::nothrow);
            if (raw != nullptr) {
                auto* const created = ::new (raw) WorkerPointerVectorPair{};
                list = construct_worker_pair_vector(*created, hooks.view_list_hooks);
            }
            *hooks.view_list_slot = list;
        }
        if (list != nullptr) {
            void* self_ptr = &resource;
            const bool deferred = hooks.is_view_list_deferred != nullptr &&
                                  hooks.is_view_list_deferred(hooks.user_data) != 0u;
            if (deferred) {
                (void)append_worker_pointer_vector(list->second, &self_ptr, hooks.view_list_hooks);
            } else {
                (void)append_worker_pointer_vector(list->first, &self_ptr, hooks.view_list_hooks);
                if (hooks.sort_views_override != nullptr) {
                    hooks.sort_views_override(
                        &list->first, reinterpret_cast<std::uintptr_t>(&resource), hooks.user_data);
                } else if (list->first.begin != nullptr && list->first.end != nullptr) {
                    const std::size_t n =
                        static_cast<std::size_t>(list->first.end - list->first.begin);
                    if (n > 1u) {
                        std::vector<WorkerViewSortItem> items(n);
                        std::vector<WorkerViewSortItem*> ptrs(n);
                        for (std::size_t i = 0u; i < n; ++i) {
                            auto* const item_res =
                                static_cast<WorkerViewResource*>(list->first.begin[i]);
                            std::memcpy(items[i].opaque, &item_res, sizeof(item_res));
                            items[i].priority = item_res->priority_188;
                            ptrs[i] = &items[i];
                        }
                        worker_view_pointer_sort(
                            ptrs.data(), ptrs.data() + n, static_cast<std::int32_t>(n),
                            reinterpret_cast<std::uintptr_t>(&resource), hooks.sort_hooks);
                        for (std::size_t i = 0u; i < n; ++i) {
                            WorkerViewResource* ordered = nullptr;
                            std::memcpy(&ordered, ptrs[i]->opaque, sizeof(ordered));
                            list->first.begin[i] = ordered;
                        }
                    }
                }
            }
        }
    }

    if (resource.target_kind_158 == 3u) {
        resource.rect_right_194 = 1;
        resource.rect_right_alt_1a4 = 1;
        resource.rect_bottom_198 = 1;
        resource.rect_bottom_alt_1a8 = 1;
    } else {
        float width = 0.0f;
        float height = 0.0f;
        if (hooks.query_target_dimensions != nullptr) {
            hooks.query_target_dimensions(resource.target_kind_158, &width, &height,
                                          hooks.user_data);
        }
        const std::int32_t right = static_cast<std::int32_t>(width) - 1;
        const std::int32_t bottom = static_cast<std::int32_t>(height) - 1;
        resource.rect_right_194 = right;
        resource.rect_right_alt_1a4 = right;
        resource.rect_bottom_198 = bottom;
        resource.rect_bottom_alt_1a8 = bottom;
    }

    const float x = static_cast<float>(resource.rect_left_18c);
    const float y = static_cast<float>(resource.rect_top_190);
    resource.viewport_x_168 = x;
    resource.viewport_y_16c = y;
    resource.viewport_width_160 = static_cast<float>(resource.rect_right_194) - x + 1.0f;
    resource.viewport_height_164 = static_cast<float>(resource.rect_bottom_198) - y + 1.0f;

    const std::size_t current_cap =
        resource.children_1b0.begin != nullptr
            ? static_cast<std::size_t>(resource.children_1b0.capacity_end -
                                       resource.children_1b0.begin)
            : 0u;
    if (current_cap < static_cast<std::size_t>(initial_capacity)) {
        if (initial_capacity > 0x3fffffffu) {
            if (hooks.on_length_error != nullptr) {
                hooks.on_length_error("vector<T> too long", hooks.user_data);
            }
        } else {
            (void)reallocate_worker_view_pointer_vector(
                resource.children_1b0, initial_capacity, hooks.children_vector_hooks);
        }
    }

    // Destroy the by-value name_handle argument on exit (lines 565-593).
    if (name_handle.index >= 0 && hooks.get_name_pool != nullptr) {
        WorkerResourceNamePool* const pool = hooks.get_name_pool(hooks.user_data);
        if (pool != nullptr) {
            const std::int32_t dense = static_cast<std::int32_t>(
                pool->index_map[static_cast<std::ptrdiff_t>(name_handle.index)]);
            WorkerResourceNameRecord& rec = pool->records[static_cast<std::ptrdiff_t>(dense)];
            --rec.references;
            if (rec.references == 0u) {
                WorkerResourceNamePool* const rm_pool = hooks.get_name_pool(hooks.user_data);
                if (hooks.remove_name_handle != nullptr) {
                    hooks.remove_name_handle(rm_pool, name_handle.index, hooks.user_data);
                }
            }
        }
    }

    return &resource;
}

// Original VA 0x43FD90, RVA 0x3FD90, Decomp/native/worker_resource_initialize.S.
void initialize_worker_resource_paths(ApplicationWorkerObject& object,
                                      const InlineNarrowText& input_path,
                                      const WorkerResourcePathInitHooks& hooks) {
    const char* const raw_input = narrow_text_c_str(input_path);
    std::string remaining(raw_input != nullptr ? raw_input : "", input_path.length);
    std::string token;

    for (;;) {
        const std::size_t pos = remaining.find("/graphics/");
        if (pos == std::string::npos) {
            break;
        }
        const std::size_t start = pos + 10u;
        token = remaining.substr(start, remaining.size() - start);
        remaining.erase(0u, start);

        const std::size_t bdae_pos = token.find(".bdae");
        if (bdae_pos != std::string::npos) {
            token = token.substr(0u, bdae_pos);
        }

        const std::size_t anim_pos = token.find(".anim");
        if (anim_pos != std::string::npos) {
            token = token.substr(0u, anim_pos);
            assign_inline_narrow_text(
                object.text_a0, token.data(), static_cast<std::uint32_t>(token.size()), hooks);
        } else {
            assign_inline_narrow_text(
                object.text_88, token.data(), static_cast<std::uint32_t>(token.size()), hooks);
        }
    }

    if (object.text_88.length == 0u && object.text_a0.length > 0u) {
        const char* const src = narrow_text_c_str(object.text_a0);
        assign_inline_narrow_text(object.text_88, src, object.text_a0.length, hooks);
    } else if (object.text_a0.length == 0u && object.text_88.length != 0u) {
        const char* const src = narrow_text_c_str(object.text_88);
        assign_inline_narrow_text(object.text_a0, src, object.text_88.length, hooks);
    }
}

// Original VA 0x43F480, RVA 0x3F480, Decomp/native/worker_initialize_resources.S.
void initialize_worker_resources(ApplicationWorkerObject& object,
                                 const WorkerInitializeResourcesHooks& hooks) {
    static constexpr std::uint32_t kManagerCapacities[kWorkerInitializeManagerCount] = {
        0x400u, 0x200u, 0x200u, 0x20u, 0x20u, 0x20u, 0x140u, 0x400u, 0x28u, 0x200u};

    if (hooks.get_manager_quad != nullptr) {
        for (std::size_t i = 0u; i < kWorkerInitializeManagerCount; ++i) {
            WorkerQuadVectors* const quad = hooks.get_manager_quad(i, hooks.user_data);
            if (quad != nullptr) {
                if (hooks.reserve_quad_override != nullptr) {
                    (void)hooks.reserve_quad_override(quad, kManagerCapacities[i], hooks.user_data);
                } else {
                    (void)reserve_worker_quad_vectors(*quad, kManagerCapacities[i], hooks.quad_hooks);
                }
            }
        }
    }

    if (hooks.record12_vector_slot != nullptr) {
        WorkerRecord12Vector* vec = *hooks.record12_vector_slot;
        if (vec == nullptr) {
            void* const raw =
                hooks.allocate_record12_vector != nullptr
                    ? hooks.allocate_record12_vector(0x10u, hooks.user_data)
                    : ::operator new(sizeof(WorkerRecord12Vector), std::nothrow);
            if (raw != nullptr) {
                vec = ::new (raw) WorkerRecord12Vector{};
            }
            *hooks.record12_vector_slot = vec;
        }
        if (vec != nullptr) {
            const std::size_t cap =
                vec->begin != nullptr
                    ? static_cast<std::size_t>(vec->capacity_end - vec->begin)
                    : 0u;
            if (cap < 0x20u) {
                if (hooks.reallocate_record12_override != nullptr) {
                    (void)hooks.reallocate_record12_override(vec, 0x20u, hooks.user_data);
                } else {
                    (void)reallocate_worker_record12_vector(*vec, 0x20u, hooks.record12_hooks);
                }
            }
        }
    }

    if (hooks.set_clear_color != nullptr) {
        const float clear_color[4] = {0.1f, 0.2f, 0.3f, 1.0f};
        hooks.set_clear_color(clear_color, 0u, hooks.user_data);
    }

    if (hooks.update_parameter_override != nullptr) {
        hooks.update_parameter_override(hooks.worker_state, 0.0f, 0.3f, 1u, 0, 2, hooks.user_data);
    } else if (hooks.worker_state != nullptr) {
        update_worker_resource_parameter(*hooks.worker_state, 0.0f, 0.3f, 1u, 0, 2);
    }

    float light_dir[3] = {-0.5f, -0.7f, -0.8f};
    if (hooks.normalize_vec3 != nullptr) {
        hooks.normalize_vec3(light_dir, hooks.user_data);
    } else {
        default_normalize_vec3(light_dir);
    }

    WorkerViewResource* new_res = nullptr;
    void* const raw_res =
        hooks.allocate_view_resource != nullptr
            ? hooks.allocate_view_resource(0x1d4u, hooks.user_data)
            : ::operator new(sizeof(WorkerViewResource), std::nothrow);
    if (raw_res != nullptr) {
        WorkerResourceNameHandle mainview_handle{};
        (void)construct_resource_name_handle(mainview_handle, "mainview", hooks.name_handle_hooks);
        if (hooks.construct_view_resource_override != nullptr) {
            new_res = hooks.construct_view_resource_override(
                raw_res, mainview_handle, 0, 0x100u, 0u, 0u, 1, hooks.user_data);
        } else {
            auto* const res_obj = ::new (raw_res) WorkerViewResource{};
            new_res = construct_worker_view_resource(
                *res_obj, mainview_handle, 0, 0x100u, 0u, 0u, 1, hooks.view_resource_hooks);
        }
    }

    WorkerViewResource* active_res = new_res;
    if (hooks.view_resource_slot != nullptr) {
        WorkerViewResource* const old_res = *hooks.view_resource_slot;
        if (old_res != new_res) {
            if (old_res != nullptr) {
                --old_res->virtual_base_refcount_1d0;
                if (old_res->virtual_base_refcount_1d0 == 0u &&
                    hooks.release_view_resource != nullptr) {
                    hooks.release_view_resource(old_res, hooks.user_data);
                }
            }
            *hooks.view_resource_slot = new_res;
            if (new_res != nullptr) {
                ++new_res->virtual_base_refcount_1d0;
            }
        }
        active_res = *hooks.view_resource_slot;
    }

    WorkerView* new_view = nullptr;
    void* const raw_view =
        hooks.allocate_view != nullptr
            ? hooks.allocate_view(0xfcu, hooks.user_data)
            : ::operator new(sizeof(WorkerView), std::nothrow);
    if (raw_view != nullptr) {
        if (hooks.construct_view_override != nullptr) {
            new_view = hooks.construct_view_override(raw_view, 1, hooks.user_data);
        } else {
            auto* const view_obj = ::new (raw_view) WorkerView{};
            new_view = construct_worker_view(*view_obj, 1, hooks.view_construct_hooks);
        }
    }

    if (active_res != nullptr) {
        WorkerView* const old_view = active_res->view_1ac;
        if (old_view != new_view) {
            if (old_view != nullptr) {
                --old_view->virtual_count;
                if (old_view->virtual_count == 0u && hooks.release_view != nullptr) {
                    hooks.release_view(old_view, hooks.user_data);
                }
            }
            active_res->view_1ac = new_view;
            if (new_view != nullptr) {
                ++new_view->virtual_count;
            }
        }

        WorkerView* const active_view = active_res->view_1ac;
        if (active_view != nullptr) {
            active_view->parameter_d4 = 60.0f;
            active_view->sine_d8 =
                hooks.sine != nullptr ? hooks.sine(kWorkerViewHalfFovAngle, hooks.user_data)
                                      : std::sin(kWorkerViewHalfFovAngle);
            active_view->cosine_dc =
                hooks.cosine != nullptr ? hooks.cosine(kWorkerViewHalfFovAngle, hooks.user_data)
                                        : std::cos(kWorkerViewHalfFovAngle);
        }

        active_res->lights[0].direction[0] = light_dir[0];
        active_res->lights[0].direction[1] = light_dir[1];
        active_res->lights[0].direction[2] = light_dir[2];
        if (hooks.normalize_vec3 != nullptr) {
            hooks.normalize_vec3(active_res->lights[0].direction, hooks.user_data);
        } else {
            default_normalize_vec3(active_res->lights[0].direction);
        }

        active_res->lights[0].color0[0] = 0.3f;
        active_res->lights[0].color0[1] = 0.3f;
        active_res->lights[0].color0[2] = 0.3f;
        active_res->lights[0].color0[3] = 1.0f;
        active_res->lights[0].color1[0] = 0.6f;
        active_res->lights[0].color1[1] = 0.6f;
        active_res->lights[0].color1[2] = 0.7f;
        active_res->lights[0].color1[3] = 1.0f;
        active_res->lights[0].color2[0] = 1.0f;
        active_res->lights[0].color2[1] = 1.0f;
        active_res->lights[0].color2[2] = 1.0f;
        active_res->lights[0].color2[3] = 1.0f;

        if (active_view != nullptr) {
            active_view->far_value = 3000.0f;
        }
    }

    if (hooks.initialize_core != nullptr) {
        hooks.initialize_core(&object, hooks.user_data);
    }

    if (hooks.view_resource_slot != nullptr) {
        active_res = *hooks.view_resource_slot;
    }
    if (active_res != nullptr && active_res->view_1ac != nullptr) {
        object.embedded.transform = active_res->view_1ac->transforms[0];
    }
}

// Original VA 0x4987C0, RVA 0x987C0, Decomp/native/worker_frame_update.S.
void worker_frame_update(WorkerFrameUpdateContext& ctx,
                         std::uint8_t mode_flag,
                         const WorkerFrameUpdateHooks& hooks) {
    if (hooks.view_list_slot != nullptr) {
        WorkerPointerVectorPair* list = *hooks.view_list_slot;
        if (list == nullptr) {
            void* const raw =
                hooks.allocate_view_list != nullptr
                    ? hooks.allocate_view_list(0x18u, hooks.user_data)
                    : ::operator new(sizeof(WorkerPointerVectorPair), std::nothrow);
            if (raw != nullptr) {
                auto* const created = ::new (raw) WorkerPointerVectorPair{};
                list = construct_worker_pair_vector(*created, hooks.view_list_hooks);
            }
            *hooks.view_list_slot = list;
        }
        if (list != nullptr && list->first.begin != nullptr && list->first.end != nullptr) {
            for (void** it = list->first.begin; it != list->first.end; ++it) {
                auto* const view = static_cast<WorkerViewResource*>(*it);
                if (view == nullptr || view->flag_1c4 == 0u) {
                    continue;
                }
                const std::uint32_t flags = view->flags_180;
                if (mode_flag != 0u) {
                    if ((flags & 0x1000u) == 0u) {
                        continue;
                    }
                } else {
                    if ((flags & 0x1000u) != 0u) {
                        continue;
                    }
                }
                if ((flags & 0x60000000u) != 0u || view->field_1c0 != 0u) {
                    continue;
                }
                if (hooks.render_view != nullptr) {
                    hooks.render_view(&ctx, view, hooks.user_data);
                }
            }
        }
    }

    if (mode_flag == 0u && hooks.finalize_primary_pass != nullptr) {
        hooks.finalize_primary_pass(&ctx, hooks.user_data);
    }

    WorkerFrameSlot* const slot = ctx.active_slot_2ccc;
    if (slot != nullptr) {
        slot->field_70 = ctx.field_9c;
        slot->field_74 = ctx.field_1c;
        slot->field_78 = ctx.field_20;
        slot->field_7c = ctx.field_2cd4;
        slot->field_84 = ctx.field_0c;
        slot->field_80 = ctx.field_24;
        slot->text_buffer_94 = &ctx.text_buffers[ctx.active_text_index_2cd8];
        slot->field_88 = ctx.field_10;
        slot->field_8c = ctx.field_28;
        slot->mode_flag_90 = mode_flag;
        for (std::size_t i = 0u; i < 4u; ++i) {
            slot->quad_60[i] = ctx.quad_2928[i];
        }

        if (ctx.capture_pending_2e20 != 0u) {
            WorkerFrameRecord* matched = nullptr;
            if (slot->records_begin != nullptr && slot->records_end != nullptr) {
                const std::size_t count =
                    static_cast<std::size_t>(slot->records_end - slot->records_begin);
                for (std::size_t i = 0u; i < count; ++i) {
                    WorkerFrameRecord* const rec = slot->records_begin[i];
                    if (rec != nullptr && rec->flag_5dc == 0u &&
                        rec->id_5d4 == ctx.capture_target_id_2e58) {
                        matched = rec;
                        break;
                    }
                }
            }

            if (matched != nullptr) {
                const std::uint32_t limit =
                    std::min(hooks.graphics_width_1b8, hooks.graphics_height_1bc);
                ctx.capture_scale_2e18 = 1u;
                std::uint32_t dim = ctx.capture_size_2e54;
                if (dim > limit) {
                    std::uint32_t scale = 1u;
                    do {
                        dim >>= 1u;
                        scale += scale;
                    } while (dim > limit);
                    ctx.capture_scale_2e18 = scale;
                    ctx.capture_size_2e54 = dim;
                }
                const float fdim = static_cast<float>(static_cast<double>(ctx.capture_size_2e54));
                const float fdim_m1 = fdim - 1.0f;
                matched->field_78 = 0.0f;
                matched->field_7c = 0.0f;
                matched->field_80 = fdim_m1;
                matched->field_84 = fdim_m1;
                matched->field_88 = fdim;
                matched->field_8c = fdim;
                matched->matrix_a0 = ctx.capture_matrix_2e24;
                matched->matrix_d0 = ctx.capture_matrix_2e24;
                matched->field_100 = 90.0f;
                matched->field_104 = 90.0f;
                matched->field_108 = 1.0f;
            } else {
                ctx.capture_pending_2e20 = 0u;
            }
            ctx.capture_flags_2e1c &= 0xffffffb3u;
        }

        slot->byte_98 = ctx.byte_2d13;
        slot->byte_99 = ctx.byte_2d14;
        slot->byte_9a = ctx.byte_2d15;
        for (std::size_t i = 0u; i < sizeof(slot->capture_name_9b); ++i) {
            const char ch = ctx.capture_name_2d16[i];
            slot->capture_name_9b[i] = ch;
            if (ch == '\0') {
                break;
            }
        }
        slot->tail_19c = ctx.capture_scale_2e18;
        slot->tail_1a0 = ctx.capture_flags_2e1c;
        slot->flag_1a4 = ctx.capture_pending_2e20;
        slot->tail_1a8 = ctx.capture_target_id_2e58;
    }

    ctx.byte_2d13 = 0u;
    ctx.byte_2d14 = 0u;
    ctx.byte_2d15 = 0u;
    ctx.capture_name_2d16[0] = '\0';
    ctx.capture_scale_2e18 = 0u;
    ctx.capture_flags_2e1c = 0u;
    ctx.capture_pending_2e20 = 0u;
    ctx.capture_matrix_2e24 = identity_matrix3x4();
    ctx.capture_size_2e54 = 0u;
    ctx.capture_target_id_2e58 = 0u;
}

// Original VA 0x498C20, RVA 0x98C20, Decomp/native/worker_frame_update.S.
void worker_frame_reset_buffers(WorkerFrameUpdateContext& ctx,
                                const WorkerFrameResetBuffersHooks& hooks) {
    auto is_worker_thread = [&hooks]() -> bool {
        if (hooks.worker_thread_id == 0u || hooks.get_current_thread_id == nullptr) {
            return false;
        }
        return hooks.get_current_thread_id(hooks.user_data) == hooks.worker_thread_id;
    };

    const std::size_t bank = is_worker_thread() ? 1u : 0u;
    ctx.vectors_a[bank].end = ctx.vectors_a[bank].begin;
    ctx.vectors_b[bank].end = ctx.vectors_b[bank].begin;
    if (hooks.clear_vector_c_override != nullptr) {
        hooks.clear_vector_c_override(&ctx.vectors_c[bank], hooks.user_data);
    } else {
        clear_record_range(ctx.vectors_c[bank], hooks.release_hooks);
    }
    ctx.counter_90[bank] = 4u;

    if (is_worker_thread()) {
        ctx.field_2cc4 = 0u;
    } else {
        ctx.text_buffers[ctx.active_text_index_2cd8].used = 0u;
    }
}

// Original VA 0x5282E0, RVA 0x1272E0, Decomp/native/application_worker.S.
std::int32_t run_application_worker(ApplicationWorkerRuntime& runtime,
                                    const ApplicationWorkerRunHooks& hooks) {
    auto alloc_bytes = [&hooks](std::size_t bytes) -> void* {
        if (hooks.allocate != nullptr) {
            return hooks.allocate(bytes, hooks.user_data);
        }
        return ::operator new(bytes, std::nothrow);
    };

    if (hooks.get_current_thread_id != nullptr) {
        const std::uint32_t tid = hooks.get_current_thread_id(hooks.user_data);
        if (hooks.main_thread_id_slot != nullptr) {
            *hooks.main_thread_id_slot = tid;
        }
    }
    if (hooks.co_initialize_ex != nullptr) {
        hooks.co_initialize_ex(nullptr, 0u, hooks.user_data);
    }

    if (hooks.queue_context_slot != nullptr && *hooks.queue_context_slot == nullptr) {
        void* const mem = alloc_bytes(0x2e5cu);
        WorkerQueueContext* constructed = nullptr;
        if (mem != nullptr) {
            if (hooks.construct_queue_context != nullptr) {
                constructed = hooks.construct_queue_context(mem, hooks.user_data);
            } else {
                constructed = ::new (mem) WorkerQueueContext{};
            }
        }
        *hooks.queue_context_slot = constructed;
    }

    if (hooks.init_51b910 != nullptr) {
        hooks.init_51b910(hooks.user_data);
    }

    if (hooks.sound_manager_slot != nullptr && *hooks.sound_manager_slot == nullptr) {
        void* const mem = alloc_bytes(0x770u);
        *hooks.sound_manager_slot =
            (mem != nullptr && hooks.construct_sound_manager != nullptr)
                ? hooks.construct_sound_manager(mem, hooks.user_data)
                : mem;
    }

    if (hooks.construct_transient_48 != nullptr) {
        void* const mem = alloc_bytes(0x48u);
        if (mem != nullptr) {
            hooks.construct_transient_48(mem, hooks.user_data);
        }
    }

    if (hooks.init_56faa0 != nullptr) {
        hooks.init_56faa0(hooks.user_data);
    }

    if (hooks.secondary_service_slot != nullptr && *hooks.secondary_service_slot == nullptr) {
        void* const mem = alloc_bytes(0x1064u);
        ApplicationWorkerSecondaryService* svc = nullptr;
        if (mem != nullptr) {
            svc = ::new (mem) ApplicationWorkerSecondaryService{};
            if (hooks.construct_secondary_base != nullptr) {
                hooks.construct_secondary_base(svc, hooks.user_data);
            }
            svc->vtable_00 = kAppWorkerSecondaryServiceVtable;
            if (hooks.create_secondary_thread_override != nullptr) {
                (void)hooks.create_secondary_thread_override(&svc->thread, hooks.user_data);
            } else {
                (void)create_secondary_worker_thread(svc->thread, hooks.secondary_thread_hooks);
            }
        }
        *hooks.secondary_service_slot = svc;
    }

    if (hooks.obj_bfcd34_slot != nullptr) {
        void* const mem = alloc_bytes(4u);
        auto* const obj4 = static_cast<std::uint32_t*>(mem);
        if (obj4 != nullptr) {
            if (hooks.obj_c0d578_slot != nullptr) {
                *hooks.obj_c0d578_slot = obj4;
            }
            *obj4 = kAppWorkerObject4AVtable;
        }
        *hooks.obj_bfcd34_slot = obj4;
    }

    if (hooks.worker_global_record_slot != nullptr &&
        *hooks.worker_global_record_slot == nullptr) {
        void* const mem = alloc_bytes(0x86cu);
        *hooks.worker_global_record_slot =
            (mem != nullptr && hooks.construct_worker_global_record != nullptr)
                ? hooks.construct_worker_global_record(mem, hooks.user_data)
                : mem;
    }

    if (hooks.worker_state_slot != nullptr && *hooks.worker_state_slot == nullptr) {
        void* const mem = alloc_bytes(sizeof(WorkerState));
        WorkerState* st = nullptr;
        if (mem != nullptr) {
            if (hooks.construct_worker_state_override != nullptr) {
                st = hooks.construct_worker_state_override(mem, hooks.user_data);
            } else {
                auto* const placed = ::new (mem) WorkerState{};
                st = construct_worker_state(*placed);
            }
        }
        *hooks.worker_state_slot = st;
    }

    if (hooks.obj_bfbaa4_slot != nullptr && *hooks.obj_bfbaa4_slot == nullptr) {
        void* const mem = alloc_bytes(0x74u);
        *hooks.obj_bfbaa4_slot =
            (mem != nullptr && hooks.construct_obj_74 != nullptr)
                ? hooks.construct_obj_74(mem, hooks.user_data)
                : mem;
    }

    if (hooks.queue_buckets_slot != nullptr && *hooks.queue_buckets_slot == nullptr) {
        if (hooks.allocate_queue_buckets != nullptr) {
            *hooks.queue_buckets_slot = hooks.allocate_queue_buckets(hooks.user_data);
        } else {
            *hooks.queue_buckets_slot = new (std::nothrow) WorkerQueueBucket[3]{};
        }
    }

    if (hooks.init_48cf60 != nullptr) {
        hooks.init_48cf60(hooks.obj_bfcc2c, hooks.user_data);
    }

    WorkerQueueContext* const queue_ctx =
        hooks.queue_context_slot != nullptr ? *hooks.queue_context_slot : nullptr;
    if (hooks.init_491fd0 != nullptr) {
        hooks.init_491fd0(queue_ctx, hooks.user_data);
    }
    if (hooks.start_queue_thread != nullptr) {
        hooks.start_queue_thread(queue_ctx, 0u, hooks.user_data);
    }

    if (hooks.reserve_record_vectors_override != nullptr) {
        (void)hooks.reserve_record_vectors_override(hooks.record_bank_bfcc74, hooks.user_data);
    } else if (hooks.record_bank_bfcc74 != nullptr) {
        (void)reserve_worker_record_vectors(*hooks.record_bank_bfcc74, hooks.record_reserve_hooks);
    }

    const bool vfs_ok = hooks.init_vfs_55e740 == nullptr ||
                        hooks.init_vfs_55e740(hooks.vfs_bfcd2c, hooks.user_data) != 0u;
    if (!vfs_ok) {
        if (hooks.stop_app_worker_override != nullptr) {
            hooks.stop_app_worker_override(queue_ctx, hooks.user_data);
        } else if (queue_ctx != nullptr) {
            stop_application_worker(*queue_ctx, hooks.stop_app_worker_hooks);
        }
        if (hooks.show_vfs_error_override != nullptr) {
            hooks.show_vfs_error_override(hooks.vfs_bfcd2c, hooks.user_data);
        } else if (hooks.vfs_error_message_30 != nullptr) {
            show_worker_wide_service_error(*hooks.vfs_error_message_30, hooks.wide_error_hooks);
        }
        return -1;
    }

    const char* const cmdline = runtime.command_line != nullptr ? runtime.command_line : "";
    if (std::strstr(cmdline, "-steamreset") != nullptr &&
        hooks.steam_reset_flag_bfcbba != nullptr) {
        *hooks.steam_reset_flag_bfcbba = 1u;
    }

    if (hooks.init_4150f0 != nullptr &&
        hooks.init_4150f0(hooks.obj_bfb610, hooks.user_data) == 0u) {
        return -1;
    }

    if (hooks.acquire_bc9158 != nullptr) {
        void* const acquired = hooks.acquire_bc9158(hooks.user_data);
        if (hooks.obj_bfcd30_field10_slot != nullptr) {
            *hooks.obj_bfcd30_field10_slot = acquired;
        }
        if (acquired == nullptr) {
            return -1;
        }
    }

    if (hooks.steam_reset_flag_bfcbba != nullptr && *hooks.steam_reset_flag_bfcbba != 0u) {
        void* const steam_svc =
            hooks.get_bc9134 != nullptr ? hooks.get_bc9134(hooks.user_data) : nullptr;
        if (hooks.reset_steam_54 != nullptr) {
            hooks.reset_steam_54(steam_svc, 1u, hooks.user_data);
        }
    }

    if (hooks.init_510ee0 != nullptr) {
        hooks.init_510ee0(hooks.user_data);
    }
    if (hooks.init_sound_571480 != nullptr) {
        void* const sound_mgr =
            hooks.sound_manager_slot != nullptr ? *hooks.sound_manager_slot : nullptr;
        hooks.init_sound_571480(sound_mgr, hooks.user_data);
    }

    if (hooks.obj_bfcd44_slot != nullptr) {
        void* const mem = alloc_bytes(4u);
        auto* const obj4b = static_cast<std::uint32_t*>(mem);
        if (obj4b != nullptr) {
            *obj4b = kAppWorkerObject4BVtable;
        }
        *hooks.obj_bfcd44_slot = obj4b;
    }

    if (std::strstr(cmdline, "-modelviewer") != nullptr ||
        std::strstr(cmdline, ".bdae") != nullptr) {
        if (hooks.init_app_worker_singleton_override != nullptr) {
            (void)hooks.init_app_worker_singleton_override(cmdline, hooks.user_data);
        } else if (hooks.app_worker_singleton_hooks.singleton_slot != nullptr) {
            (void)initialize_application_worker_singleton(cmdline,
                                                          hooks.app_worker_singleton_hooks);
        }
    }

    if (std::strstr(cmdline, "-scenelink") != nullptr &&
        hooks.scenelink_flag_bfcbb8 != nullptr) {
        *hooks.scenelink_flag_bfcbb8 = 1u;
    }

    const bool has_model_viewer = hooks.app_worker_singleton_slot != nullptr &&
                                  *hooks.app_worker_singleton_slot != nullptr;
    if (!has_model_viewer) {
        void* const game =
            hooks.get_game_service != nullptr ? hooks.get_game_service(hooks.user_data) : nullptr;
        if (hooks.game_init_04 != nullptr) {
            hooks.game_init_04(game, hooks.user_data);
        }
    }

    if ((std::strstr(cmdline, "-mutesound") != nullptr ||
         std::strstr(cmdline, "-nosound") != nullptr) &&
        hooks.sound_muted_3b0 != nullptr) {
        *hooks.sound_muted_3b0 = 1u;
    }

    if (hooks.game_service_worker_04_slot != nullptr) {
        void* const mem = alloc_bytes(sizeof(ApplicationWorker));
        ApplicationWorker* app_worker = nullptr;
        if (mem != nullptr) {
            void* const game = hooks.get_game_service != nullptr
                                   ? hooks.get_game_service(hooks.user_data)
                                   : nullptr;
            if (hooks.create_app_worker_override != nullptr) {
                app_worker = hooks.create_app_worker_override(mem, game, hooks.user_data);
            } else {
                auto* const placed = ::new (mem) ApplicationWorker{};
                const std::uint32_t owner_tag =
                    static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(game));
                app_worker =
                    create_application_worker(*placed, owner_tag, hooks.create_app_worker_hooks);
            }
        }
        *hooks.game_service_worker_04_slot = app_worker;
    }

    if (hooks.tick_timer_14 != nullptr) {
        (void)hooks.tick_timer_14(queue_ctx, hooks.user_data);
    }

    std::uint32_t frame_result = 1u;
    while (hooks.app_state_bfcbbc != nullptr && hooks.app_state_bfcbbc->quit_flag_2d == 0u) {
        const float dt =
            hooks.tick_timer_14 != nullptr ? hooks.tick_timer_14(queue_ctx, hooks.user_data) : 0.0f;

        if (hooks.window_state_bfcc28 != nullptr) {
            const std::uint32_t hwnd_a = hooks.window_state_bfcc28->hwnd_primary_04;
            const std::uint32_t hwnd_b = hooks.window_state_bfcc28->hwnd_secondary_08;
            const bool iconic = hooks.is_iconic != nullptr &&
                                hooks.is_iconic(hwnd_a, hooks.user_data) != 0;
            hooks.app_state_bfcbbc->is_iconic_2f = iconic ? 1u : 0u;
            const std::uint32_t fg = hooks.get_foreground_window != nullptr
                                         ? hooks.get_foreground_window(hooks.user_data)
                                         : 0u;
            const bool focused = (fg == hwnd_a || fg == hwnd_b);
            hooks.app_state_bfcbbc->is_focused_2e = (focused && !iconic) ? 1u : 0u;
        }

        if (hooks.update_48d090 != nullptr) {
            const float scaled_dt =
                static_cast<float>(static_cast<std::int32_t>(frame_result)) * dt;
            hooks.update_48d090(hooks.obj_bfcc2c, scaled_dt, hooks.user_data);
        }

        if (hooks.window_state_bfcc28 != nullptr) {
            const std::uint8_t pending = hooks.window_state_bfcc28->flag_29;
            hooks.window_state_bfcc28->flag_29 = 0u;
            if (pending != 0u) {
                void* const game = hooks.get_game_service != nullptr
                                       ? hooks.get_game_service(hooks.user_data)
                                       : nullptr;
                const bool suppressed = hooks.game_check_10 != nullptr &&
                                        hooks.game_check_10(game, hooks.user_data) != 0u;
                if (!suppressed && hooks.on_window_flag_29 != nullptr) {
                    hooks.on_window_flag_29(hooks.app_state_bfcbbc, hooks.user_data);
                }
            }
        }

        ApplicationWorkerObject* const mv = hooks.app_worker_singleton_slot != nullptr
                                                ? *hooks.app_worker_singleton_slot
                                                : nullptr;
        if (mv != nullptr) {
            if (hooks.update_model_viewer_43f800 != nullptr) {
                hooks.update_model_viewer_43f800(mv, frame_result, dt, hooks.user_data);
            }
        } else {
            void* const game = hooks.get_game_service != nullptr
                                   ? hooks.get_game_service(hooks.user_data)
                                   : nullptr;
            if (hooks.game_update_08 != nullptr) {
                hooks.game_update_08(game, frame_result, dt, hooks.user_data);
            }
        }

        if (hooks.update_worker_state_424380 != nullptr) {
            WorkerState* const st =
                hooks.worker_state_slot != nullptr ? *hooks.worker_state_slot : nullptr;
            hooks.update_worker_state_424380(st, frame_result, dt, hooks.user_data);
        }
        if (hooks.update_sound_571d10 != nullptr) {
            void* const sound_mgr =
                hooks.sound_manager_slot != nullptr ? *hooks.sound_manager_slot : nullptr;
            hooks.update_sound_571d10(sound_mgr, frame_result, dt, hooks.user_data);
        }

        if (hooks.frame_step_override != nullptr) {
            frame_result = hooks.frame_step_override(queue_ctx, hooks.user_data);
        } else if (queue_ctx != nullptr) {
            frame_result = worker_frame_step(*queue_ctx, hooks.frame_step_hooks);
        }

        if (hooks.vfs_tick_561170 != nullptr) {
            hooks.vfs_tick_561170(hooks.vfs_bfcd2c, hooks.user_data);
        }

        if (hooks.update_async_override != nullptr) {
            hooks.update_async_override(hooks.async_list_c0055c, hooks.user_data);
        } else if (hooks.async_list_c0055c != nullptr) {
            update_worker_resource_states(*hooks.async_list_c0055c, hooks.async_update_hooks);
        }

        if (hooks.network_parse_tick != nullptr) {
            hooks.network_parse_tick(hooks.user_data);
        }

        if (hooks.bfb610_flag_1e2 != nullptr && *hooks.bfb610_flag_1e2 != 0u &&
            hooks.poll_bfb610_d4_28 != nullptr) {
            const bool done = hooks.poll_bfb610_d4_28(hooks.bfb610_sub_d4, hooks.user_data) != 0u;
            *hooks.bfb610_flag_1e2 = done ? 0u : 1u;
        }

        if (hooks.callback_bc9150 != nullptr) {
            hooks.callback_bc9150(hooks.user_data);
        }

        if (hooks.process_queue_override != nullptr) {
            hooks.process_queue_override(0u, hooks.user_data);
        } else if (hooks.queue_process_hooks.context != nullptr ||
                   hooks.queue_process_hooks.buckets_slot != nullptr) {
            process_worker_queue(0u, hooks.queue_process_hooks);
        }
    }

    // Graceful shutdown (0x5288be..0x528926).
    if (hooks.game_service_worker_04_slot != nullptr &&
        *hooks.game_service_worker_04_slot != nullptr) {
        ApplicationWorker* const app_worker = *hooks.game_service_worker_04_slot;
        app_worker->stop = 1u;
        if (hooks.app_worker_stop_08 != nullptr) {
            hooks.app_worker_stop_08(app_worker, hooks.user_data);
        }
        if (hooks.set_event != nullptr) {
            (void)hooks.set_event(app_worker->request_event, hooks.user_data);
        }
    }

    if (hooks.ref_c00ab0_slot != nullptr && *hooks.ref_c00ab0_slot != nullptr) {
        decrement_and_release(*hooks.ref_c00ab0_slot, hooks.ref_c00ab0_release_hooks);
        *hooks.ref_c00ab0_slot = nullptr;
    }

    if (hooks.shutdown_secondary_14 != nullptr) {
        ApplicationWorkerSecondaryService* const svc =
            hooks.secondary_service_slot != nullptr ? *hooks.secondary_service_slot : nullptr;
        hooks.shutdown_secondary_14(svc, hooks.user_data);
    }

    if (hooks.stop_app_worker_override != nullptr) {
        hooks.stop_app_worker_override(queue_ctx, hooks.user_data);
    } else if (queue_ctx != nullptr) {
        stop_application_worker(*queue_ctx, hooks.stop_app_worker_hooks);
    }

    if (hooks.shutdown_bc9148 != nullptr) {
        hooks.shutdown_bc9148(hooks.user_data);
    }

    if (hooks.shutdown_vfs_55f3b0 != nullptr) {
        hooks.shutdown_vfs_55f3b0(hooks.vfs_bfcd2c, hooks.user_data);
    }

    return 0;
}

namespace {

float u32_ratio_float(std::uint32_t numerator, std::uint32_t denominator) {
    const float num_f = static_cast<float>(static_cast<double>(numerator));
    const float den_f = static_cast<float>(static_cast<double>(denominator));
    return num_f / den_f;
}

const char16_t* worker_wide_text_data(const WorkerWideText& text) {
    return text.capacity >= 8u ? text.heap_buf : text.inline_buf;
}

void default_construct_narrow_text(WorkerNarrowText& out,
                                   const char* command_line,
                                   const ApplicationEntryHooks& hooks) {
    out = WorkerNarrowText{};
    if (command_line == nullptr) {
        out.inline_buf[0] = '\0';
        return;
    }
    const std::size_t len = std::strlen(command_line);
    if (len < 16u) {
        if (len > 0u) {
            std::memcpy(out.inline_buf, command_line, len);
        }
        out.inline_buf[len] = '\0';
        out.length = static_cast<std::uint32_t>(len);
        out.capacity = 15u;
        return;
    }
    if (hooks.allocate_bytes != nullptr) {
        char* const storage =
            static_cast<char*>(hooks.allocate_bytes(len + 1u, hooks.user_data));
        if (storage != nullptr) {
            std::memcpy(storage, command_line, len + 1u);
            out.heap_buf = storage;
            out.length = static_cast<std::uint32_t>(len);
            out.capacity = static_cast<std::uint32_t>(len);
            return;
        }
    }
    std::memcpy(out.inline_buf, command_line, 15u);
    out.inline_buf[15] = '\0';
    out.length = 15u;
    out.capacity = 15u;
}

} // namespace

bool handle_display_request_case2(DisplayRequestState& state,
                                  const DisplayRequestPayload& request,
                                  const DisplayRequestCase2Hooks& hooks) {
    // Fast path: all 6 primary display settings match -> copy flag_1d only.
    if (request.view_width_04 == state.primary_view_width_23c &&
        request.view_height_08 == state.primary_view_height_240 &&
        request.backbuffer_width_0c == state.primary_backbuffer_width_244 &&
        request.backbuffer_height_10 == state.primary_backbuffer_height_248 &&
        request.fullscreen_1c == state.fullscreen_4bf &&
        request.multisample_18 == state.primary_multisample_250) {
        state.primary_flag_4ba = request.flag_1d;
        return true;
    }

    if (hooks.release_device != nullptr) {
        hooks.release_device(&state, hooks.user_data);
    }

    // When currently windowed, record current window top-left before Reset.
    if (state.fullscreen_4bf == 0u && hooks.window_singleton != nullptr) {
        DisplayWindowRect rect{};
        if (hooks.get_window_rect != nullptr) {
            (void)hooks.get_window_rect(hooks.window_singleton->hwnd_04, &rect, hooks.user_data);
        }
        hooks.window_singleton->saved_left_0c = rect.left;
        hooks.window_singleton->saved_top_10 = rect.top;
    }

    const DisplayPresentParams saved_present = state.present_1b8;
    const std::uint32_t saved_refresh = state.adapter_refresh_rate_274;

    state.present_1b8.backbuffer_width = request.backbuffer_width_0c;
    state.present_1b8.backbuffer_height = request.backbuffer_height_10;
    if (request.multisample_18 >= 2u && request.multisample_18 <= 16u) {
        state.present_1b8.multisample_type = request.multisample_18;
    } else {
        state.present_1b8.multisample_type = 0u;
    }
    state.present_1b8.multisample_quality = 0u;

    const std::uint32_t windowed = (request.fullscreen_1c == 0u) ? 1u : 0u;
    state.present_1b8.windowed = windowed;
    state.present_1b8.fullscreen_refresh_rate_hz = (windowed != 0u) ? 0u : saved_refresh;

    const std::int32_t reset_hr =
        hooks.reset_device != nullptr
            ? hooks.reset_device(state.device_78, &state.present_1b8, hooks.user_data)
            : -1;
    if (reset_hr < 0) {
        state.present_1b8 = saved_present;
        if (hooks.set_window_mode != nullptr) {
            hooks.set_window_mode(hooks.window_singleton,
                                  request.backbuffer_width_0c,
                                  request.backbuffer_height_10,
                                  state.fullscreen_4bf,
                                  hooks.user_data);
        }
        return false;
    }

    if (hooks.update_viewport_dimensions != nullptr) {
        hooks.update_viewport_dimensions(hooks.viewport_manager,
                                         request.view_width_04,
                                         request.view_height_08,
                                         hooks.user_data);
    }

    const std::uint32_t saved_view_width = state.primary_view_width_23c;
    const std::uint32_t saved_view_height = state.primary_view_height_240;
    const std::uint32_t saved_bb_width = state.primary_backbuffer_width_244;
    const std::uint32_t saved_bb_height = state.primary_backbuffer_height_248;
    const std::uint32_t saved_primary_refresh = state.primary_refresh_rate_24c;
    const std::uint32_t saved_primary_ms = state.primary_multisample_250;

    state.primary_view_width_23c = request.view_width_04;
    state.primary_view_height_240 = request.view_height_08;
    state.primary_backbuffer_width_244 = request.backbuffer_width_0c;
    state.primary_backbuffer_height_248 = request.backbuffer_height_10;
    state.primary_refresh_rate_24c =
        (request.fullscreen_1c != 0u) ? saved_refresh : state.adapter_refresh_rate_274;
    state.primary_multisample_250 = request.multisample_18;

    const std::uint8_t restored =
        hooks.restore_device != nullptr
            ? hooks.restore_device(&state, hooks.user_data)
            : 0u;
    if (restored == 0u) {
        state.present_1b8 = saved_present;
        if (hooks.reset_device != nullptr) {
            (void)hooks.reset_device(state.device_78, &state.present_1b8, hooks.user_data);
        }
        if (hooks.update_viewport_dimensions != nullptr) {
            hooks.update_viewport_dimensions(hooks.viewport_manager,
                                             state.present_1b8.backbuffer_width,
                                             state.present_1b8.backbuffer_height,
                                             hooks.user_data);
        }
        state.primary_view_width_23c = saved_view_width;
        state.primary_view_height_240 = saved_view_height;
        state.primary_backbuffer_width_244 = saved_bb_width;
        state.primary_backbuffer_height_248 = saved_bb_height;
        state.primary_refresh_rate_24c = saved_primary_refresh;
        state.primary_multisample_250 = saved_primary_ms;
        return false;
    }

    if (hooks.set_window_mode != nullptr) {
        hooks.set_window_mode(hooks.window_singleton,
                              request.backbuffer_width_0c,
                              request.backbuffer_height_10,
                              request.fullscreen_1c,
                              hooks.user_data);
    }
    state.fullscreen_4bf = request.fullscreen_1c;
    state.primary_ratio_x_4a4 =
        u32_ratio_float(state.primary_view_width_23c, state.primary_backbuffer_width_244);
    state.primary_ratio_y_4a8 =
        u32_ratio_float(state.primary_view_height_240, state.primary_backbuffer_height_248);

    if (hooks.set_viewport_size != nullptr) {
        hooks.set_viewport_size(&state,
                                state.primary_backbuffer_width_244,
                                state.primary_backbuffer_height_248,
                                hooks.user_data);
    }
    state.primary_flag_4ba = request.flag_1d;
    if (hooks.apply_device_defaults != nullptr) {
        hooks.apply_device_defaults(&state, hooks.user_data);
    }
    return true;
}

bool handle_display_request_case3(DisplayRequestState& state,
                                  const DisplayRequestPayload& request,
                                  const DisplayRequestCase3Hooks& hooks) {
    if (request.view_width_04 != state.secondary_view_width_254 ||
        request.view_height_08 != state.secondary_view_height_258 ||
        request.backbuffer_width_0c != state.secondary_backbuffer_width_25c ||
        request.backbuffer_height_10 != state.secondary_backbuffer_height_260 ||
        request.fullscreen_1c != state.fullscreen_4bf ||
        request.multisample_18 != state.secondary_multisample_268) {
        state.secondary_view_width_254 = request.view_width_04;
        state.secondary_view_height_258 = request.view_height_08;
        state.secondary_backbuffer_width_25c = request.backbuffer_width_0c;
        state.secondary_backbuffer_height_260 = request.backbuffer_height_10;
        state.secondary_refresh_rate_264 = state.adapter_refresh_rate_274;
        state.secondary_multisample_268 = request.multisample_18;
        if (hooks.configure_secondary_window != nullptr) {
            hooks.configure_secondary_window(hooks.window_singleton,
                                             request.backbuffer_width_0c,
                                             request.backbuffer_height_10,
                                             request.fullscreen_1c,
                                             hooks.user_data);
        }
        state.secondary_ratio_x_4ac =
            u32_ratio_float(state.secondary_view_width_254, state.secondary_backbuffer_width_25c);
        state.secondary_ratio_y_4b0 =
            u32_ratio_float(state.secondary_view_height_258, state.secondary_backbuffer_height_260);
    }
    state.secondary_flag_4bb = request.flag_1d;
    return true;
}

std::int32_t exe_entry(const ExeEntryHooks& hooks) {
    if (hooks.cor_exe_main != nullptr) {
        return hooks.cor_exe_main(hooks.user_data);
    }
    return 0;
}

std::int32_t run_application_entry(void* instance,
                                   void* previous_instance,
                                   const char* command_line,
                                   std::int32_t show_command,
                                   ApplicationEntryGlobals& globals,
                                   const ApplicationEntryHooks& hooks) {
    (void)previous_instance;

    // Single-instance mutex check (0x5cfcb7..0x5cfcf7).
    globals.mutex_handle_c0d610 =
        hooks.create_mutex_a != nullptr
            ? hooks.create_mutex_a(nullptr, 1, kApplicationMutexName, hooks.user_data)
            : nullptr;
    const std::uint32_t last_error =
        hooks.get_last_error != nullptr ? hooks.get_last_error(hooks.user_data) : 0u;
    if (last_error == kApplicationErrorAlreadyExists) {
        if (hooks.close_handle != nullptr) {
            (void)hooks.close_handle(globals.mutex_handle_c0d610, hooks.user_data);
        }
        return -2; // Global intentionally retains the closed mutex handle.
    }

    // High-resolution performance counter frequency setup (0x5cfcf8..0x5cfd2c, 0x5d0006..0x5d002a).
    const std::int32_t qpf_ok =
        hooks.query_performance_frequency != nullptr
            ? hooks.query_performance_frequency(&globals.qpc_frequency_c00b48, hooks.user_data)
            : 0;
    if (qpf_ok == 0) {
        if (hooks.message_box_a != nullptr) {
            (void)hooks.message_box_a(nullptr,
                                      kApplicationTimerErrorMessage,
                                      kApplicationTimerErrorCaption,
                                      kApplicationMessageBoxErrorFlags,
                                      hooks.user_data);
        }
        return -1; // Does not close the newly created mutex.
    }
    const double freq_double =
        hooks.frequency_to_double != nullptr
            ? hooks.frequency_to_double(globals.qpc_frequency_c00b48, hooks.user_data)
            : static_cast<double>(globals.qpc_frequency_c00b48);
    globals.qpc_freq_per_us_c00b50 = freq_double / kApplicationFrequencyDivisor;

    // Main thread ID, COM initialization, and guarded one-time setup (0x5cfd2d..0x5cfd52).
    globals.main_thread_id_bfcc3c =
        hooks.get_current_thread_id != nullptr
            ? hooks.get_current_thread_id(hooks.user_data)
            : 0u;
    if (hooks.co_initialize_ex != nullptr) {
        (void)hooks.co_initialize_ex(nullptr, 0u, hooks.user_data);
    }
    if (globals.init_once_flag_c0d428 == 0u) {
        globals.init_once_flag_c0d428 = 1u; // Set before calling initialize_once.
        if (hooks.initialize_once_452d30 != nullptr) {
            hooks.initialize_once_452d30(hooks.user_data);
        }
    }

    // Command-line narrow SSO construction and in-place lowercase transform (0x5cfd53..0x5cfda9).
    WorkerNarrowText cmd_text{};
    if (hooks.construct_command_string != nullptr) {
        hooks.construct_command_string(&cmd_text, command_line, hooks.user_data);
    } else {
        default_construct_narrow_text(cmd_text, command_line, hooks);
    }
    if (cmd_text.length != 0u) {
        char* const begin = cmd_text.data();
        char* const end = begin + cmd_text.length;
        if (hooks.transform_command_string != nullptr) {
            (void)hooks.transform_command_string(begin, end, begin, hooks.user_data);
        } else {
            for (char* p = begin; p != end; ++p) {
                if (*p >= 'A' && *p <= 'Z') {
                    *p = static_cast<char>(*p + ('a' - 'A'));
                }
            }
        }
    }

    // Lifetime service & lazy 0x148-byte service allocation (0x5cfdaa..0x5cfddf).
    if (hooks.initialize_lifetime_service_44ebe0 != nullptr) {
        hooks.initialize_lifetime_service_44ebe0(hooks.user_data);
    }
    if (globals.service_bfcc2c == nullptr) {
        void* const allocation =
            hooks.allocate_bytes != nullptr
                ? hooks.allocate_bytes(kApplicationServiceAllocBytes, hooks.user_data)
                : nullptr;
        if (allocation != nullptr && hooks.construct_service_48ce90 != nullptr) {
            globals.service_bfcc2c = hooks.construct_service_48ce90(allocation, hooks.user_data);
        } else {
            globals.service_bfcc2c = allocation;
        }
    }

    // Stage readiness verification (0x5cfde0..0x5cfead).
    if (hooks.ensure_stage_5cfbe0 != nullptr) {
        hooks.ensure_stage_5cfbe0(hooks.user_data);
    }
    ApplicationStageObject* const stage = globals.stage_bfcd2c;
    const bool stage_ready =
        hooks.check_stage_560310 != nullptr
            ? hooks.check_stage_560310(stage, hooks.user_data)
            : false;
    if (!stage_ready) {
        if (stage != nullptr && hooks.assign_stage_error_44f9b0 != nullptr) {
            hooks.assign_stage_error_44f9b0(&stage->error_30,
                                            kApplicationMissingPackfileMessage,
                                            kApplicationMissingPackfileLength,
                                            hooks.user_data);
        }
        WorkerWideText message{};
        message.capacity = 7u;
        message.length = 0u;
        message.inline_buf[0] = u'\0';
        ApplicationStageObject* const reloaded_stage = globals.stage_bfcd2c;
        if (reloaded_stage != nullptr && hooks.copy_stage_error_44fb30 != nullptr) {
            hooks.copy_stage_error_44fb30(&message,
                                          &reloaded_stage->error_30,
                                          0u,
                                          0xffffffffu,
                                          hooks.user_data);
        }
        void* const messages =
            hooks.get_messages_6d86bb != nullptr
                ? hooks.get_messages_6d86bb(hooks.user_data)
                : nullptr;
        const char16_t* const title =
            hooks.messages_get_title_slot0c != nullptr
                ? hooks.messages_get_title_slot0c(messages, 1, hooks.user_data)
                : nullptr;
        WorkerWideText caption{};
        if (hooks.construct_wide_44f490 != nullptr) {
            hooks.construct_wide_44f490(&caption, title, hooks.user_data);
        }
        if (hooks.message_box_w != nullptr) {
            (void)hooks.message_box_w(nullptr,
                                      worker_wide_text_data(message),
                                      worker_wide_text_data(caption),
                                      kApplicationMessageBoxErrorFlags,
                                      hooks.user_data);
        }
        if (caption.capacity >= 8u && hooks.deallocate_bytes != nullptr) {
            hooks.deallocate_bytes(caption.heap_buf, hooks.user_data);
        }
        caption.capacity = 7u;
        caption.length = 0u;
        caption.inline_buf[0] = u'\0';
        if (message.capacity >= 8u && hooks.deallocate_bytes != nullptr) {
            hooks.deallocate_bytes(message.heap_buf, hooks.user_data);
        }
        if (cmd_text.capacity >= 16u && hooks.deallocate_bytes != nullptr) {
            hooks.deallocate_bytes(cmd_text.heap_buf, hooks.user_data);
        }
        return -1;
    }

    // Stage ready: DLL directory, directory service, startup check, graphics, worker, frame loop.
    if (stage != nullptr && hooks.set_dll_directory_w != nullptr) {
        (void)hooks.set_dll_directory_w(worker_wide_text_data(stage->directory_18),
                                        hooks.user_data);
    }
    if (hooks.ensure_directory_service_5cfc60 != nullptr) {
        hooks.ensure_directory_service_5cfc60(hooks.user_data);
    }
    if (hooks.setup_directory_service_535ec0 != nullptr) {
        hooks.setup_directory_service_535ec0(globals.directory_service_bfcd08, hooks.user_data);
    }

    std::int32_t result = -1;
    const bool startup_ok =
        hooks.check_startup_510f30 != nullptr
            ? hooks.check_startup_510f30(hooks.user_data)
            : false;
    if (startup_ok) {
        void* const messages =
            hooks.get_messages_6d86bb != nullptr
                ? hooks.get_messages_6d86bb(hooks.user_data)
                : nullptr;
        if (hooks.messages_init_slot00 != nullptr) {
            hooks.messages_init_slot00(messages, hooks.user_data);
        }
        if (hooks.ensure_graphics_5cfb60 != nullptr) {
            hooks.ensure_graphics_5cfb60(hooks.user_data);
        }
        ApplicationGraphicsObject* const graphics = globals.graphics_bfcc44;
        const bool graphics_ok =
            hooks.start_graphics_4a0480 != nullptr
                ? hooks.start_graphics_4a0480(graphics,
                                              instance,
                                              cmd_text.data(),
                                              show_command,
                                              hooks.user_data)
                : false;
        if (!graphics_ok) {
            ApplicationLifetimeState* const services = globals.services_bfcbbc;
            void* const handler =
                hooks.services_get_error_handler_slot40 != nullptr
                    ? hooks.services_get_error_handler_slot40(services, hooks.user_data)
                    : nullptr;
            if (hooks.error_handler_invoke_slot00 != nullptr) {
                hooks.error_handler_invoke_slot00(handler, hooks.user_data);
            }
        } else {
            if (hooks.ensure_worker_5cfb10 != nullptr) {
                hooks.ensure_worker_5cfb10(hooks.user_data);
            }
            ApplicationWorkerHandle* const worker = globals.worker_bfccfc;
            if (worker != nullptr) {
                worker->command_line_10 = cmd_text.data();
            }
            const bool worker_started =
                hooks.worker_start_slot04 != nullptr
                    ? hooks.worker_start_slot04(worker, 0, hooks.user_data)
                    : false;
            if (worker_started) {
                while (globals.services_bfcbbc != nullptr &&
                       globals.services_bfcbbc->stop_2d == 0u) {
                    if (hooks.pump_messages_48ce10 != nullptr) {
                        hooks.pump_messages_48ce10(hooks.user_data);
                    }
                    if (globals.services_bfcbbc == nullptr ||
                        globals.services_bfcbbc->stop_2d != 0u) {
                        break;
                    }
                    const std::uint32_t wait_status =
                        hooks.wait_for_single_object != nullptr && worker != nullptr
                            ? hooks.wait_for_single_object(worker->thread_handle_08,
                                                           0u,
                                                           hooks.user_data)
                            : 0u;
                    if (wait_status == 0u) {
                        break;
                    }
                    if (hooks.run_frame_4a0af0 != nullptr) {
                        hooks.run_frame_4a0af0(graphics, hooks.user_data);
                    }
                }

                // Ordered shutdown (0x5cffcb..0x5d0005).
                if (graphics != nullptr) {
                    graphics->stop_ba0 = 1u;
                    if (hooks.set_event != nullptr) {
                        (void)hooks.set_event(graphics->events_460[0], hooks.user_data);
                        (void)hooks.set_event(graphics->events_460[1], hooks.user_data);
                    }
                }
                if (hooks.wait_for_single_object != nullptr && worker != nullptr) {
                    (void)hooks.wait_for_single_object(worker->thread_handle_08,
                                                       0xffffffffu,
                                                       hooks.user_data);
                }
                if (hooks.shutdown_graphics_4a08e0 != nullptr) {
                    hooks.shutdown_graphics_4a08e0(graphics, hooks.user_data);
                }
                result = 0;
            }
        }
    }

    if (cmd_text.capacity >= 16u && hooks.deallocate_bytes != nullptr) {
        hooks.deallocate_bytes(cmd_text.heap_buf, hooks.user_data);
    }
    return result;
}

} // namespace rr::recovered::worker
