#include "worker.hpp"

#include <cstring>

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

} // namespace rr::recovered::worker
