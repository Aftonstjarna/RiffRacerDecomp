#include "worker.hpp"

#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <type_traits>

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
            WorkerRecord12* dst = replacement;
            for (WorkerRecord12* src = vector.begin; src != vector.end; ++src, ++dst) {
                if (dst != nullptr) {
                    dst->opaque = src->opaque;
                    dst->handle = src->handle;
                    if (src->handle >= 0 && hooks.destroy_hooks.get_pool != nullptr) {
                        WorkerResourceNamePool* const pool =
                            hooks.destroy_hooks.get_pool(hooks.destroy_hooks.user_data);
                        if (pool != nullptr) {
                            const std::int32_t dense = static_cast<std::int32_t>(
                                pool->index_map[static_cast<std::ptrdiff_t>(src->handle)]);
                            ++pool->records[static_cast<std::ptrdiff_t>(dense)].references;
                        }
                    }
                    dst->object = src->object;
                    if (src->object != nullptr) {
                        ++resolve_vb4_owner(src->object)->references;
                    }
                }
            }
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

} // namespace rr::recovered::worker
