#include "ui.hpp"

#include <cmath>
#include <cstring>
#include <new>

namespace rr::recovered::ui {
namespace {

std::int32_t to_signed_i32(std::uint32_t value) {
    if (value <= 0x7fffffffu) {
        return static_cast<std::int32_t>(value);
    }
    return -1 - static_cast<std::int32_t>(~value);
}

std::int32_t signed_record20_count(std::uint32_t byte_difference) {
    return to_signed_i32(byte_difference) / static_cast<std::int32_t>(kRecord20Size);
}

AnchorCoordinates compute_anchor_point(std::uint32_t anchor) {
    AnchorCoordinates result{};
    switch (anchor) {
    case 1u:
        result.x = 0.5f;
        result.y = 0.0f;
        break;
    case 2u:
        result.x = 1.0f;
        result.y = 0.0f;
        break;
    case 3u:
        result.x = 0.0f;
        result.y = 0.5f;
        break;
    case 4u:
        result.x = 0.5f;
        result.y = 0.5f;
        break;
    case 5u:
        result.x = 1.0f;
        result.y = 0.5f;
        break;
    case 6u:
        result.x = 0.0f;
        result.y = 1.0f;
        break;
    case 7u:
        result.x = 0.5f;
        result.y = 1.0f;
        break;
    case 8u:
        result.x = 1.0f;
        result.y = 1.0f;
        break;
    default:
        result.x = 0.0f;
        result.y = 0.0f;
        break;
    }
    return result;
}

float flip_float_sign_bit(float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    bits ^= 0x80000000u;
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(out));
    return out;
}

VirtualRefBase* resolve_virtual_ref_base(void* object) {
    if (object == nullptr) {
        return nullptr;
    }
    const auto* const table = *reinterpret_cast<const std::ptrdiff_t* const*>(object);
    if (table == nullptr) {
        return nullptr;
    }
    const std::ptrdiff_t displacement = table[1];
    auto* const addr = static_cast<std::uint8_t*>(object) + displacement;
    return reinterpret_cast<VirtualRefBase*>(addr);
}

void retain_visual_object(UiVisual* visual, const UiLayoutHooks& hooks) {
    if (hooks.retain_visual != nullptr) {
        hooks.retain_visual(visual, hooks.user_data);
        return;
    }
    if (VirtualRefBase* const base = resolve_virtual_ref_base(visual); base != nullptr) {
        ++base->ref_count;
    }
}

void release_visual_object(UiVisual* visual, const UiLayoutHooks& hooks) {
    if (hooks.release_visual != nullptr) {
        hooks.release_visual(visual, hooks.user_data);
        return;
    }
    if (VirtualRefBase* const base = resolve_virtual_ref_base(visual); base != nullptr) {
        --base->ref_count;
        if (base->ref_count == 0u && hooks.destroy_base != nullptr) {
            hooks.destroy_base(base, 1u, hooks.user_data);
        }
    }
}

void release_old_handle_if_nonnegative(UiHandle& slot,
                                       GetPoolFn get_pool,
                                       RemoveHandleFn remove_handle,
                                       void* user_data) {
    std::int32_t old = slot.value;
    if (old < 0) {
        return;
    }
    UiResourcePool* pool = get_pool(user_data);
    UiPoolRecord& record = pool->records[pool->handle_to_dense[old]];
    --record.references;
    if (record.references == 0u) {
        // Reload slot and pool before removal in case callbacks/pool state mutated.
        old = slot.value;
        pool = get_pool(user_data);
        remove_handle(*pool, old, user_data);
    }
}

void assign_handle_with_callbacks(UiHandle& dst,
                                  const UiHandle& src,
                                  GetPoolFn get_pool,
                                  RemoveHandleFn remove_handle,
                                  void* user_data) {
    if (dst.value != src.value) {
        release_old_handle_if_nonnegative(dst, get_pool, remove_handle, user_data);
        // Reload source after removal in case removal mutated source storage.
        const std::int32_t next = src.value;
        dst.value = next;
        if (next >= 0) {
            UiResourcePool* const pool = get_pool(user_data);
            ++pool->records[pool->handle_to_dense[next]].references;
        }
    }
}

} // namespace

AnchorCoordinates* anchor_coordinates(const UiItem& item, AnchorCoordinates* output) {
    *output = compute_anchor_point(item.anchor);
    return output;
}

void update_layout(UiItem& item, const UiLayoutHooks& hooks) {
    UiItem* const p = item.parent;
    UiItem* transform = p;
    if ((item.flags & kUiItemFlagUseGrandparentTransform) != 0u) {
        transform = (p != nullptr) ? p->parent : nullptr;
    }

    float dx = 0.0f;
    float dy = 0.0f;
    if (transform != nullptr) {
        const float sx = transform->scale_x * item.x - item.x;
        const float sy = transform->scale_y * item.y - item.y;
        const float neg_rot = flip_float_sign_bit(transform->rotation);
        const float c =
            (hooks.cos_fn != nullptr) ? hooks.cos_fn(neg_rot, hooks.user_data) : std::cos(neg_rot);
        const float s =
            (hooks.sin_fn != nullptr) ? hooks.sin_fn(neg_rot, hooks.user_data) : std::sin(neg_rot);
        const float tx = item.x + sx;
        const float ty = item.y + sy;
        dx = (ty * s + tx * c) - item.x;
        dy = (ty * c - tx * s) - item.y;
    }

    float origin_x = item.x;
    float origin_y = item.y;
    if (p != nullptr) {
        const AnchorCoordinates pa = compute_anchor_point(p->anchor);
        const float px = p->result_x + pa.x * p->width;
        const float py = p->result_y + pa.y * p->height;
        origin_x = item.x + px;
        origin_y = item.y + py;
    }

    const AnchorCoordinates own = compute_anchor_point(item.anchor);
    const float ax = own.x * item.width;
    const float ay = own.y * item.height;
    item.result_x = dx + (origin_x - ax);
    item.result_y = dy + (origin_y - ay);

    for (UiOwnedRecord* entry = item.records.begin; entry != item.records.end; ++entry) {
        auto* const visual = static_cast<UiVisual*>(entry->object);
        if (visual == nullptr) {
            continue;
        }
        retain_visual_object(visual, hooks);
        visual->flags |= kUiVisualFlagLayoutUpdated;
        visual->anchor = item.anchor;
        const float new_x = record_offset_x(*entry) + (item.result_x + ax);
        const float new_y = record_offset_y(*entry) + (item.result_y + ay);
        if (visual->x != new_x || visual->y != new_y) {
            visual->flags |= kUiVisualFlagPositionDirty;
        }
        visual->x = new_x;
        visual->y = new_y;
        release_visual_object(visual, hooks);
    }

    for (UiItem** child = item.children_begin; child != item.children_end; ++child) {
        UiItem* const child_item = *child;
        if (hooks.update_child != nullptr) {
            hooks.update_child(child_item, hooks.user_data);
        } else {
            update_layout(*child_item, hooks);
        }
    }
}

