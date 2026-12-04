#include "worker.hpp"

#include <cmath>
#include <cstring>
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

} // namespace rr::recovered::worker
