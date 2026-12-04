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

void set_sprite_handle_13c(UiSprite& sprite,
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
            hooks.assign_handle_override(sprite.handle_13c, source, hooks.user_data);
        } else {
            assign_handle_with_callbacks(sprite.handle_13c,
                                         source,
                                         hooks.get_pool,
                                         hooks.remove_handle,
                                         hooks.user_data);
        }
    } else if (sprite.handle_13c.value >= 0) {
        release_old_handle_if_nonnegative(
            sprite.handle_13c, hooks.get_pool, hooks.remove_handle, hooks.user_data);
        sprite.handle_13c.value = -1;
    }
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

} // namespace rr::recovered::ui