void set_sprite_frame(UiSprite& sprite, std::uint32_t new_frame, std::uint8_t force) {
    if (sprite.frame == new_frame && force == 0u) {
        return;
    }
    sprite.frame = new_frame;
    if (new_frame == 0xffffffffu) {
        sprite.u0 = 0.0f;
        sprite.v0 = 0.0f;
        sprite.u1 = 1.0f;
        sprite.v1 = 1.0f;
        sprite.flags |= kUiVisualFlagFrameDirty;
        return;
    }

    const std::uint32_t row = new_frame / sprite.columns;
    const std::uint32_t column = new_frame % sprite.columns;
    sprite.v0 = sprite.frame_height * static_cast<float>(to_signed_i32(row));
    sprite.u0 = sprite.frame_width * static_cast<float>(to_signed_i32(column));
    sprite.u1 = sprite.frame_width * static_cast<float>(to_signed_i32(column + 1u));
    sprite.v1 = sprite.frame_height * static_cast<float>(to_signed_i32(row + 1u));

    // Reject negative values and unordered NaNs.
    if (sprite.origin_u >= 0.0f) {
        sprite.u0 = sprite.u0 + sprite.origin_u;
        sprite.v0 = sprite.v0 + sprite.origin_v;
        sprite.u1 = sprite.u1 + sprite.origin_u;
        sprite.v1 = sprite.v1 + sprite.origin_v;
    }
    sprite.flags |= kUiVisualFlagFrameDirty;
}

bool set_focus_id(UiItem& item, std::uint32_t target, const UiFocusHooks& hooks) {
    if ((item.flags & kUiItemFlagFocusMask) != kUiItemFlagFocusMask &&
        item.alternate_eligible == 0u) {
        return false;
    }
    if (item.id == target) {
        if (item.state != kUiItemStateSkipFocusAndTextVisual && hooks.set_focus != nullptr) {
            hooks.set_focus(&item, 1, -1, hooks.user_data);
        }
        return true;
    }
    for (UiItem** child = item.children_begin; child != item.children_end; ++child) {
        if (set_focus_id(**child, target, hooks)) {
            return true;
        }
    }
    return false;
}

void item_set_scale(UiItem& item, const float* values, const UiScaleHooks& hooks) {
    // Read and store values[0] before reading values[1] (preserving aliasing behavior).
    const float first = values[0];
    item.scale_x = first;
    const float second = values[1];
    UiOwnedRecord* record = item.records.begin;
    item.scale_y = second;

    while (record != item.records.end) {
        auto* const attachment = static_cast<UiVisual*>(record->object);
        if (attachment != nullptr) {
            const float base_left_x = item.base_x;
            const float scale_right_x = item.scale_x;
            const float scaled_x = base_left_x * scale_right_x;
            const float base_left_y = item.base_y;
            const float scale_right_y = item.scale_y;
            const float scaled_y = base_left_y * scale_right_y;
            const float factor_left_x = item.factor_x;
            const float scaled_right_x = scaled_x;
            const float new_x = factor_left_x * scaled_right_x;
            const float factor_left_y = item.factor_y;
            const float scaled_right_y = scaled_y;
            const float new_y = factor_left_y * scaled_right_y;

            if (attachment->scale_x != new_x || attachment->scale_y != new_y) {
                attachment->flags |= kUiVisualFlagScaleDirty;
            }
            attachment->scale_x = new_x;
            attachment->scale_y = new_y;
        }
        ++record;
    }

    if (hooks.notify_slot_74 != nullptr) {
        hooks.notify_slot_74(&item, hooks.user_data);
    }

    // Load children_begin once after self callback, but re-read children_end each iteration.
    UiItem** child = item.children_begin;
    while (child != item.children_end) {
        UiItem* const child_item = *child;
        if (hooks.notify_slot_74 != nullptr) {
            hooks.notify_slot_74(child_item, hooks.user_data);
        }
        ++child;
    }
}

void set_visual_colour(UiVisual& visual, const float* value) {
    const float first = value[0];
    if (visual.colour[0] != first || visual.colour[1] != value[1] ||
        visual.colour[2] != value[2] || visual.colour[3] != value[3]) {
        visual.colour[0] = first;
        visual.colour[1] = value[1];
        visual.colour[2] = value[2];
        visual.colour[3] = value[3];
        visual.flags |= kUiVisualFlagColourDirty;
    }
}

void forward_text_colour(UiItem& item, const float* value, const UiTextColourHooks& hooks) {
    if (hooks.set_base_colour != nullptr) {
        hooks.set_base_colour(item, value, hooks.user_data);
    }
    if (item.state != kUiItemStateSkipFocusAndTextVisual) {
        if (hooks.set_visual_colour != nullptr) {
            hooks.set_visual_colour(item.text_visual, value, hooks.user_data);
        } else {
            set_visual_colour(*item.text_visual, value);
        }
    }
}

UiHandle& assign_handle(UiHandle& dst, const UiHandle& src, const UiResourceHooks& hooks) {
    assign_handle_with_callbacks(dst, src, hooks.get_pool, hooks.remove_handle, hooks.user_data);
    return dst;
}

void update_visual_handle_1c(UiVisual& visual,
                             const UiHandle& source,
                             const UiVisualHandleHooks& hooks) {
    assign_handle_with_callbacks(
        visual.handle_1c, source, hooks.get_pool, hooks.remove_handle, hooks.user_data);
    visual.flags |= kUiVisualFlagHandle1cDirty;
    if (hooks.mark_chain != nullptr) {
        hooks.mark_chain(&visual, hooks.user_data);
    }
}

void update_visual_handle_18(UiVisual& visual,
                             const UiHandle& source,
                             const UiVisualHandleHooks& hooks) {
    assign_handle_with_callbacks(
        visual.handle_18, source, hooks.get_pool, hooks.remove_handle, hooks.user_data);
    visual.flags |= kUiVisualFlagHandle18Dirty;
    if (hooks.mark_chain != nullptr) {
        hooks.mark_chain(&visual, hooks.user_data);
    }
}

namespace {

void set_named_handle_slot(UiHandle& slot,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks) {
    const std::int32_t index = source.value;
    const char* text = "";
    if (index >= 0) {
        UiResourcePool* const pool = hooks.get_pool(hooks.user_data);
        const char* const arena_base = hooks.get_arena_base(hooks.user_data);
        text = arena_base + 4 + pool->records[pool->handle_to_dense[index]].name_offset;
    }

    const char* end = text;
    while (*end != '\0') {
        ++end;
    }

    if (end != text) {
        if (hooks.assign_handle_override != nullptr) {
            hooks.assign_handle_override(slot, source, hooks.user_data);
        } else {
            assign_handle_with_callbacks(slot,
                                         source,
                                         hooks.get_pool,
                                         hooks.remove_handle,
                                         hooks.user_data);
        }
    } else if (slot.value >= 0) {
        release_old_handle_if_nonnegative(
            slot, hooks.get_pool, hooks.remove_handle, hooks.user_data);
        slot.value = -1;
    }
}

} // namespace

void set_sprite_handle_134(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(sprite.handle_134, source, hooks);
}

void set_sprite_handle_138(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(sprite.handle_138, source, hooks);
}

void set_sprite_handle_13c(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(sprite.handle_13c, source, hooks);
}

void set_item_handle_134(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(item.handle_134, source, hooks);
}

void set_item_handle_138(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(item.handle_138, source, hooks);
}

void set_item_handle_13c(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks) {
    set_named_handle_slot(item.handle_13c, source, hooks);
}

void append_owned_record(UiOwnedRecords& records,
                         const UiOwnedRecord* source,
                         const UiOwnedRecordHooks& hooks) {
    const std::uintptr_t src = reinterpret_cast<std::uintptr_t>(source);
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(records.begin);
    const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(records.end);
    const bool internal = src >= first && src < last;

    std::ptrdiff_t index = 0;
    if (internal) {
        index = static_cast<std::ptrdiff_t>(src - first) /
                static_cast<std::ptrdiff_t>(sizeof(UiOwnedRecord));
    }

    if (records.end == records.capacity_end && hooks.ensure_spare != nullptr) {
        hooks.ensure_spare(records, records.end, hooks.user_data);
    }

    if (internal) {
        const std::uintptr_t rebased =
            reinterpret_cast<std::uintptr_t>(records.begin) +
            static_cast<std::uintptr_t>(index * static_cast<std::ptrdiff_t>(sizeof(UiOwnedRecord)));
        source = reinterpret_cast<const UiOwnedRecord*>(rebased);
    }

    UiOwnedRecord* const destination = records.end;
    if (destination != nullptr) {
        destination->object = source->object;
        if (destination->object != nullptr) {
            if (hooks.retain_object != nullptr) {
                hooks.retain_object(destination->object, hooks.user_data);
            } else if (VirtualRefBase* const base = resolve_virtual_ref_base(destination->object);
                       base != nullptr) {
                ++base->ref_count;
            }
        }
        destination->word4 = source->word4;
        destination->word8 = source->word8;
        destination->word12 = source->word12;
        destination->flag16 = source->flag16;
        destination->definition = source->definition;
    }

    records.end = reinterpret_cast<UiOwnedRecord*>(
        reinterpret_cast<std::uintptr_t>(records.end) + sizeof(UiOwnedRecord));
}

void ensure_record20_spare(UiRecord20Vector& vec,
                           std::uint32_t unused_argument,
                           const UiRecord20ReserveHooks& hooks) {
    (void)unused_argument;

    const std::uint32_t spare =
        static_cast<std::uint32_t>(signed_record20_count(vec.capacity_end - vec.end));
    if (spare >= 1u) {
        return;
    }

    const std::uint32_t size =
        static_cast<std::uint32_t>(signed_record20_count(vec.end - vec.begin));

    if (kMaxRecord20Count - size < 1u && hooks.length_error != nullptr) {
        hooks.length_error(kVectorTooLongMessage, hooks.user_data);
        return;
    }

    const std::uint32_t required = size + 1u;
    const std::uint32_t capacity =
        static_cast<std::uint32_t>(signed_record20_count(vec.capacity_end - vec.begin));

    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kMaxRecord20Count - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    if (hooks.reserve_records != nullptr) {
        hooks.reserve_records(vec, grown, hooks.user_data);
    }
}

namespace {

inline void retain_ref_object(void* object, RetainOwnedObjectFn retain_override, void* user_data) {
    if (object == nullptr) {
        return;
    }
    if (retain_override != nullptr) {
        retain_override(object, user_data);
    } else if (VirtualRefBase* const base = resolve_virtual_ref_base(object); base != nullptr) {
        ++base->ref_count;
    }
}

inline void release_ref_object(void* object, DestroyVirtualBaseFn destroy_base, void* user_data) {
    if (object == nullptr) {
        return;
    }
    VirtualRefBase* const base = resolve_virtual_ref_base(object);
    if (base != nullptr && --base->ref_count == 0u && destroy_base != nullptr) {
        destroy_base(base, 1u, user_data);
    }
}

inline std::uint32_t sar2_u32(std::uint32_t difference) {
    return (difference >> 2u) | ((difference & 0x80000000u) != 0u ? 0xc0000000u : 0u);
}

} // namespace

void release_sprite_record_range(UiOwnedRecord* first,
                                 UiOwnedRecord* last,
                                 const UiOwnedRecordReleaseHooks& hooks) {
    while (first != last) {
        release_ref_object(first->object, hooks.destroy_base, hooks.user_data);
        ++first;
    }
}

UiOwnedRecord* copy_sprite_record_range(const UiOwnedRecord* first,
                                        const UiOwnedRecord* last,
                                        UiOwnedRecord* destination,
                                        const UiOwnedRecordCopyHooks& hooks) {
    std::uintptr_t out = reinterpret_cast<std::uintptr_t>(destination);
    while (first != last) {
        if (out != 0u) {
            auto* const dst = reinterpret_cast<UiOwnedRecord*>(out);
            void* const object = first->object;
            dst->object = object;
            retain_ref_object(object, hooks.retain_object, hooks.user_data);
            dst->word4 = first->word4;
            dst->word8 = first->word8;
            dst->word12 = first->word12;
            dst->flag16 = first->flag16;
            dst->definition = first->definition;
        }
        ++first;
        // Integer address step preserves null-destination single-step behavior.
        out += sizeof(UiOwnedRecord);
    }
    return reinterpret_cast<UiOwnedRecord*>(out);
}

bool reserve_sprite_records(UiOwnedRecords& records,
                            std::uint32_t capacity,
                            const UiSpriteRecordReserveHooks& hooks) {
    UiOwnedRecord* replacement = nullptr;
    if (capacity != 0u) {
        if (capacity <= kMaxRecord20Count) {
            const std::size_t bytes =
                static_cast<std::size_t>(capacity) * sizeof(UiOwnedRecord);
            void* raw = (hooks.allocate != nullptr)
                            ? hooks.allocate(bytes, hooks.user_data)
                            : ::operator new(bytes, std::nothrow);
            replacement = static_cast<UiOwnedRecord*>(raw);
        }
        if (replacement == nullptr) {
            if (hooks.on_bad_alloc != nullptr) {
                hooks.on_bad_alloc(hooks.user_data);
            }
            return false;
        }
    }

    const UiOwnedRecordCopyHooks copy_hooks{hooks.retain_object, hooks.user_data};
    copy_sprite_record_range(records.begin, records.end, replacement, copy_hooks);

    const std::ptrdiff_t count =
        static_cast<std::ptrdiff_t>(
            reinterpret_cast<std::uintptr_t>(records.end) -
            reinterpret_cast<std::uintptr_t>(records.begin)) /
        static_cast<std::ptrdiff_t>(sizeof(UiOwnedRecord));

    if (records.begin != nullptr) {
        const UiOwnedRecordReleaseHooks rel_hooks{hooks.destroy_base, hooks.user_data};
        release_sprite_record_range(records.begin, records.end, rel_hooks);
        if (hooks.deallocate != nullptr) {
            hooks.deallocate(records.begin, hooks.user_data);
        } else {
            ::operator delete(records.begin);
        }
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(replacement);
    records.begin = replacement;
    records.capacity_end = reinterpret_cast<UiOwnedRecord*>(
        base + static_cast<std::size_t>(capacity) * sizeof(UiOwnedRecord));
    records.end = reinterpret_cast<UiOwnedRecord*>(
        base + static_cast<std::uintptr_t>(count) * sizeof(UiOwnedRecord));
    return true;
}

void ensure_content_vector_spare(UiContentVector& vec,
                                 void** unused_argument,
                                 const UiContentVectorSpareHooks& hooks) {
    (void)unused_argument;
    const std::uint32_t spare = static_cast<std::uint32_t>(vec.capacity_end - vec.end);
    if (spare >= 1u) {
        return;
    }

    const std::uint32_t size = static_cast<std::uint32_t>(vec.end - vec.begin);
    if (kMaxPointerVectorCount - size < 1u) {
        if (hooks.length_error != nullptr) {
            hooks.length_error(kVectorTooLongMessage, hooks.user_data);
        }
        return;
    }

    const std::uint32_t minimum = size + 1u;
    const std::uint32_t capacity = static_cast<std::uint32_t>(vec.capacity_end - vec.begin);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kMaxPointerVectorCount - half < capacity) ? 0u : (capacity + half);
    if (grown < minimum) {
        grown = minimum;
    }
    if (hooks.reallocate != nullptr) {
        hooks.reallocate(vec, grown, hooks.user_data);
    }
}

void ensure_pointer_vector32_spare(VectorHeader32& vec,
                                   std::uint32_t unused_argument,
                                   const UiPointerVector32SpareHooks& hooks) {
    (void)unused_argument;
    if (sar2_u32(vec.capacity_end - vec.end) >= 1u) {
        return;
    }

    const std::uint32_t size = sar2_u32(vec.end - vec.begin);
    if (kMaxPointerVectorCount - size < 1u) {
        if (hooks.length_error != nullptr) {
            hooks.length_error(kVectorTooLongMessage, hooks.user_data);
        }
        return;
    }

    const std::uint32_t minimum = size + 1u;
    const std::uint32_t capacity = sar2_u32(vec.capacity_end - vec.begin);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t grown = (kMaxPointerVectorCount - half < capacity) ? 0u : (capacity + half);
    if (grown < minimum) {
        grown = minimum;
    }
    if (hooks.reallocate != nullptr) {
        hooks.reallocate(vec, grown, hooks.user_data);
    }
}

void viewport_add_content(UiViewport& viewport,
                          void* value,
                          const UiViewportHooks& hooks) {
    if ((viewport.flags & kUiViewportFlagNotifyService) != 0u &&
        hooks.notify_service != nullptr) {
        hooks.notify_service(hooks.user_data);
    }

    for (void** p = viewport.content.begin; p != viewport.content.end; ++p) {
        if (*p == value) {
            return;
        }
    }

    // Temporary strong reference survives vector reallocation; slot stores and
    // retains again, then temporary release drops refcount back by one.
    retain_ref_object(value, hooks.retain_object, hooks.user_data);
    if (viewport.content.end == viewport.content.capacity_end && hooks.grow != nullptr) {
        hooks.grow(viewport.content, 1u, hooks.user_data);
    }
    if (viewport.content.end != nullptr) {
        *viewport.content.end = value;
        retain_ref_object(value, hooks.retain_object, hooks.user_data);
    }
    viewport.content.end = reinterpret_cast<void**>(
        reinterpret_cast<std::uintptr_t>(viewport.content.end) + sizeof(void*));
    release_ref_object(value, hooks.destroy_base, hooks.user_data);
}

void update_item_property(UiItem& item,
                          std::uint32_t new_anchor,
                          const UiItemPropertyHooks& hooks) {
    if (item.anchor == new_anchor) {
        return;
    }

    void* const owner = item.owner_1c;
    item.anchor = new_anchor;

    if (owner != nullptr) {
        retain_ref_object(owner, hooks.retain_object, hooks.user_data);
        if (hooks.notify_slot_50 != nullptr) {
            hooks.notify_slot_50(&item, hooks.user_data);
        }
    }

    if (hooks.notify_slot_74 != nullptr) {
        hooks.notify_slot_74(&item, hooks.user_data);
    }

    if (owner != nullptr) {
        retain_ref_object(owner, hooks.retain_object, hooks.user_data);
        if (hooks.notify_slot_4c != nullptr) {
            hooks.notify_slot_4c(&item, owner, hooks.user_data);
        }
        release_ref_object(owner, hooks.destroy_base, hooks.user_data);
    }
}

UiItem* construct_ui_item(UiItem& item,
                          float x,
                          float y,
                          float width,
                          float height,
                          std::uint32_t id,
                          std::uint32_t field_0c,
                          const UiItemConstructHooks& hooks) {
    item.vtable_address = kUiItemVtableAddress;
    item.word_04 = 0u;
    item.id = id;
    item.field_0c = field_0c;
    item.state = 0u;
    item.word_14 = 0u;
    item.parent = nullptr;
    item.owner_1c = nullptr;
    item.x = x;
    item.y = y;
    item.result_x = x;
    item.result_y = y;
    item.width = width;
    item.height = height;
    item.anchor = 0u;
    item.word_3c = 1u;
    item.button_id_40 = 0u;
    item.word_44 = 0u;
    item.word_48 = 1u;
    item.word_4c = -1;
    item.word_50 = 0u;

    for (std::size_t i = 0; i < 4u; ++i) {
        item.colour[i] = 1.0f;
        item.colour_64[i] = 1.0f;
        item.colour_74[i] = 1.0f;
        item.colour_84[i] = 1.0f;
    }
    item.word_94 = 0u;
    item.word_98 = 0u;

    item.scale_x = 1.0f;
    item.scale_y = 1.0f;
    item.scale_b4[0] = 1.0f;
    item.scale_b4[1] = 1.0f;
    item.word_bc = 0u;
    item.word_c0 = 0u;
    item.base_x = 1.0f;
    item.base_y = 1.0f;
    item.word_cc = 0u;
    item.byte_d0 = 0u;
    for (std::uint32_t& w : item.words_d4) {
        w = 0u;
    }
    item.factor_x = 1.0f;
    item.factor_y = 1.0f;
    item.word_ec = 0u;
    item.word_f0 = 0u;
    item.rotation = 0.0f;
    for (std::uint32_t& w : item.words_f8) {
        w = 0u;
    }
    item.byte_110 = 0u;
    for (std::uint32_t& w : item.words_114) {
        w = 0u;
    }
    item.handle_134.value = -1;
    item.handle_138.value = -1;
    item.handle_13c.value = -1;
    for (std::uint32_t& w : item.words_140) {
        w = 0u;
    }
    item.pair_158[0] = -1.0f;
    item.pair_158[1] = -1.0f;
    item.word_160 = 0u;
    item.word_164 = 0u;
    item.word_168 = -1;
    item.word_16c = 0u;
    item.dirty_flags = 0u;

    // Preserve upper 16 bits of flags and bit 7 of byte +0x175; set bit 1 of +0x175
    // and set byte +0x174 to 0x4f before reserving records.
    const std::uint32_t preserved_upper = item.flags & 0xffff0000u;
    const std::uint32_t byte175 = (((item.flags >> 8u) & 0x82u) | 0x02u) << 8u;
    item.flags = preserved_upper | byte175 | kUiItemConstructInitialFlagsLow;

    item.children_begin = nullptr;
    item.children_end = nullptr;
    item.children_capacity_end = nullptr;
    item.records = UiOwnedRecords{};
    item.alternate_eligible = 0u;
    for (std::int32_t& s : item.slot_9c) {
        s = -1;
    }

    const std::ptrdiff_t capacity = item.records.capacity_end - item.records.begin;
    if (static_cast<std::size_t>(capacity) < kUiItemConstructInitialRecordCapacity) {
        if (hooks.reserve_records != nullptr) {
            hooks.reserve_records(
                item.records, kUiItemConstructInitialRecordCapacity, hooks.user_data);
        } else {
            reserve_sprite_records(
                item.records, kUiItemConstructInitialRecordCapacity, hooks.reserve_hooks);
        }
    }

    // Clear bit 6 of byte +0x174 (0x4f -> 0x0f).
    item.flags &= ~0x00000040u;
    item.word_ec = hooks.default_word_ec;
    item.word_f0 = hooks.default_word_f0;
    return &item;
}

UiItem* create_sprite(const UiSpriteManager& manager,
                      std::uint32_t definition_index,
                      const AnchorCoordinates* position,
                      std::uint32_t anchor,
                      std::uint32_t item_id,
                      const UiSpriteCreateHooks& hooks) {
    const UiSpriteDefinition* const definition =
        (definition_index < manager.definition_count)
            ? (manager.definitions + definition_index)
            : manager.definitions;

    UiItem* const item = (hooks.allocate_item != nullptr)
                             ? hooks.allocate_item(hooks.user_data)
                             : new (std::nothrow) UiItem{};
    if (item == nullptr) {
        return nullptr;
    }

    construct_ui_item(*item,
                      position->x,
                      position->y,
                      definition->width,
                      definition->height,
                      item_id,
                      0u,
                      hooks.construct_hooks);

    set_item_handle_134(*item, manager.default_handle_134, hooks.handle_hooks);
    set_item_handle_138(*item, manager.default_handle_138, hooks.handle_hooks);
    set_item_handle_13c(*item, manager.default_handle_13c, hooks.handle_hooks);
    update_item_property(*item, anchor, hooks.property_hooks);

    // Clear focus bits 1..2 (&= 0xf9 on byte +0x174).
    item->flags &= ~kUiItemFlagFocusMask;

    UiOwnedRecord record{};
    record.object = nullptr;
    record.word4 = 0u;
    record.word8 = 0u;
    record.word12 = 0u;
    record.flag16 = 0u;
    record.definition = definition;
    append_owned_record(item->records, &record, hooks.append_hooks);

    release_ref_object(record.object, hooks.destroy_base, hooks.user_data);
    return item;
}

UiItem* create_button_sprite(const UiSpriteManager& manager,
                             std::uint32_t definition_index,
                             std::uint32_t item_id,
                             std::uint32_t button_id_40,
                             const AnchorCoordinates* position,
                             std::uint32_t anchor,
                             const UiButtonSpriteHooks& hooks) {
    UiItem* const item =
        (hooks.create_sprite_override != nullptr)
            ? hooks.create_sprite_override(
                  manager, definition_index, position, anchor, item_id, hooks.user_data)
            : create_sprite(manager, definition_index, position, anchor, item_id, hooks.create_hooks);
    if (item != nullptr) {
        item->flags |= kUiItemFlagFocusMask;
        item->button_id_40 = button_id_40;
    }
    return item;
}

namespace {

inline float bits_to_float(std::uint32_t bits) {
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

inline std::uint32_t pack_vertex_colour_channel(float channel) {
    // Matches Game.exe VA 0x448500: mulss xmm0, [0xa067f0] (255.99f); cvttss2si eax, xmm0; movzx al.
    const float scaled = channel * kUiVertexColourScale;
    std::int32_t truncated = 0;
    if (scaled >= -2147483648.0f && scaled < 2147483648.0f) {
        truncated = static_cast<std::int32_t>(scaled);
    }
    return static_cast<std::uint32_t>(truncated) & 0xffu;
}

} // namespace

void apply_sprite_definition(const UiSpriteDefinition& def,
                             UiSprite* sprite,
                             const UiSpriteDefinitionApplyHooks& hooks) {
    if (hooks.update_handle_18 != nullptr) {
        hooks.update_handle_18(*sprite, def.handle_18, hooks.user_data);
    } else {
        update_visual_handle_18(*sprite, def.handle_18, hooks.visual_handle_hooks);
    }

    if (hooks.update_handle_1c != nullptr) {
        hooks.update_handle_1c(*sprite, def.handle_1c, hooks.user_data);
    } else {
        update_visual_handle_1c(*sprite, def.handle_1c, hooks.visual_handle_hooks);
    }

    if (def.is_animated != 0u) {
        // comiss def.sub_rect_min[0], 0.0f; jb skip (skips when < 0.0f or NaN).
        if (def.sub_rect_min[0] >= 0.0f && hooks.set_sub_rect != nullptr) {
            hooks.set_sub_rect(sprite, def.sub_rect_min, def.sub_rect_max, hooks.user_data);
        }

        const std::uint32_t columns = def.raw_24;
        const std::uint32_t rows = def.raw_28;
        const float cols_f = static_cast<float>(static_cast<double>(columns));
        const float rows_f = static_cast<float>(static_cast<double>(rows));

        // comiss 0.0f, sprite->origin_u; jbe use_sub_rect
        // Takes full [0,1] span iff origin_u < 0.0f; takes [origin, max] when origin_u >= 0.0f or NaN.
        float height_span = 1.0f;
        if (sprite->origin_u < 0.0f) {
            sprite->frame_width = 1.0f / cols_f;
            height_span = 1.0f;
        } else {
            sprite->frame_width = (sprite->max_u - sprite->origin_u) / cols_f;
            height_span = sprite->max_v - sprite->origin_v;
        }

        sprite->columns = columns;
        sprite->rows = rows;
        const float frame_height = height_span / rows_f;
        sprite->frame_height = frame_height;
        sprite->size_x = sprite->frame_width;
        sprite->size_y = frame_height;
        sprite->flags |= (kUiVisualFlagFrameDirty | kUiVisualFlagSizeDirty);

        if (hooks.set_frame != nullptr) {
            hooks.set_frame(*sprite, def.raw_2c, 0u, hooks.user_data);
        } else {
            set_sprite_frame(*sprite, def.raw_2c, 0u);
        }
        sprite->anim_start_frame = def.raw_2c;
        sprite->anim_end_frame = def.raw_30;
        sprite->anim_rate = def.anim_rate;
    } else {
        const float u0 = bits_to_float(def.raw_24);
        const float v0 = bits_to_float(def.raw_28);
        const float u1 = bits_to_float(def.raw_2c);
        const float v1 = bits_to_float(def.raw_30);

        if (sprite->u0 != u0 || sprite->v0 != v0) {
            sprite->flags |= kUiVisualFlagUv0Dirty;
        }
        std::memcpy(&sprite->u0, &def.raw_24, sizeof(sprite->u0));
        std::memcpy(&sprite->v0, &def.raw_28, sizeof(sprite->v0));

        if (sprite->u1 != u1 || sprite->v1 != v1) {
            sprite->flags |= kUiVisualFlagUv1Dirty;
        }
        std::memcpy(&sprite->u1, &def.raw_2c, sizeof(sprite->u1));
        std::memcpy(&sprite->v1, &def.raw_30, sizeof(sprite->v1));

        const std::uint8_t uv_nonempty = (u0 != u1) ? 1u : 0u;
        if (hooks.update_flag_bitmap != nullptr) {
            hooks.update_flag_bitmap(sprite, uv_nonempty, hooks.user_data);
        }

        const float abs_dv = std::fabs(v1 - v0);
        const float abs_du = std::fabs(u1 - u0);
        sprite->size_x = abs_du;
        sprite->flags |= kUiVisualFlagSizeDirty;
        sprite->size_y = abs_dv;
    }

    if (def.flag_21 != 0u) {
        sprite->flag_e3 = 1u;
    }

    if (sprite != nullptr) {
        if (hooks.release_visual != nullptr) {
            hooks.release_visual(sprite, hooks.user_data);
        } else {
            release_ref_object(sprite, hooks.destroy_base, hooks.user_data);
        }
    }
}

void item_set_colour(UiItem& item, const float* value) {
    std::memcpy(item.colour, value, sizeof(item.colour));

    for (UiOwnedRecord* entry = item.records.begin; entry != item.records.end; ++entry) {
        auto* const visual = static_cast<UiVisual*>(entry->object);
        if (visual == nullptr) {
            continue;
        }

        if (visual->use_vertex_colours != 0u) {
            const std::ptrdiff_t count = visual->vertices_end - visual->vertices_begin;
            if (count > 0) {
                const std::uint32_t packed =
                    (pack_vertex_colour_channel(value[0]) << 24u) |
                    (pack_vertex_colour_channel(value[1]) << 16u) |
                    (pack_vertex_colour_channel(value[2]) << 8u) |
                    pack_vertex_colour_channel(value[3]);
                for (std::ptrdiff_t i = 0; i < count; ++i) {
                    visual->vertices_begin[i].packed_colour = packed;
                }
            }
        } else {
            set_visual_colour(*visual, value);
        }
    }
}

namespace {

inline void release_ui_item_ref(UiItem* item, const UiItemRefHooks& hooks) {
    if (item == nullptr) {
        return;
    }
    --item->word_04;
    if (item->word_04 == 0u && hooks.destroy_item != nullptr) {
        hooks.destroy_item(item, 1u, hooks.user_data);
    }
}

inline void retain_pool_handle(const UiHandle& handle, const UiSpriteHandleHooks& hooks) {
    if (handle.value < 0 || hooks.get_pool == nullptr) {
        return;
    }
    UiResourcePool* const pool = hooks.get_pool(hooks.user_data);
    if (pool == nullptr || pool->handle_to_dense == nullptr || pool->records == nullptr) {
        return;
    }
    const std::int32_t dense = static_cast<std::int32_t>(pool->handle_to_dense[handle.value]);
    ++pool->records[dense].references;
}

inline void release_pool_handle(const UiHandle& handle, const UiSpriteHandleHooks& hooks) {
    if (handle.value < 0 || hooks.get_pool == nullptr) {
        return;
    }
    UiResourcePool* const pool = hooks.get_pool(hooks.user_data);
    if (pool == nullptr || pool->handle_to_dense == nullptr || pool->records == nullptr) {
        return;
    }
    const std::int32_t dense = static_cast<std::int32_t>(pool->handle_to_dense[handle.value]);
    --pool->records[dense].references;
    if (pool->records[dense].references == 0u && hooks.remove_handle != nullptr) {
        UiResourcePool* const remove_pool = hooks.get_pool(hooks.user_data);
        if (remove_pool != nullptr) {
            hooks.remove_handle(*remove_pool, handle.value, hooks.user_data);
        }
    }
}

template <typename SetterFn>
inline void assign_menu_item_handle(UiItem& item,
                                    const UiHandle& default_handle,
                                    std::uint8_t enabled,
                                    const UiMenuItemHooks& hooks,
                                    SetterFn&& apply_handle) {
    UiHandle temp{};
    if (enabled != 0u) {
        temp = default_handle;
        retain_pool_handle(temp, hooks.handle_hooks);
    } else if (hooks.init_empty_handle != nullptr) {
        temp = hooks.init_empty_handle("", hooks.user_data);
    } else {
        temp.value = -1;
    }

    apply_handle(item, temp);
    release_pool_handle(temp, hooks.handle_hooks);
}

} // namespace

UiItem** find_focused_item(UiItem& item,
                           UiItem** output,
                           const UiItemRefHooks& hooks) {
    if (output == nullptr) {
        return nullptr;
    }

    const bool selectable = ((item.flags >> 2u) & 1u) != 0u;
    if (item.state == kUiItemStateFocused ||
        (item.state == kUiItemStateMenuSelectable && selectable)) {
        *output = &item;
        ++item.word_04;
        return output;
    }

    UiItem* found = nullptr;
    for (UiItem** it = item.children_begin; it != item.children_end; ++it) {
        UiItem* child_found = nullptr;
        if (*it != nullptr) {
            find_focused_item(**it, &child_found, hooks);
        }
        if (child_found != nullptr) {
            found = child_found;
            ++found->word_04;
        }
        release_ui_item_ref(child_found, hooks);
        if (found != nullptr) {
            break;
        }
    }

    *output = found;
    if (found != nullptr) {
        ++found->word_04;
    }
    release_ui_item_ref(found, hooks);
    return output;
}

void screen_set_focus_id(UiScreen& screen,
                         std::uint32_t target_id,
                         const UiScreenFocusHooks& hooks) {
    if (screen.root_item != nullptr) {
        if (hooks.set_focus_id_override != nullptr) {
            hooks.set_focus_id_override(*screen.root_item, target_id, hooks.user_data);
        } else {
            set_focus_id(*screen.root_item, target_id, hooks.focus_hooks);
        }
    }

    UiItem* found = nullptr;
    UiItem** found_slot = &found;
    if (screen.root_item != nullptr) {
        if (hooks.find_focused_override != nullptr) {
            found_slot = hooks.find_focused_override(*screen.root_item, &found, hooks.user_data);
        } else {
            found_slot = find_focused_item(*screen.root_item, &found, hooks.ref_hooks);
        }
    }

    UiItem* const next_focus = (found_slot != nullptr) ? *found_slot : nullptr;
    if (screen.focused_item != next_focus) {
        release_ui_item_ref(screen.focused_item, hooks.ref_hooks);
        screen.focused_item = next_focus;
        if (next_focus != nullptr) {
            ++next_focus->word_04;
        }
    }

    release_ui_item_ref(found, hooks.ref_hooks);
}

void set_sprite_definition(UiItem& item,
                           const UiSpriteManager& manager,
                           std::uint32_t definition_index,
                           const UiSpriteSetDefinitionHooks& hooks) {
    const UiSpriteDefinition* const selected =
        (definition_index < manager.definition_count)
            ? (manager.definitions + definition_index)
            : manager.definitions;

    UiOwnedRecord* const first_record = item.records.begin;
    if (first_record == nullptr) {
        return;
    }

    auto* const sprite = static_cast<UiSprite*>(first_record->object);
    first_record->definition = selected;
    if (sprite == nullptr) {
        return;
    }

    if (hooks.retain_visual != nullptr) {
        hooks.retain_visual(sprite, hooks.user_data);
    } else {
        retain_ref_object(sprite, nullptr, nullptr);
    }

    if (hooks.apply_definition_override != nullptr) {
        hooks.apply_definition_override(*selected, sprite, hooks.user_data);
    } else {
        apply_sprite_definition(*selected, sprite, hooks.apply_hooks);
    }

    auto* const post_sprite = static_cast<UiSprite*>(first_record->object);
    const std::uint8_t enabled = static_cast<std::uint8_t>(item.flags & 1u);
    if (hooks.update_flag != nullptr) {
        hooks.update_flag(post_sprite, enabled, hooks.user_data);
    }
}

void item_set_as_menu_item(UiItem& item,
                           const UiSpriteManager& manager,
                           std::uint8_t enabled,
                           const UiMenuItemHooks& hooks) {
    const std::uint32_t low_bit = static_cast<std::uint32_t>(enabled & 1u);
    item.flags = (item.flags & ~kUiItemFlagFocusMask) | (low_bit << 1u) | (low_bit << 2u);

    assign_menu_item_handle(
        item,
        manager.default_handle_134,
        enabled,
        hooks,
        [&](UiItem& target, const UiHandle& handle) {
            if (hooks.set_handle_134_override != nullptr) {
                hooks.set_handle_134_override(target, handle, hooks.user_data);
            } else {
                set_item_handle_134(target, handle, hooks.handle_hooks);
            }
        });

    assign_menu_item_handle(
        item,
        manager.default_handle_138,
        enabled,
        hooks,
        [&](UiItem& target, const UiHandle& handle) {
            if (hooks.set_handle_138_override != nullptr) {
                hooks.set_handle_138_override(target, handle, hooks.user_data);
            } else {
                set_item_handle_138(target, handle, hooks.handle_hooks);
            }
        });

    assign_menu_item_handle(
        item,
        manager.default_handle_13c,
        enabled,
        hooks,
        [&](UiItem& target, const UiHandle& handle) {
            if (hooks.set_handle_13c_override != nullptr) {
                hooks.set_handle_13c_override(target, handle, hooks.user_data);
            } else {
                set_item_handle_13c(target, handle, hooks.handle_hooks);
            }
        });
}

const char* named_record_narrow_data(const UiNamedRecord& record) {
    return (record.name_capacity < kUiNamedRecordInlineCapacityThreshold)
               ? record.inline_buffer
               : record.heap_pointer;
}

void item_set_text(UiItem& item,
                   const char* text,
                   const UiItemTextSetterHooks& hooks) {
    UiItemTextLayoutParams params{};
    params.font_object = item.font_object;
    params.text = text;
    params.text_visual = item.text_visual;
    params.word_1c8 = item.text_word_1c8;
    params.position = AnchorCoordinates{item.result_x, item.result_y};
    params.word_1d0 = item.text_word_1d0;
    params.word_1d4 = item.text_word_1d4;
    params.float_1d8 = item.text_float_1d8;
    params.flag_1dc = item.text_flag_1dc;
    params.float_1e0 = item.text_float_1e0;
    params.flag_1de = item.text_flag_1de;

    AnchorCoordinates measured{};
    AnchorCoordinates* result = &measured;
    if (hooks.layout_text != nullptr) {
        result = hooks.layout_text(params, &measured, hooks.user_data);
    }
    if (result != nullptr) {
        std::memcpy(&item.width, &result->x, sizeof(item.width));
        std::memcpy(&item.height, &result->y, sizeof(item.height));
    }

    std::size_t length = 0u;
    if (text != nullptr && text[0] != '\0') {
        length = std::strlen(text);
    }

    if (hooks.assign_text != nullptr) {
        hooks.assign_text(item, text, length, hooks.user_data);
    } else if (text != nullptr) {
        item.text_cache.assign(text, length);
    } else {
        item.text_cache.clear();
    }
}

} // namespace rr::recovered::ui
