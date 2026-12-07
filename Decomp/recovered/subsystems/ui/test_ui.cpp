#include "ui.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace {

using namespace rr::recovered::ui;

bool approx_equal(float a, float b, float eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}

std::uint32_t float_bits(float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

float make_float(std::uint32_t bits) {
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

struct VisualWithBase {
    UiVisual visual{};
    VirtualRefBase base{};
};

void init_visual_with_base(VisualWithBase& holder, std::ptrdiff_t* vbtable_storage) {
    vbtable_storage[0] = 0;
    vbtable_storage[1] = static_cast<std::ptrdiff_t>(
        reinterpret_cast<std::uint8_t*>(&holder.base) -
        reinterpret_cast<std::uint8_t*>(&holder.visual));
    holder.visual.vbtable = vbtable_storage;
}

// 1. ui-anchor-coordinates (source-2174)
void test_anchor_coordinates() {
    const float expected[9][2] = {
        {0.0f, 0.0f}, {0.5f, 0.0f}, {1.0f, 0.0f},
        {0.0f, 0.5f}, {0.5f, 0.5f}, {1.0f, 0.5f},
        {0.0f, 1.0f}, {0.5f, 1.0f}, {1.0f, 1.0f},
    };
    for (std::uint32_t i = 0; i < 9u; ++i) {
        UiItem item{};
        item.anchor = i;
        AnchorCoordinates out{-99.0f, -99.0f};
        AnchorCoordinates* ret = anchor_coordinates(item, &out);
        assert(ret == &out);
        assert(out.x == expected[i][0]);
        assert(out.y == expected[i][1]);
        assert(item.anchor == i);
    }

    const std::uint32_t out_of_range[] = {9u, 10u, 0x7fffffffu, 0x80000000u, 0xffffffffu};
    for (std::uint32_t anchor : out_of_range) {
        UiItem item{};
        item.anchor = anchor;
        AnchorCoordinates out{123.0f, 456.0f};
        AnchorCoordinates* ret = anchor_coordinates(item, &out);
        assert(ret == &out);
        assert(out.x == 0.0f && out.y == 0.0f);
    }
}

struct LayoutEnv {
    std::vector<float> cos_angles;
    std::vector<float> sin_angles;
    std::vector<VirtualRefBase*> destroyed_bases;
    std::vector<UiItem*> child_updates;
    bool use_fixed_trig = false;
    float fixed_cos = 1.0f;
    float fixed_sin = 0.0f;
    bool override_child_update = false;
};

float hook_cos(float angle, void* user_data) {
    auto* env = static_cast<LayoutEnv*>(user_data);
    env->cos_angles.push_back(angle);
    return env->use_fixed_trig ? env->fixed_cos : std::cos(angle);
}

float hook_sin(float angle, void* user_data) {
    auto* env = static_cast<LayoutEnv*>(user_data);
    env->sin_angles.push_back(angle);
    return env->use_fixed_trig ? env->fixed_sin : std::sin(angle);
}

void hook_destroy_base(VirtualRefBase* base, std::uint32_t flags, void* user_data) {
    auto* env = static_cast<LayoutEnv*>(user_data);
    assert(flags == 1u);
    env->destroyed_bases.push_back(base);
}

void hook_update_child(UiItem* child, void* user_data) {
    auto* env = static_cast<LayoutEnv*>(user_data);
    env->child_updates.push_back(child);
}

// 2. ui-update-layout (source-2189)
void test_update_layout() {
    // Case A: null parent, own anchor 4 (center) and visual records (null, unchanged, changed, zero refcount).
    {
        LayoutEnv env{};
        UiLayoutHooks hooks{
            &hook_cos, &hook_sin, nullptr, nullptr, &hook_destroy_base, nullptr, &env};

        VisualWithBase vis_unchanged{};
        std::ptrdiff_t vb_unchanged[2]{};
        init_visual_with_base(vis_unchanged, vb_unchanged);
        vis_unchanged.base.ref_count = 2u;
        vis_unchanged.visual.x = 12.0f;
        vis_unchanged.visual.y = 24.0f;
        vis_unchanged.visual.flags = 0u;

        VisualWithBase vis_changed{};
        std::ptrdiff_t vb_changed[2]{};
        init_visual_with_base(vis_changed, vb_changed);
        vis_changed.base.ref_count = 0u; // ++ -> 1, -- -> 0 => triggers destroy_base
        vis_changed.visual.x = 0.0f;
        vis_changed.visual.y = 0.0f;

        UiOwnedRecord records[3]{};
        records[0].object = nullptr;
        records[1].object = &vis_unchanged.visual;
        set_record_offsets(records[1], 2.0f, 4.0f);
        records[2].object = &vis_changed.visual;
        set_record_offsets(records[2], -3.0f, 5.0f);

        UiItem child{};
        child.x = 1.0f;
        child.y = 2.0f;
        child.width = 4.0f;
        child.height = 6.0f;
        child.anchor = 8u; // (1, 1)

        UiItem* children[1] = {&child};

        UiItem item{};
        item.x = 10.0f;
        item.y = 20.0f;
        item.width = 6.0f;
        item.height = 8.0f;
        item.anchor = 4u; // (0.5, 0.5) -> ax=3, ay=4 -> result=(7, 16), result+a=(10, 20)
        item.records.begin = records;
        item.records.end = records + 3;
        item.records.capacity_end = records + 3;
        item.children_begin = children;
        item.children_end = children + 1;
        item.children_capacity_end = children + 1;

        update_layout(item, hooks);
        assert(approx_equal(item.result_x, 7.0f));
        assert(approx_equal(item.result_y, 16.0f));

        // Unchanged visual: layout flag 0x2000 set, dirty bit 1 NOT set, ref_count restored to 2.
        assert(vis_unchanged.visual.anchor == 4u);
        assert(vis_unchanged.visual.flags == kUiVisualFlagLayoutUpdated);
        assert(vis_unchanged.base.ref_count == 2u);

        // Changed visual: layout flag 0x2000 | dirty bit 1 set, ref_count reached 0 -> destroy_base called.
        assert(vis_changed.visual.anchor == 4u);
        assert(approx_equal(vis_changed.visual.x, 7.0f));
        assert(approx_equal(vis_changed.visual.y, 25.0f));
        assert(vis_changed.visual.flags == (kUiVisualFlagLayoutUpdated | kUiVisualFlagPositionDirty));
        assert(env.destroyed_bases.size() == 1 && env.destroyed_bases[0] == &vis_changed.base);

        // Child was recursively updated using default recursion (since update_child == nullptr).
        assert(approx_equal(child.result_x, -3.0f));
        assert(approx_equal(child.result_y, -4.0f));
    }

    // Case B: parent & grandparent transform flag (0x400), signed zero & NaN sign-bit flip, hook update_child.
    {
        LayoutEnv env{};
        env.use_fixed_trig = true;
        env.fixed_cos = 0.0f;
        env.fixed_sin = 1.0f; // 90 deg test
        UiLayoutHooks hooks{
            &hook_cos, &hook_sin, nullptr, nullptr, nullptr, &hook_update_child, &env};

        UiItem gp{};
        gp.scale_x = 2.0f;
        gp.scale_y = 3.0f;
        gp.rotation = make_float(0x80000000u); // -0.0f -> flipped to +0.0f

        UiItem parent{};
        parent.parent = &gp;
        parent.result_x = 100.0f;
        parent.result_y = 200.0f;
        parent.width = 20.0f;
        parent.height = 40.0f;
        parent.anchor = 8u; // (1,1) -> px=120, py=240
        parent.scale_x = 5.0f;
        parent.scale_y = 5.0f;
        parent.rotation = 99.0f;

        UiItem child{};
        child.parent = &parent;
        child.x = 4.0f;
        child.y = 5.0f;
        child.width = 10.0f;
        child.height = 10.0f;
        child.anchor = 0u;
        child.flags = kUiItemFlagUseGrandparentTransform;

        UiItem grandchild{};
        UiItem* children[1] = {&grandchild};
        child.children_begin = children;
        child.children_end = children + 1;

        update_layout(child, hooks);
        assert(env.cos_angles.size() == 1 && float_bits(env.cos_angles[0]) == 0x00000000u);
        assert(env.sin_angles.size() == 1 && float_bits(env.sin_angles[0]) == 0x00000000u);
        // tx = 2 * 4 = 8, ty = 3 * 5 = 15; c=0, s=1 => dx = 15 - 4 = 11, dy = -8 - 5 = -13
        // origin_x = 4 + 120 = 124, origin_y = 5 + 240 = 245; result = (135, 232)
        assert(approx_equal(child.result_x, 135.0f));
        assert(approx_equal(child.result_y, 232.0f));
        assert(env.child_updates.size() == 1 && env.child_updates[0] == &grandchild);

        // Grandparent flag with null grandparent skips transform.
        parent.parent = nullptr;
        env.cos_angles.clear();
        update_layout(child, hooks);
        assert(env.cos_angles.empty());
        assert(approx_equal(child.result_x, 124.0f));
        assert(approx_equal(child.result_y, 245.0f));

        // Quiet NaN sign bit is XORed when passing to cos/sin.
        parent.parent = &gp;
        gp.rotation = make_float(0x7fc01234u);
        update_layout(child, hooks);
        assert(env.cos_angles.size() == 1 && float_bits(env.cos_angles[0]) == 0xffc01234u);
    }
}

// 3. ui-sprite-set-frame (source-2172)
void test_set_sprite_frame() {
    UiSprite sprite{};
    sprite.frame = 3u;
    sprite.columns = 4u;
    sprite.frame_width = 0.25f;
    sprite.frame_height = 0.5f;
    sprite.origin_u = 0.125f;
    sprite.origin_v = 0.25f;
    sprite.u0 = 9.0f;

    // Unchanged frame with force=0: complete no-op.
    set_sprite_frame(sprite, 3u, 0u);
    assert(sprite.u0 == 9.0f);
    assert(sprite.flags == 0u);

    // Unchanged frame with force=1: recomputes frame 3 (row 0, col 3).
    set_sprite_frame(sprite, 3u, 1u);
    assert(approx_equal(sprite.u0, 0.75f + 0.125f));
    assert(approx_equal(sprite.v0, 0.0f + 0.25f));
    assert(approx_equal(sprite.u1, 1.0f + 0.125f));
    assert(approx_equal(sprite.v1, 0.5f + 0.25f));
    assert((sprite.flags & kUiVisualFlagFrameDirty) != 0u);

    // Sentinel 0xffffffff sets (0,0)-(1,1) even if columns == 0.
    sprite.columns = 0u;
    sprite.flags = 0x10u;
    set_sprite_frame(sprite, 0xffffffffu, 0u);
    assert(sprite.frame == 0xffffffffu);
    assert(sprite.u0 == 0.0f && sprite.v0 == 0.0f && sprite.u1 == 1.0f && sprite.v1 == 1.0f);
    assert(sprite.flags == (0x10u | kUiVisualFlagFrameDirty));

    // Negative origin_u or NaN origin_u skips origin addition; -0.0f is >= 0.0f.
    sprite.columns = 2u;
    sprite.origin_u = make_float(0x80000000u); // -0.0f >= 0.0f
    sprite.origin_v = 0.1f;
    set_sprite_frame(sprite, 2u, 0u); // row 1, col 0
    assert(approx_equal(sprite.v0, 0.6f));
    assert(approx_equal(sprite.v1, 1.1f));

    sprite.origin_u = -0.001f;
    set_sprite_frame(sprite, 1u, 0u); // row 0, col 1
    assert(approx_equal(sprite.u0, 0.25f));
    assert(approx_equal(sprite.v0, 0.0f));

    sprite.origin_u = std::numeric_limits<float>::quiet_NaN();
    set_sprite_frame(sprite, 0u, 0u);
    assert(approx_equal(sprite.u0, 0.0f));
    assert(approx_equal(sprite.v0, 0.0f));

    // High-bit signed conversion (0x80000000u as signed -> -2147483648.0f).
    sprite.columns = 1u;
    sprite.frame_width = 1.0f;
    sprite.frame_height = 1.0f;
    sprite.origin_u = -1.0f;
    set_sprite_frame(sprite, 0x80000000u, 0u);
    assert(sprite.v0 < 0.0f);
}

struct FocusEnv {
    std::vector<UiItem*> calls;
    std::int32_t last_a = 0;
    std::int32_t last_b = 0;
};

void hook_set_focus(UiItem* item, std::int32_t arg1, std::int32_t arg2, void* user_data) {
    auto* env = static_cast<FocusEnv*>(user_data);
    env->calls.push_back(item);
    env->last_a = arg1;
    env->last_b = arg2;
}

// 4. ui-item-set-focus-id (source-1620)
void test_set_focus_id() {
    FocusEnv env{};
    UiFocusHooks hooks{&hook_set_focus, &env};

    UiItem grandchild{};
    grandchild.id = 42u;
    grandchild.flags = 6u;

    UiItem pruned_child{};
    pruned_child.id = 99u;
    pruned_child.flags = 2u; // missing bit 2
    pruned_child.alternate_eligible = 0u;
    UiItem* pruned_children[1] = {&grandchild};
    pruned_child.children_begin = pruned_children;
    pruned_child.children_end = pruned_children + 1;

    UiItem alt_child{};
    alt_child.id = 42u;
    alt_child.flags = 0u;
    alt_child.alternate_eligible = 1u;

    UiItem second_match{};
    second_match.id = 42u;
    second_match.flags = 6u;

    UiItem* root_children[3] = {&pruned_child, &alt_child, &second_match};
    UiItem root{};
    root.id = 1u;
    root.flags = 0x0eu; // (0x0e & 6) == 6
    root.children_begin = root_children;
    root.children_end = root_children + 3;

    // Pruned subtree skipped, alt_child matches first, second_match not called.
    assert(set_focus_id(root, 42u, hooks));
    assert(env.calls.size() == 1 && env.calls[0] == &alt_child);
    assert(env.last_a == 1 && env.last_b == -1);

    // State == 3 returns true without calling set_focus.
    env.calls.clear();
    alt_child.state = 3u;
    assert(set_focus_id(root, 42u, hooks));
    assert(env.calls.empty());

    // Absent ID returns false.
    assert(!set_focus_id(root, 777u, hooks));
}

struct ScaleEnv {
    std::vector<UiItem*> notified;
    UiItem* dynamic_owner = nullptr;
    UiItem* extra_child = nullptr;
    UiItem* expanded_children[2]{};
};

void hook_slot_74(UiItem* item, void* user_data) {
    auto* env = static_cast<ScaleEnv*>(user_data);
    env->notified.push_back(item);
    if (item == env->dynamic_owner && env->extra_child != nullptr) {
        env->expanded_children[0] = env->dynamic_owner->children_begin[0];
        env->expanded_children[1] = env->extra_child;
        env->dynamic_owner->children_begin = env->expanded_children;
        env->dynamic_owner->children_end = env->expanded_children + 2;
        env->extra_child = nullptr;
    }
}

// 5. item-set-scale (source-1716)
void test_item_set_scale() {
    ScaleEnv env{};
    UiScaleHooks hooks{&hook_slot_74, &env};

    UiVisual vis_same{};
    vis_same.scale_x = 12.0f; // base 2 * scale 3 * factor 2 = 12
    vis_same.scale_y = 30.0f; // base 5 * scale 2 * factor 3 = 30
    vis_same.flags = 0x4u;

    UiVisual vis_changed{};
    vis_changed.scale_x = 0.0f;
    vis_changed.scale_y = 0.0f;

    UiOwnedRecord records[3]{};
    records[0].object = nullptr;
    records[1].object = &vis_same;
    records[2].object = &vis_changed;

    UiItem child1{};
    UiItem child2{};
    UiItem* initial_children[1] = {&child1};

    UiItem item{};
    item.base_x = 2.0f;
    item.base_y = 5.0f;
    item.factor_x = 2.0f;
    item.factor_y = 3.0f;
    item.records.begin = records;
    item.records.end = records + 3;
    item.children_begin = initial_children;
    item.children_end = initial_children + 1;

    // Self callback runs before children_begin is loaded; verify normal child + dynamic append.
    const float incoming[2] = {3.0f, 2.0f};
    item_set_scale(item, incoming, hooks);
    assert(item.scale_x == 3.0f && item.scale_y == 2.0f);
    assert(vis_same.flags == 0x4u);
    assert(vis_changed.scale_x == 12.0f && vis_changed.scale_y == 30.0f);
    assert(vis_changed.flags == kUiVisualFlagScaleDirty);
    assert(env.notified.size() == 2 && env.notified[0] == &item && env.notified[1] == &child1);

    // Aliasing: values == &item.scale_x, plus dynamic children_end growth during child1 callback.
    env.notified.clear();
    env.dynamic_owner = &item;
    env.extra_child = &child2;
    item.scale_x = 4.0f;
    item.scale_y = 5.0f;
    item_set_scale(item, &item.scale_x, hooks);
    assert(item.scale_x == 4.0f && item.scale_y == 5.0f);
    assert(vis_changed.scale_x == 16.0f && vis_changed.scale_y == 75.0f);
    // child_begin was loaded before child1 ran; child1 rewrote children_begin/children_end,
    // so only initial_children[0] was read while child_end moved past it? Wait: if child1 moved
    // children_begin to a different buffer, child still points to initial_children! Test mutating
    // children_end in-place on the same array as the original guarantees:
    env.notified.clear();
    env.dynamic_owner = nullptr;
    env.extra_child = nullptr;
    UiItem* shared_buf[2] = {&child1, &child2};
    item.children_begin = shared_buf;
    item.children_end = shared_buf + 1;
    // Grow children_end in place during child1's callback:
    struct InPlaceEnv {
        UiItem* owner;
        UiItem** end_after;
        std::vector<UiItem*> order;
    } inplace{&item, shared_buf + 2, {}};
    UiScaleHooks inplace_hooks{
        [](UiItem* target, void* ud) {
            auto* st = static_cast<InPlaceEnv*>(ud);
            st->order.push_back(target);
            if (target == st->owner->children_begin[0]) {
                st->owner->children_end = st->end_after;
            }
        },
        &inplace};
    item_set_scale(item, &item.scale_x, inplace_hooks);
    assert(inplace.order.size() == 3);
    assert(inplace.order[0] == &item);
    assert(inplace.order[1] == &child1);
    assert(inplace.order[2] == &child2);
}

// 6. visual-colour-set (source-1586)
void test_set_visual_colour() {
    UiVisual vis{};
    vis.colour[0] = 0.0f;
    vis.colour[1] = 0.25f;
    vis.colour[2] = 0.5f;
    vis.colour[3] = 1.0f;

    // Equal (+0.0f == -0.0f) -> no write, flags untouched.
    const float same[4] = {make_float(0x80000000u), 0.25f, 0.5f, 1.0f};
    set_visual_colour(vis, same);
    assert(float_bits(vis.colour[0]) == 0u);
    assert(vis.flags == 0u);

    // Component 3 difference copies all 4 and sets 0x100.
    const float diff[4] = {0.1f, 0.25f, 0.5f, 0.75f};
    set_visual_colour(vis, diff);
    assert(vis.colour[0] == 0.1f && vis.colour[3] == 0.75f);
    assert(vis.flags == kUiVisualFlagColourDirty);

    // Quiet NaN triggers copy and flag.
    vis.flags = 0u;
    const float nan_col[4] = {0.1f, 0.25f, std::numeric_limits<float>::quiet_NaN(), 0.75f};
    set_visual_colour(vis, nan_col);
    assert(std::isnan(vis.colour[2]));
    assert(vis.flags == kUiVisualFlagColourDirty);
}

struct TextColourEnv {
    std::vector<std::string> order;
    const float* last_colour = nullptr;
};

void hook_set_base_colour(UiItem& item, const float* colour, void* user_data) {
    auto* env = static_cast<TextColourEnv*>(user_data);
    env->order.push_back("base");
    env->last_colour = colour;
    for (int i = 0; i < 4; ++i) {
        item.colour[i] = colour[i];
    }
}

// 7. text-colour-forward (source-1591)
void test_forward_text_colour() {
    TextColourEnv env{};
    UiTextColourHooks hooks{&hook_set_base_colour, nullptr, &env};

    const float c1[4] = {0.2f, 0.4f, 0.6f, 0.8f};
    UiItem skipped{};
    skipped.state = 3u;
    skipped.text_visual = nullptr; // must not be dereferenced when state == 3
    forward_text_colour(skipped, c1, hooks);
    assert(env.order.size() == 1 && env.order[0] == "base");
    assert(skipped.colour[0] == 0.2f && skipped.colour[3] == 0.8f);

    UiVisual vis{};
    UiItem active{};
    active.state = 1u;
    active.text_visual = &vis;
    forward_text_colour(active, c1, hooks);
    assert(vis.colour[0] == 0.2f && vis.colour[3] == 0.8f);
    assert(vis.flags == kUiVisualFlagColourDirty);
}

struct PoolEnv {
    UiResourcePool pool{};
    std::vector<std::int16_t> h2d;
    std::vector<UiPoolRecord> records;
    std::vector<char> arena;
    int get_pool_calls = 0;
    std::vector<std::int32_t> removed;
    std::vector<UiVisual*> marked_chain;
    UiHandle* mutate_dst_on_remove = nullptr;
    UiHandle* mutate_src_on_remove = nullptr;
    std::int32_t new_dst_on_remove = -1;
    std::int32_t new_src_on_remove = -1;
};

UiResourcePool* hook_get_pool(void* user_data) {
    auto* env = static_cast<PoolEnv*>(user_data);
    ++env->get_pool_calls;
    return &env->pool;
}

void hook_remove_handle(UiResourcePool&, std::int32_t handle, void* user_data) {
    auto* env = static_cast<PoolEnv*>(user_data);
    env->removed.push_back(handle);
    if (env->mutate_dst_on_remove != nullptr) {
        env->mutate_dst_on_remove->value = env->new_dst_on_remove;
    }
    if (env->mutate_src_on_remove != nullptr) {
        env->mutate_src_on_remove->value = env->new_src_on_remove;
    }
}

const char* hook_get_arena_base(void* user_data) {
    auto* env = static_cast<PoolEnv*>(user_data);
    return env->arena.data();
}

void hook_mark_chain(UiVisual* visual, void* user_data) {
    auto* env = static_cast<PoolEnv*>(user_data);
    env->marked_chain.push_back(visual);
}

void setup_pool_env(PoolEnv& env) {
    env.h2d = {1, 0, 2};
    env.records = {
        {0u, 1u},          // handle 1 -> dense 0 (empty name at arena+4+0)
        {1u, 2u},          // handle 0 -> dense 1 (nonempty name at arena+4+1)
        {6u, 0u},          // handle 2 -> dense 2 (wraps 0 -> 0xffffffff on decrement)
    };
    // arena + 4: offset 0 = "", offset 1 = "tex\0", offset 6 = "ok\0"
    const char raw[] = {'X', 'X', 'X', 'X', '\0', 't', 'e', 'x', '\0', '\0', 'o', 'k', '\0'};
    env.arena.assign(raw, raw + sizeof(raw));
    env.pool.handle_to_dense = env.h2d.data();
    env.pool.records = env.records.data();
}

// 8. ui-handle-assign (source-1899)
void test_assign_handle() {
    PoolEnv env{};
    setup_pool_env(env);
    UiResourceHooks hooks{&hook_get_pool, &hook_remove_handle, &env};

    // Equal handles -> no pool calls.
    UiHandle h{-1};
    UiHandle src{-1};
    UiHandle& ret = assign_handle(h, src, hooks);
    assert(&ret == &h && h.value == -1 && env.get_pool_calls == 0);

    // Negative -> handle 0 (refs 2 -> 3).
    src.value = 0;
    assign_handle(h, src, hooks);
    assert(h.value == 0 && env.records[1].references == 3u && env.get_pool_calls == 1);

    // Handle 1 (refs 1 -> 0 -> remove) -> handle 0, with source mutated inside remove_handle!
    h.value = 1;
    src.value = 0;
    env.get_pool_calls = 0;
    env.mutate_src_on_remove = &src;
    env.new_src_on_remove = 2; // reloaded after remove_handle
    assign_handle(h, src, hooks);
    assert(env.removed.size() == 1 && env.removed[0] == 1);
    assert(env.get_pool_calls == 3); // decrement, reload for remove, increment new
    assert(h.value == 2 && env.records[2].references == 1u);

    // Wraparound: handle 2 with refs=0 decrements to 0xffffffff without remove.
    env.mutate_src_on_remove = nullptr;
    env.removed.clear();
    env.records[2].references = 0u;
    src.value = -5;
    assign_handle(h, src, hooks);
    assert(h.value == -5);
    assert(env.records[2].references == 0xffffffffu);
    assert(env.removed.empty());
}

// 9 & 10. ui-visual-handle-update-1c (source-1914) & ui-visual-handle-update (source-1915)
void test_visual_handle_updates() {
    PoolEnv env{};
    setup_pool_env(env);
    UiVisualHandleHooks hooks{&hook_get_pool, &hook_remove_handle, &hook_mark_chain, &env};

    UiVisual vis{};
    vis.handle_18.value = 1;
    vis.handle_1c.value = 0;

    // Equal handle still sets dirty bit 0x800 and calls mark_chain.
    update_visual_handle_18(vis, UiHandle{1}, hooks);
    assert(vis.flags == kUiVisualFlagHandle18Dirty);
    assert(env.marked_chain.size() == 1 && env.marked_chain[0] == &vis);
    assert(env.get_pool_calls == 0);

    // Update handle_18 from 1 (refs 1->0 remove) to 0 (refs 2->3).
    update_visual_handle_18(vis, UiHandle{0}, hooks);
    assert(vis.handle_18.value == 0);
    assert(vis.handle_1c.value == 0);
    assert(env.removed.size() == 1 && env.removed[0] == 1);
    assert(env.records[1].references == 3u);
    assert(env.marked_chain.size() == 2);

    // Update handle_1c from 0 (refs 3->2) to -1; sets bit 0x1000 without clearing 0x800.
    update_visual_handle_1c(vis, UiHandle{-1}, hooks);
    assert(vis.handle_1c.value == -1);
    assert(vis.handle_18.value == 0);
    assert(env.records[1].references == 2u);
    assert(vis.flags == (kUiVisualFlagHandle18Dirty | kUiVisualFlagHandle1cDirty));
    assert(env.marked_chain.size() == 3);
}

// 11. ui-sprite-set-handle-13c (source-2042)
void test_set_sprite_handle_13c() {
    PoolEnv env{};
    setup_pool_env(env);
    UiSpriteHandleHooks hooks{
        &hook_get_pool, &hook_remove_handle, &hook_get_arena_base, nullptr, &env};

    UiSprite sprite{};
    sprite.handle_13c.value = -2;

    // Negative source -> empty string, negative destination stays -2 (not overwritten with -1).
    set_sprite_handle_13c(sprite, UiHandle{-1}, hooks);
    assert(sprite.handle_13c.value == -2);

    // Nonempty source handle 0 ("tex") -> assigns handle 0 (refs 2->3).
    set_sprite_handle_13c(sprite, UiHandle{0}, hooks);
    assert(sprite.handle_13c.value == 0 && env.records[1].references == 3u);

    // Nonnegative source handle 1 resolving to "" -> decrements old 0 (refs 3->2) and sets -1.
    set_sprite_handle_13c(sprite, UiHandle{1}, hooks);
    assert(sprite.handle_13c.value == -1 && env.records[1].references == 2u);

    // Same handle 1 (empty name) -> releases 1 (refs 1->0 -> remove) and sets -1.
    sprite.handle_13c.value = 1;
    set_sprite_handle_13c(sprite, UiHandle{1}, hooks);
    assert(sprite.handle_13c.value == -1);
    assert(env.removed.size() == 1 && env.removed[0] == 1);
}

struct OwnedAppendEnv {
    std::vector<UiOwnedRecord> backing;
    UiOwnedRecord* expected_old_end = nullptr;
    int ensure_calls = 0;
};

void hook_ensure_owned_spare(UiOwnedRecords& records, UiOwnedRecord* old_end, void* user_data) {
    auto* env = static_cast<OwnedAppendEnv*>(user_data);
    ++env->ensure_calls;
    assert(old_end == env->expected_old_end);
    const std::size_t count = static_cast<std::size_t>(records.end - records.begin);
    std::vector<UiOwnedRecord> grown(count + 2u);
    for (std::size_t i = 0; i < count; ++i) {
        grown[i] = records.begin[i];
    }
    env->backing = std::move(grown);
    records.begin = env->backing.data();
    records.end = env->backing.data() + count;
    records.capacity_end = env->backing.data() + env->backing.size();
}

// 12. ui-owned-record-append (source-2075)
void test_append_owned_record() {
    struct TestObj {
        const std::ptrdiff_t* vbtable = nullptr;
        VirtualRefBase base{};
    } obj{};
    std::ptrdiff_t vb[2]{
        0,
        static_cast<std::ptrdiff_t>(reinterpret_cast<std::uint8_t*>(&obj.base) -
                                    reinterpret_cast<std::uint8_t*>(&obj))};
    obj.vbtable = vb;
    obj.base.ref_count = 0xffffffffu; // wraps to 0 on retain!

    OwnedAppendEnv env{};
    env.backing.resize(1);
    env.backing[0].object = &obj;
    env.backing[0].word4 = 0x11111111u;
    env.backing[0].word8 = 0x22222222u;
    env.backing[0].word12 = 0x33333333u;
    env.backing[0].flag16 = 0x7au;

    UiOwnedRecords records{
        env.backing.data(), env.backing.data() + 1, env.backing.data() + 1};
    env.expected_old_end = records.end;

    UiOwnedRecordHooks hooks{&hook_ensure_owned_spare, nullptr, &env};

    // Internal misaligned source pointing inside backing[0] -> snaps to index 0 across relocation.
    const auto* misaligned_internal = reinterpret_cast<const UiOwnedRecord*>(
        reinterpret_cast<const std::uint8_t*>(records.begin) + 3);
    append_owned_record(records, misaligned_internal, hooks);
    assert(env.ensure_calls == 1);
    assert(records.end - records.begin == 2);
    assert(records.begin[1].object == &obj);
    assert(records.begin[1].word4 == 0x11111111u);
    assert(records.begin[1].word8 == 0x22222222u);
    assert(records.begin[1].word12 == 0x33333333u);
    assert(records.begin[1].flag16 == 0x7au);
    assert(obj.base.ref_count == 0u);

    // External source into pre-tagged destination padding -> padding must remain untouched.
    records.end->padding[0] = 0xa5u;
    records.end->padding[1] = 0x5au;
    records.end->padding[2] = 0xc3u;
    UiOwnedRecord ext{};
    ext.object = nullptr;
    ext.word4 = 4u;
    ext.word8 = 8u;
    ext.word12 = 12u;
    ext.flag16 = 0x99u;
    ext.padding[0] = 0x11u;
    append_owned_record(records, &ext, hooks);
    assert(env.ensure_calls == 1);
    assert(records.begin[2].word4 == 4u && records.begin[2].flag16 == 0x99u);
    assert(records.begin[2].padding[0] == 0xa5u);
    assert(records.begin[2].padding[1] == 0x5au);
    assert(records.begin[2].padding[2] == 0xc3u);

    // Null end edge case: advances end by sizeof(UiOwnedRecord) without dereferencing null.
    UiOwnedRecords null_vec{nullptr, nullptr, nullptr};
    append_owned_record(null_vec, &ext, UiOwnedRecordHooks{});
    assert(reinterpret_cast<std::uintptr_t>(null_vec.end) == sizeof(UiOwnedRecord));
}

struct Record20Env {
    std::vector<std::uint32_t> reserved_capacities;
    std::vector<std::string> length_errors;
    bool advance_vector = false;
};

void hook_record20_length_error(const char* message, void* user_data) {
    auto* env = static_cast<Record20Env*>(user_data);
    env->length_errors.push_back(message);
}

void hook_record20_reserve(UiRecord20Vector& vec, std::uint32_t capacity, void* user_data) {
    auto* env = static_cast<Record20Env*>(user_data);
    env->reserved_capacities.push_back(capacity);
    if (env->advance_vector) {
        const std::uint32_t size =
            static_cast<std::uint32_t>(static_cast<std::int32_t>(vec.end - vec.begin) / 20);
        vec.begin = 0x10000000u;
        vec.end = vec.begin + size * 20u;
        vec.capacity_end = vec.begin + capacity * 20u;
    }
}

// 13. ui-record20-growth-44bd30 (source-2245)
void test_ensure_record20_spare() {
    Record20Env env{};
    UiRecord20ReserveHooks hooks{&hook_record20_length_error, &hook_record20_reserve, &env};

    // No-growth: positive spare >= 20, negative spare <= -20 (unsigned >= 1).
    UiRecord20Vector v_pos{0x1000u, 0x1000u, 0x1014u}; // +20 -> spare=1
    ensure_record20_spare(v_pos, 0x12345678u, hooks);
    UiRecord20Vector v_neg{0x1000u, 0x1028u, 0x1014u}; // -20 -> spare=-1 (0xffffffffu >= 1)
    ensure_record20_spare(v_neg, 0u, hooks);
    UiRecord20Vector v_min{0x1000u, 0x80001000u, 0x1000u}; // -0x80000000 -> negative spare
    ensure_record20_spare(v_min, 0u, hooks);
    assert(env.reserved_capacities.empty());

    // Sub-element delta [-19, +19] -> spare == 0 -> grows!
    for (std::int32_t delta = -19; delta <= 19; ++delta) {
        env.reserved_capacities.clear();
        UiRecord20Vector v{0x1000u, 0x1000u, static_cast<std::uint32_t>(0x1000 + delta)};
        ensure_record20_spare(v, 0u, hooks);
        assert(env.reserved_capacities.size() == 1 && env.reserved_capacities[0] == 1u);
    }

    // 1.5x growth progression: 0 -> 1 -> 2 -> 3 -> 4 -> 6 -> 9 -> 13 -> 19 -> 28.
    env.reserved_capacities.clear();
    env.advance_vector = true;
    UiRecord20Vector prog{};
    const std::uint32_t expected_caps[] = {1u, 2u, 3u, 4u, 6u, 9u, 13u, 19u, 28u};
    for (int step = 0; step < 20; ++step) {
        ensure_record20_spare(prog, static_cast<std::uint32_t>(step), hooks);
        prog.end += 20u;
    }
    assert(env.reserved_capacities.size() == 9);
    for (std::size_t i = 0; i < 9; ++i) {
        assert(env.reserved_capacities[i] == expected_caps[i]);
    }

    // Overflow clamp: negative signed capacity (capacity >= 0x80000000u) with spare == 0
    // triggers (kMaxRecord20Count - half < capacity) -> grown = 0 -> clamped to required.
    env.advance_vector = false;
    env.reserved_capacities.clear();
    UiRecord20Vector v_clamp{0x90000000u, 0x90000000u, 0x10000000u};
    // capacity_end - begin = 0x80000000u -> signed / 20 = -107374182 (unsigned 0xf999999au)
    // spare = capacity_end - end = 0x80000000u (Wait: that's spare != 0!).
    // Set end == capacity_end so spare == 0, while end - begin = 0x80000000u:
    v_clamp.end = 0x10000000u;
    v_clamp.capacity_end = 0x10000000u;
    // size = (0x80000000u)/20 = 0xf999999au, required = 0xf999999bu,
    // half = 0xf999999au >> 1 = 0x7ccccccdu, kMax - half < capacity => grown = 0 < required => required!
    ensure_record20_spare(v_clamp, 0u, hooks);
    assert(env.reserved_capacities.size() == 1);
    assert(env.reserved_capacities[0] == 0xf999999bu);
    assert(env.length_errors.empty());
}

// 14. sprite-record-release-range (source-2079)
void test_release_sprite_record_range() {
    struct OwnedObj {
        const std::ptrdiff_t* vbtable = nullptr;
        std::uint32_t gap[2]{};
        VirtualRefBase base{};
        std::uint32_t id = 0;
    };
    struct ReleaseEnv {
        OwnedObj objs[4]{};
        UiOwnedRecord recs[7]{};
        std::vector<std::uint32_t> events;
        bool mutate = false;
    };

    auto setup = [](ReleaseEnv& env, std::ptrdiff_t* vb, bool mutate) {
        vb[0] = 0;
        vb[1] = static_cast<std::ptrdiff_t>(
            reinterpret_cast<std::uint8_t*>(&env.objs[0].base) -
            reinterpret_cast<std::uint8_t*>(&env.objs[0]));
        env.mutate = mutate;
        for (std::uint32_t i = 0; i < 4u; ++i) {
            env.objs[i].vbtable = vb;
            env.objs[i].id = i;
            env.objs[i].base.ref_count = (i == 0u) ? 1u : (i == 1u ? 2u : (i == 2u ? 0u : 1u));
        }
        for (std::uint32_t i = 0; i < 7u; ++i) {
            env.recs[i].object = nullptr;
            env.recs[i].word4 = 0x45670000u + i;
            env.recs[i].word8 = 0x56780000u + i;
            env.recs[i].word12 = 0x67890000u + i;
            env.recs[i].flag16 = static_cast<std::uint8_t>(i);
        }
        env.recs[0].object = &env.objs[0];
        env.recs[1].object = &env.objs[1];
        env.recs[2].object = &env.objs[2];
        // recs[3].object is null
        env.recs[4].object = &env.objs[1];
        env.recs[5].object = &env.objs[3];
        env.recs[6].object = &env.objs[0];
    };

    auto on_destroy = [](VirtualRefBase* base, std::uint32_t flags, void* ud) {
        auto* e = static_cast<ReleaseEnv*>(ud);
        for (std::uint32_t i = 0; i < 4u; ++i) {
            if (&e->objs[i].base == base) {
                e->events.push_back(i);
                e->events.push_back(flags);
                e->events.push_back(base->ref_count);
                if (e->mutate && i == 0u) {
                    // Mutate later record before the loop reaches index 4!
                    e->recs[4].object = &e->objs[3];
                }
                break;
            }
        }
    };

    // Normal full range [0, 6): obj0 (1->0 destroy), obj1 (2->1->0 destroy), obj2 (0->0xffffffff wrap), obj3 (1->0 destroy).
    {
        ReleaseEnv env{};
        std::ptrdiff_t vb[2]{};
        setup(env, vb, false);
        release_sprite_record_range(env.recs, env.recs + 6, UiOwnedRecordReleaseHooks{on_destroy, &env});
        assert(env.events.size() == 9u);
        assert(env.events[0] == 0u && env.events[1] == 1u && env.events[2] == 0u);
        assert(env.events[3] == 1u && env.events[4] == 1u && env.events[5] == 0u);
        assert(env.events[6] == 3u && env.events[7] == 1u && env.events[8] == 0u);
        assert(env.objs[2].base.ref_count == 0xffffffffu);
        // Records remain untouched.
        assert(env.recs[0].object == &env.objs[0] && env.recs[0].word4 == 0x45670000u);
    }

    // Callback mutation case: obj0 destroy replaces recs[4] with obj3 -> obj1 stays at 1, obj3 wraps to 0xffffffff on recs[5].
    {
        ReleaseEnv env{};
        std::ptrdiff_t vb[2]{};
        setup(env, vb, true);
        release_sprite_record_range(env.recs, env.recs + 6, UiOwnedRecordReleaseHooks{on_destroy, &env});
        assert(env.events.size() == 6u);
        assert(env.events[0] == 0u && env.events[3] == 3u);
        assert(env.objs[1].base.ref_count == 1u);
        assert(env.objs[3].base.ref_count == 0xffffffffu);
    }

    // Empty / null range is a no-op.
    release_sprite_record_range(nullptr, nullptr, UiOwnedRecordReleaseHooks{on_destroy, nullptr});
}

// 15. sprite-record-copy-range (source-2080)
void test_copy_sprite_record_range() {
    struct PosObj {
        const std::ptrdiff_t* vbtable = nullptr;
        std::uint32_t pad = 0;
        VirtualRefBase base{};
    };
    struct NegObj {
        VirtualRefBase base{};
        const std::ptrdiff_t* vbtable = nullptr;
    };

    PosObj a{};
    std::ptrdiff_t vb_pos[2]{
        0,
        static_cast<std::ptrdiff_t>(reinterpret_cast<std::uint8_t*>(&a.base) -
                                    reinterpret_cast<std::uint8_t*>(&a))};
    a.vbtable = vb_pos;
    a.base.ref_count = 0xfffffffeu; // two retains wrap to 0!

    NegObj neg{};
    std::ptrdiff_t vb_neg[2]{
        0,
        static_cast<std::ptrdiff_t>(reinterpret_cast<std::uint8_t*>(&neg.base) -
                                    reinterpret_cast<std::uint8_t*>(&neg.vbtable))};
    neg.vbtable = vb_neg;
    neg.base.ref_count = 0xffffffffu; // one retain wraps to 0!

    UiOwnedRecord src[4]{};
    src[0] = {&a, 0x1111u, 0x2222u, 0x3333u, 0x80u, {1, 2, 3}};
    src[1] = {nullptr, 0x1112u, 0x2223u, 0x3334u, 0x81u, {4, 5, 6}};
    src[2] = {&neg.vbtable, 0x1113u, 0x2224u, 0x3335u, 0x82u, {7, 8, 9}};
    src[3] = {&a, 0x1114u, 0x2225u, 0x3336u, 0x83u, {10, 11, 12}};

    UiOwnedRecord dst[6]{};
    std::memset(static_cast<void*>(dst), 0xa5, sizeof(dst));
    UiOwnedRecord* res = copy_sprite_record_range(src, src + 4, dst + 1);
    assert(res == dst + 5);
    assert(a.base.ref_count == 0u);
    assert(neg.base.ref_count == 0u);
    for (int i = 0; i < 4; ++i) {
        assert(dst[1 + i].object == src[i].object);
        assert(dst[1 + i].word4 == src[i].word4);
        assert(dst[1 + i].word8 == src[i].word8);
        assert(dst[1 + i].word12 == src[i].word12);
        assert(dst[1 + i].flag16 == src[i].flag16);
        assert(dst[1 + i].padding[0] == 0xa5u && dst[1 + i].padding[1] == 0xa5u &&
               dst[1 + i].padding[2] == 0xa5u);
    }

    // Empty range & single-element null destination skip.
    assert(copy_sprite_record_range(nullptr, nullptr, nullptr) == nullptr);
    assert(copy_sprite_record_range(src, src, dst) == dst);
    a.base.ref_count = 10u;
    assert(reinterpret_cast<std::uintptr_t>(copy_sprite_record_range(src, src + 1, nullptr)) ==
           sizeof(UiOwnedRecord));
    assert(a.base.ref_count == 10u);

    // Self-copy still acquires one reference per non-null record.
    neg.base.ref_count = 20u;
    assert(copy_sprite_record_range(src, src + 4, src) == src + 4);
    assert(a.base.ref_count == 12u && neg.base.ref_count == 21u);
}

// 16. sprite-record-reserve-44bc30 (source-2084)
void test_reserve_sprite_records() {
    struct Obj {
        const std::ptrdiff_t* vbtable = nullptr;
        VirtualRefBase base{};
        std::uint32_t id = 0;
    };
    struct Env {
        UiOwnedRecord pool[8]{};
        bool fail_alloc = false;
        unsigned alloc_calls = 0;
        std::size_t last_bytes = 0;
        unsigned free_calls = 0;
        void* last_freed = nullptr;
        unsigned bad_alloc_calls = 0;
        unsigned destroy_calls = 0;
        std::uint32_t last_destroyed_id = 99u;
        Obj* objs = nullptr;
    };

    Obj objs[2]{};
    std::ptrdiff_t vb[2]{
        0,
        static_cast<std::ptrdiff_t>(reinterpret_cast<std::uint8_t*>(&objs[0].base) -
                                    reinterpret_cast<std::uint8_t*>(&objs[0]))};
    objs[0].vbtable = vb;
    objs[0].id = 0u;
    objs[1].vbtable = vb;
    objs[1].id = 1u;

    Env env{};
    env.objs = objs;
    UiSpriteRecordReserveHooks hooks{};
    hooks.user_data = &env;
    hooks.allocate = [](std::size_t bytes, void* ud) -> void* {
        auto* e = static_cast<Env*>(ud);
        ++e->alloc_calls;
        e->last_bytes = bytes;
        return e->fail_alloc ? nullptr : static_cast<void*>(e->pool);
    };
    hooks.deallocate = [](void* ptr, void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->free_calls;
        e->last_freed = ptr;
    };
    hooks.on_bad_alloc = [](void* ud) {
        ++static_cast<Env*>(ud)->bad_alloc_calls;
    };
    hooks.destroy_base = [](VirtualRefBase* base, std::uint32_t flags, void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(flags == 1u);
        ++e->destroy_calls;
        for (int i = 0; i < 2; ++i) {
            if (&e->objs[i].base == base) e->last_destroyed_id = e->objs[i].id;
        }
    };

    // Normal grow from 3 records -> capacity 5, preserving pool padding bytes and net-0 refcount delta (including wraparound).
    UiOwnedRecord old_recs[3]{};
    old_recs[0] = {&objs[0], 1u, 2u, 3u, 0x40u, {1, 1, 1}};
    old_recs[1] = {nullptr, 4u, 5u, 6u, 0x41u, {2, 2, 2}};
    old_recs[2] = {&objs[1], 7u, 8u, 9u, 0x42u, {3, 3, 3}};
    objs[0].base.ref_count = 0xffffffffu; // wraps +1 -> 0, then release old -> 0xffffffffu!
    objs[1].base.ref_count = 4u;
    std::memset(static_cast<void*>(env.pool), 0xa5, sizeof(env.pool));
    UiOwnedRecords vec{old_recs, old_recs + 3, old_recs + 3};
    assert(reserve_sprite_records(vec, 5u, hooks));
    assert(env.alloc_calls == 1u && env.last_bytes == 5u * sizeof(UiOwnedRecord));
    assert(env.free_calls == 1u && env.last_freed == old_recs);
    assert(env.bad_alloc_calls == 0u && env.destroy_calls == 0u);
    assert(vec.begin == env.pool && vec.end == env.pool + 3 && vec.capacity_end == env.pool + 5);
    assert(objs[0].base.ref_count == 0xffffffffu && objs[1].base.ref_count == 4u);
    assert(env.pool[0].padding[0] == 0xa5u && env.pool[2].word4 == 7u);

    // Reserve capacity 0 with 1 live record whose refcount is 1: skips null copy, releases & destroys old!
    objs[0].base.ref_count = 1u;
    UiOwnedRecord single[1] = {{&objs[0], 10u, 20u, 30u, 0x55u, {0, 0, 0}}};
    UiOwnedRecords vec0{single, single + 1, single + 1};
    assert(reserve_sprite_records(vec0, 0u, hooks));
    assert(env.destroy_calls == 1u && env.last_destroyed_id == 0u);
    assert(objs[0].base.ref_count == 0u);
    assert(vec0.begin == nullptr && vec0.capacity_end == nullptr);
    assert(reinterpret_cast<std::uintptr_t>(vec0.end) == sizeof(UiOwnedRecord));

    // Overflow (> kMaxRecord20Count) skips allocate and invokes on_bad_alloc, returning false.
    const unsigned prev_alloc = env.alloc_calls;
    assert(!reserve_sprite_records(vec, kMaxRecord20Count + 1u, hooks));
    assert(env.alloc_calls == prev_alloc && env.bad_alloc_calls == 1u);

    // Allocator returning null invokes on_bad_alloc and returns false.
    env.fail_alloc = true;
    assert(!reserve_sprite_records(vec, 2u, hooks));
    assert(env.bad_alloc_calls == 2u);
}

// 17. pointer-vector-ensure-spare-4428f0 (source-2062)
void test_ensure_pointer_vector_spare() {
    struct HostEnv {
        std::vector<std::uint32_t> caps;
        std::vector<std::string> errors;
    } henv{};

    UiContentVectorSpareHooks hhooks{};
    hhooks.user_data = &henv;
    hhooks.length_error = [](const char* msg, void* ud) {
        static_cast<HostEnv*>(ud)->errors.push_back(msg);
    };
    hhooks.reallocate = [](UiContentVector&, std::uint32_t cap, void* ud) {
        static_cast<HostEnv*>(ud)->caps.push_back(cap);
    };

    void* storage[32]{};
    for (unsigned cap = 0; cap <= 24u; ++cap) {
        for (unsigned count = 0; count <= cap; ++count) {
            henv.caps.clear();
            UiContentVector v{
                cap ? storage : nullptr,
                cap ? storage + count : nullptr,
                cap ? storage + cap : nullptr};
            ensure_content_vector_spare(v, nullptr, hhooks);
            if (count < cap) {
                assert(henv.caps.empty());
            } else {
                std::uint32_t expected = cap + (cap >> 1u);
                if (expected < count + 1u) expected = count + 1u;
                assert(henv.caps.size() == 1u && henv.caps[0] == expected);
            }
        }
    }
    // Allocated-empty (begin==end==capacity_end != nullptr) still grows to 1.
    henv.caps.clear();
    UiContentVector alloc_empty{storage, storage, storage};
    ensure_content_vector_spare(alloc_empty, nullptr, hhooks);
    assert(henv.caps.size() == 1u && henv.caps[0] == 1u);
    assert(henv.errors.empty());

    // Exact 32-bit SAR-by-2 edge cases.
    struct Env32 {
        std::vector<std::uint32_t> caps;
        std::vector<std::string> errors;
    } env32{};
    UiPointerVector32SpareHooks hooks32{};
    hooks32.user_data = &env32;
    hooks32.length_error = [](const char* msg, void* ud) {
        static_cast<Env32*>(ud)->errors.push_back(msg);
    };
    hooks32.reallocate = [](rr::recovered::VectorHeader32&, std::uint32_t cap, void* ud) {
        static_cast<Env32*>(ud)->caps.push_back(cap);
    };

    // Negative spare (-4 bytes -> SAR2 = 0xffffffffu >= 1u) -> no growth.
    rr::recovered::VectorHeader32 v_neg{0x1000u, 0x1008u, 0x1004u};
    ensure_pointer_vector32_spare(v_neg, 0u, hooks32);
    assert(env32.caps.empty() && env32.errors.empty());

    // Sub-slot positive delta (+3 bytes -> SAR2 = 0) -> grows to 1.
    rr::recovered::VectorHeader32 v_sub{0x1000u, 0x1000u, 0x1003u};
    ensure_pointer_vector32_spare(v_sub, 0u, hooks32);
    assert(env32.caps.size() == 1u && env32.caps[0] == 1u);

    // Max positive 32-bit difference: 0x7ffffffcu -> SAR2 = 0x1fffffffu -> 1.5x = 0x2ffffffeu.
    env32.caps.clear();
    rr::recovered::VectorHeader32 v_pos_big{0u, 0x7ffffffcu, 0x7ffffffcu};
    ensure_pointer_vector32_spare(v_pos_big, 0u, hooks32);
    assert(env32.caps.size() == 1u && env32.caps[0] == 0x2ffffffeu);
    assert(env32.errors.empty());

    // Host length_error path when size == kMaxPointerVectorCount and spare == 0.
    henv.caps.clear();
    henv.errors.clear();
    auto* const base_ptr = reinterpret_cast<void**>(static_cast<std::uintptr_t>(0x10000u));
    auto* const max_end = base_ptr + kMaxPointerVectorCount;
    UiContentVector v_host_max{base_ptr, max_end, max_end};
    ensure_content_vector_spare(v_host_max, nullptr, hhooks);
    assert(henv.caps.empty() && henv.errors.size() == 1u &&
           henv.errors[0] == kVectorTooLongMessage);

    // Negative signed size (end - begin = 0x80000000u -> SAR2 = 0xe0000000u, spare = 0):
    // kMax(0x3fffffff) - size(0xe0000000) wraps to 0x5fffffff >= 1, half = 0x70000000,
    // kMax - half < capacity => grown = 0 => clamped to minimum (0xe0000001u)!
    env32.caps.clear();
    rr::recovered::VectorHeader32 v_clamp{0x90000000u, 0x10000000u, 0x10000000u};
    ensure_pointer_vector32_spare(v_clamp, 0u, hooks32);
    assert(env32.caps.size() == 1u && env32.caps[0] == 0xe0000001u);
}

// 18. viewport-add-content (source-2006)
void test_viewport_add_content() {
    struct Item {
        const std::ptrdiff_t* vbtable = nullptr;
        std::uint32_t guard = 0;
        VirtualRefBase base{};
    };
    struct VpEnv {
        UiViewport* vp = nullptr;
        Item items[5]{};
        std::vector<void*> storage;
        unsigned service_calls = 0;
        std::size_t service_observed_count = 0;
        std::uint32_t service_observed_refs = 0;
        bool service_replaces_first = false;
        unsigned grow_calls = 0;
        std::uint32_t grow_observed_item0_refs = 0;
        unsigned destroy_calls = 0;
    };

    std::ptrdiff_t vb[2]{};
    auto setup_env = [&](VpEnv& env, UiViewport& vp, std::uint32_t flags, std::uint32_t item0_refs) {
        vb[0] = 0;
        vb[1] = static_cast<std::ptrdiff_t>(
            reinterpret_cast<std::uint8_t*>(&env.items[0].base) -
            reinterpret_cast<std::uint8_t*>(&env.items[0]));
        env.vp = &vp;
        for (int i = 0; i < 5; ++i) {
            env.items[i].vbtable = vb;
            env.items[i].guard = 0xabc00000u + static_cast<std::uint32_t>(i);
            env.items[i].base.ref_count = (i == 0) ? item0_refs : (10u + static_cast<std::uint32_t>(i));
        }
        vp.flags = flags;
        vp.content = {};
    };

    UiViewportHooks hooks{};
    hooks.notify_service = [](void* ud) {
        auto* e = static_cast<VpEnv*>(ud);
        ++e->service_calls;
        e->service_observed_count = static_cast<std::size_t>(e->vp->content.end - e->vp->content.begin);
        e->service_observed_refs = e->items[0].base.ref_count;
        if (e->service_replaces_first && e->vp->content.begin != e->vp->content.end) {
            e->vp->content.begin[0] = &e->items[4];
        }
    };
    hooks.grow = [](UiContentVector& vec, std::uint32_t extra, void* ud) {
        auto* e = static_cast<VpEnv*>(ud);
        assert(extra == 1u);
        ++e->grow_calls;
        e->grow_observed_item0_refs = e->items[0].base.ref_count;
        const std::size_t count = static_cast<std::size_t>(vec.end - vec.begin);
        const std::size_t cap = static_cast<std::size_t>(vec.capacity_end - vec.begin);
        std::size_t next_cap = cap + cap / 2u;
        if (next_cap < count + extra) next_cap = count + extra;
        std::vector<void*> next(next_cap, nullptr);
        for (std::size_t i = 0; i < count; ++i) next[i] = vec.begin[i];
        e->storage = std::move(next);
        vec.begin = e->storage.data();
        vec.end = e->storage.data() + count;
        vec.capacity_end = e->storage.data() + e->storage.size();
    };
    hooks.destroy_base = [](VirtualRefBase*, std::uint32_t flags, void* ud) {
        assert(flags == 1u);
        ++static_cast<VpEnv*>(ud)->destroy_calls;
    };

    // Insert item0 (grows from empty, temporary strong ref == 11 during grow, final ref == 11).
    {
        VpEnv env{};
        UiViewport vp{};
        setup_env(env, vp, 0x4000u, 10u);
        hooks.user_data = &env;

        viewport_add_content(vp, &env.items[0], hooks);
        assert(env.service_calls == 0u);
        assert(env.grow_calls == 1u && env.grow_observed_item0_refs == 11u);
        assert(vp.content.end - vp.content.begin == 1);
        assert(vp.content.begin[0] == &env.items[0]);
        assert(env.items[0].base.ref_count == 11u);

        // Duplicate insert is a no-op.
        viewport_add_content(vp, &env.items[0], hooks);
        assert(vp.content.end - vp.content.begin == 1 && env.items[0].base.ref_count == 11u);

        // Null pointer can be inserted once; second null is treated as duplicate!
        viewport_add_content(vp, nullptr, hooks);
        assert(vp.content.end - vp.content.begin == 2 && vp.content.begin[1] == nullptr);
        viewport_add_content(vp, nullptr, hooks);
        assert(vp.content.end - vp.content.begin == 2);
    }

    // Flag 0x1000 notifies service BEFORE duplicate check: replacing entry[0] with item4 suppresses adding item4!
    {
        VpEnv env{};
        UiViewport vp{};
        setup_env(env, vp, kUiViewportFlagNotifyService, 10u);
        env.storage = {&env.items[0], nullptr, nullptr};
        vp.content = {env.storage.data(), env.storage.data() + 1, env.storage.data() + 3};
        env.service_replaces_first = true;
        hooks.user_data = &env;

        viewport_add_content(vp, &env.items[4], hooks);
        assert(env.service_calls == 1u && env.service_observed_count == 1u &&
               env.service_observed_refs == 10u);
        assert(vp.content.end - vp.content.begin == 1);
        assert(env.items[4].base.ref_count == 14u); // duplicate suppressed after service mutation
    }

    // Wraparound refcount 0xffffffffu: temp retain->0, slot retain->1, temp release->0 triggers destroy_base!
    {
        VpEnv env{};
        UiViewport vp{};
        setup_env(env, vp, 0u, 0xffffffffu);
        hooks.user_data = &env;

        viewport_add_content(vp, &env.items[0], hooks);
        assert(env.destroy_calls == 1u);
        assert(env.items[0].base.ref_count == 0u);
        assert(vp.content.end - vp.content.begin == 1 && vp.content.begin[0] == &env.items[0]);
    }
}

struct HandlePoolEnv {
    std::int16_t handle_to_dense[4]{0, 1, 2, 3};
    UiPoolRecord records[4]{};
    UiResourcePool pool{};
    char arena[64]{};
    std::vector<std::int32_t> removed_handles;
};

UiResourcePool* handle_env_get_pool(void* user_data) {
    return &static_cast<HandlePoolEnv*>(user_data)->pool;
}

const char* handle_env_get_arena(void* user_data) {
    return static_cast<HandlePoolEnv*>(user_data)->arena;
}

void handle_env_remove(UiResourcePool&, std::int32_t handle, void* user_data) {
    static_cast<HandlePoolEnv*>(user_data)->removed_handles.push_back(handle);
}

void setup_handle_pool_env(HandlePoolEnv& env) {
    // arena + 4 + 0 = "", arena + 4 + 4 = "matA", arena + 4 + 12 = "matB"
    std::memset(env.arena, 0, sizeof(env.arena));
    env.arena[4] = '\0';
    std::memcpy(env.arena + 8, "matA", 5);
    std::memcpy(env.arena + 16, "matB", 5);

    env.records[0] = UiPoolRecord{0u, 2u};  // empty name
    env.records[1] = UiPoolRecord{4u, 1u};  // "matA"
    env.records[2] = UiPoolRecord{12u, 3u}; // "matB"
    env.pool.handle_to_dense = env.handle_to_dense;
    env.pool.records = env.records;
}

// 19 & 20. ui_sprite_set_handle_134 / ui_sprite_set_handle_138 (VAs 0x41f7e0, 0x41f880)
void test_set_sprite_handles_134_138() {
    HandlePoolEnv env{};
    setup_handle_pool_env(env);
    UiSpriteHandleHooks hooks{};
    hooks.get_pool = &handle_env_get_pool;
    hooks.remove_handle = &handle_env_remove;
    hooks.get_arena_base = &handle_env_get_arena;
    hooks.user_data = &env;

    UiSprite sprite{};
    sprite.handle_134.value = -1;
    sprite.handle_138.value = -1;

    // Assign nonempty "matA" (handle 1) to +0x134 and "matB" (handle 2) to +0x138.
    set_sprite_handle_134(sprite, UiHandle{1}, hooks);
    set_sprite_handle_138(sprite, UiHandle{2}, hooks);
    assert(sprite.handle_134.value == 1);
    assert(sprite.handle_138.value == 2);
    assert(env.records[1].references == 2u);
    assert(env.records[2].references == 4u);

    // Assigning empty-named handle (0) releases +0x134 and sets -1; negative source releases +0x138.
    env.records[1].references = 1u; // decrement hits 0 -> remove_handle(1)
    set_sprite_handle_134(sprite, UiHandle{0}, hooks);
    assert(sprite.handle_134.value == -1);
    assert(env.records[1].references == 0u);
    assert(env.removed_handles.size() == 1u && env.removed_handles[0] == 1);

    set_sprite_handle_138(sprite, UiHandle{-1}, hooks);
    assert(sprite.handle_138.value == -1);
    assert(env.records[2].references == 3u);
    assert(env.removed_handles.size() == 1u);

    // Repeating empty clear on already -1 handle is a no-op.
    set_sprite_handle_134(sprite, UiHandle{-1}, hooks);
    assert(sprite.handle_134.value == -1 && env.removed_handles.size() == 1u);

    // UiItem variants update +0x134/+0x138/+0x13c identically.
    UiItem item{};
    item.handle_134.value = -1;
    item.handle_138.value = -1;
    item.handle_13c.value = -1;
    set_item_handle_134(item, UiHandle{2}, hooks);
    set_item_handle_138(item, UiHandle{2}, hooks);
    set_item_handle_13c(item, UiHandle{2}, hooks);
    assert(item.handle_134.value == 2 && item.handle_138.value == 2 && item.handle_13c.value == 2);
    assert(env.records[2].references == 6u);
}

struct PropertyEnv {
    std::vector<int> order;
    std::vector<std::uint32_t> observed_refs;
    std::vector<void*> observed_owners;
    std::vector<VirtualRefBase*> destroyed;
    bool clear_owner_in_slot50 = false;
    bool release_in_slot4c = true;
};

void prop_slot_50(UiItem* item, void* user_data) {
    auto* env = static_cast<PropertyEnv*>(user_data);
    env->order.push_back(50);
    auto* holder = reinterpret_cast<VisualWithBase*>(item->owner_1c);
    env->observed_refs.push_back(holder->base.ref_count);
    if (env->clear_owner_in_slot50) {
        item->owner_1c = nullptr;
    }
}

void prop_slot_74(UiItem*, void* user_data) {
    static_cast<PropertyEnv*>(user_data)->order.push_back(74);
}

void prop_slot_4c(UiItem*, void* owner_1c, void* user_data) {
    auto* env = static_cast<PropertyEnv*>(user_data);
    env->order.push_back(49); // 0x4c marker
    env->observed_owners.push_back(owner_1c);
    auto* holder = reinterpret_cast<VisualWithBase*>(owner_1c);
    env->observed_refs.push_back(holder->base.ref_count);
    if (env->release_in_slot4c) {
        --holder->base.ref_count; // callee releases its by-value smart-ptr copy
    }
}

void prop_destroy_base(VirtualRefBase* base, std::uint32_t flags, void* user_data) {
    assert(flags == 1u);
    static_cast<PropertyEnv*>(user_data)->destroyed.push_back(base);
}

// 21. ui_sprite_update_property (VA 0x4482b0)
void test_update_item_property() {
    // Unchanged anchor: immediate return, no calls.
    {
        PropertyEnv env{};
        UiItemPropertyHooks hooks{&prop_slot_50, &prop_slot_74, &prop_slot_4c, nullptr, &prop_destroy_base, &env};
        UiItem item{};
        item.anchor = 4u;
        update_item_property(item, 4u, hooks);
        assert(env.order.empty());
    }

    // Changed anchor with null owner_1c: only slot 0x74 runs.
    {
        PropertyEnv env{};
        UiItemPropertyHooks hooks{&prop_slot_50, &prop_slot_74, &prop_slot_4c, nullptr, &prop_destroy_base, &env};
        UiItem item{};
        item.anchor = 1u;
        item.owner_1c = nullptr;
        update_item_property(item, 5u, hooks);
        assert(item.anchor == 5u);
        assert(env.order.size() == 1u && env.order[0] == 74);
    }

    // Changed anchor with non-null owner_1c: retains before slot 0x50, calls 0x50->0x74->retain+0x4c->release,
    // even if slot 0x50 clears item.owner_1c, and triggers destroy_base when refcount drops to 0.
    {
        PropertyEnv env{};
        env.clear_owner_in_slot50 = true;
        env.release_in_slot4c = true;
        UiItemPropertyHooks hooks{&prop_slot_50, &prop_slot_74, &prop_slot_4c, nullptr, &prop_destroy_base, &env};

        VisualWithBase owner{};
        std::ptrdiff_t vb[2]{};
        init_visual_with_base(owner, vb);
        owner.base.ref_count = 0u; // ++ -> 1 in slot50, ++ -> 2 in slot4c (-- -> 1), final release -> 0 -> destroy!

        UiItem item{};
        item.anchor = 0u;
        item.owner_1c = &owner.visual;
        update_item_property(item, 3u, hooks);

        assert(item.anchor == 3u);
        assert(item.owner_1c == nullptr);
        assert(env.order.size() == 3u && env.order[0] == 50 && env.order[1] == 74 && env.order[2] == 49);
        assert(env.observed_refs.size() == 2u && env.observed_refs[0] == 1u && env.observed_refs[1] == 2u);
        assert(env.observed_owners.size() == 1u && env.observed_owners[0] == &owner.visual);
        assert(owner.base.ref_count == 0u);
        assert(env.destroyed.size() == 1u && env.destroyed[0] == &owner.base);
    }
}

struct ConstructObserveEnv {
    UiItem* item = nullptr;
    std::uint32_t observed_flags_during_reserve = 0;
    std::uint32_t observed_capacity_arg = 0;
};

bool construct_observe_reserve(UiOwnedRecords& records, std::uint32_t capacity, void* user_data) {
    auto* env = static_cast<ConstructObserveEnv*>(user_data);
    env->observed_flags_during_reserve = env->item->flags;
    env->observed_capacity_arg = capacity;
    return reserve_sprite_records(records, capacity);
}

// 22. ui_sprite_construct (VA 0x4431f0)
void test_construct_ui_item() {
    UiItem item{};
    item.flags = 0xabcd8500u; // upper 16 bits + bit 7 of byte +0x175 preserved
    item.alternate_eligible = 9u;
    item.button_id_40 = 77u;

    ConstructObserveEnv env{&item, 0u, 0u};
    UiItemConstructHooks hooks{};
    hooks.default_word_ec = 0x11223344u;
    hooks.default_word_f0 = 0x55667788u;
    hooks.reserve_records = &construct_observe_reserve;
    hooks.user_data = &env;

    UiItem* ret = construct_ui_item(item, 12.5f, -3.25f, 120.0f, 48.0f, 901u, 42u, hooks);
    assert(ret == &item);
    assert(env.observed_capacity_arg == 8u);
    assert(env.observed_flags_during_reserve == 0xabcd824fu);
    assert(item.flags == 0xabcd820fu);
    assert(item.vtable_address == kUiItemVtableAddress);
    assert(item.id == 901u && item.field_0c == 42u);
    assert(item.x == 12.5f && item.y == -3.25f);
    assert(item.result_x == 12.5f && item.result_y == -3.25f);
    assert(item.width == 120.0f && item.height == 48.0f);
    assert(item.anchor == 0u && item.word_3c == 1u && item.button_id_40 == 0u);
    assert(item.word_48 == 1u && item.word_4c == -1);
    for (int i = 0; i < 4; ++i) {
        assert(item.colour[i] == 1.0f && item.colour_64[i] == 1.0f);
        assert(item.colour_74[i] == 1.0f && item.colour_84[i] == 1.0f);
        assert(item.slot_9c[i] == -1);
    }
    assert(item.scale_x == 1.0f && item.scale_y == 1.0f);
    assert(item.scale_b4[0] == 1.0f && item.scale_b4[1] == 1.0f);
    assert(item.base_x == 1.0f && item.base_y == 1.0f);
    assert(item.factor_x == 1.0f && item.factor_y == 1.0f);
    assert(item.handle_134.value == -1 && item.handle_138.value == -1 && item.handle_13c.value == -1);
    assert(item.pair_158[0] == -1.0f && item.pair_158[1] == -1.0f && item.word_168 == -1);
    assert(item.word_ec == 0x11223344u && item.word_f0 == 0x55667788u);
    assert(item.alternate_eligible == 0u);
    assert(item.records.begin != nullptr && item.records.end == item.records.begin);
    assert(item.records.capacity_end - item.records.begin == 8);

    ::operator delete(item.records.begin);

    // Check bit 7 of byte +0x175 cleared when initially 0.
    UiItem item2{};
    item2.flags = 0x12347d00u;
    construct_ui_item(item2, 0.0f, 0.0f, 1.0f, 1.0f, 1u);
    assert(item2.flags == 0x1234020fu);
    ::operator delete(item2.records.begin);
}

// 23 & 24. ui_sprite_create (VA 0x422030) & ui_create_button_sprite (VA 0x4222c0)
void test_create_sprite_and_button_sprite() {
    HandlePoolEnv pool_env{};
    setup_handle_pool_env(pool_env);

    UiSpriteDefinition defs[2]{};
    defs[0].width = 64.0f;
    defs[0].height = 32.0f;
    defs[1].width = 200.0f;
    defs[1].height = 80.0f;

    UiSpriteManager mgr{};
    mgr.definitions = defs;
    mgr.definition_count = 2u;
    mgr.default_handle_134.value = 1; // "matA"
    mgr.default_handle_138.value = 2; // "matB"
    mgr.default_handle_13c.value = 0; // "" -> leaves -1

    PropertyEnv prop_env{};
    UiSpriteCreateHooks create_hooks{};
    create_hooks.construct_hooks.default_word_ec = 7u;
    create_hooks.construct_hooks.default_word_f0 = 8u;
    create_hooks.handle_hooks.get_pool = &handle_env_get_pool;
    create_hooks.handle_hooks.remove_handle = &handle_env_remove;
    create_hooks.handle_hooks.get_arena_base = &handle_env_get_arena;
    create_hooks.handle_hooks.user_data = &pool_env;
    create_hooks.property_hooks.notify_slot_74 = &prop_slot_74;
    create_hooks.property_hooks.user_data = &prop_env;

    // In-range definition index (1):
    AnchorCoordinates pos{15.0f, 25.0f};
    UiItem* sprite_item = create_sprite(mgr, 1u, &pos, 4u, 333u, create_hooks);
    assert(sprite_item != nullptr);
    assert(sprite_item->id == 333u);
    assert(sprite_item->x == 15.0f && sprite_item->y == 25.0f);
    assert(sprite_item->width == 200.0f && sprite_item->height == 80.0f);
    assert(sprite_item->anchor == 4u);
    assert(sprite_item->handle_134.value == 1 && sprite_item->handle_138.value == 2 &&
           sprite_item->handle_13c.value == -1);
    assert((sprite_item->flags & kUiItemFlagFocusMask) == 0u);
    assert((sprite_item->flags & 0xffu) == 0x09u); // 0x0f & ~0x06
    assert(sprite_item->records.end - sprite_item->records.begin == 1);
    assert(sprite_item->records.begin[0].object == nullptr);
    assert(sprite_item->records.begin[0].definition == &defs[1]);
    assert(prop_env.order.size() == 1u && prop_env.order[0] == 74);

    ::operator delete(sprite_item->records.begin);
    delete sprite_item;

    // Out-of-range definition index (99 >= 2) falls back to defs[0]; button sets focus bits 0x06 and button_id_40!
    UiButtonSpriteHooks btn_hooks{};
    btn_hooks.create_hooks = create_hooks;
    AnchorCoordinates btn_pos{30.0f, 40.0f};
    UiItem* btn = create_button_sprite(mgr, 99u, 444u, 0x12345678u, &btn_pos, 2u, btn_hooks);
    assert(btn != nullptr);
    assert(btn->id == 444u && btn->button_id_40 == 0x12345678u);
    assert(btn->width == 64.0f && btn->height == 32.0f);
    assert(btn->x == 30.0f && btn->y == 40.0f && btn->anchor == 2u);
    assert((btn->flags & kUiItemFlagFocusMask) == kUiItemFlagFocusMask);
    assert((btn->flags & 0xffu) == 0x0fu);
    assert(btn->records.begin[0].definition == &defs[0]);

    ::operator delete(btn->records.begin);
    delete btn;
}

struct ApplyEnv {
    int h18_calls = 0;
    int h1c_calls = 0;
    int sub_rect_calls = 0;
    float sub_min[2]{};
    float sub_max[2]{};
    bool sub_rect_updates_sprite_uv = false;
    int flag_bitmap_calls = 0;
    std::uint8_t last_flag_bitmap = 0xffu;
    std::vector<VirtualRefBase*> destroyed;
};

void apply_h18(UiVisual& vis, const UiHandle& src, void* user_data) {
    vis.handle_18 = src;
    vis.flags |= kUiVisualFlagHandle18Dirty;
    ++static_cast<ApplyEnv*>(user_data)->h18_calls;
}

void apply_h1c(UiVisual& vis, const UiHandle& src, void* user_data) {
    vis.handle_1c = src;
    vis.flags |= kUiVisualFlagHandle1cDirty;
    ++static_cast<ApplyEnv*>(user_data)->h1c_calls;
}

void apply_sub_rect(UiSprite* sprite, const float* min_uv, const float* max_uv, void* user_data) {
    auto* env = static_cast<ApplyEnv*>(user_data);
    ++env->sub_rect_calls;
    env->sub_min[0] = min_uv[0];
    env->sub_min[1] = min_uv[1];
    env->sub_max[0] = max_uv[0];
    env->sub_max[1] = max_uv[1];
    if (env->sub_rect_updates_sprite_uv) {
        sprite->origin_u = min_uv[0];
        sprite->origin_v = min_uv[1];
        sprite->max_u = max_uv[0];
        sprite->max_v = max_uv[1];
    }
}

void apply_flag_bitmap(UiSprite*, std::uint8_t enabled, void* user_data) {
    auto* env = static_cast<ApplyEnv*>(user_data);
    ++env->flag_bitmap_calls;
    env->last_flag_bitmap = enabled;
}

void apply_destroy_base(VirtualRefBase* base, std::uint32_t flags, void* user_data) {
    assert(flags == 1u);
    static_cast<ApplyEnv*>(user_data)->destroyed.push_back(base);
}

struct SpriteWithBase {
    UiSprite sprite{};
    VirtualRefBase base{};
};

void init_sprite_with_base(SpriteWithBase& holder, std::ptrdiff_t* vbtable_storage) {
    vbtable_storage[0] = 0;
    vbtable_storage[1] = static_cast<std::ptrdiff_t>(
        reinterpret_cast<std::uint8_t*>(&holder.base) -
        reinterpret_cast<std::uint8_t*>(&holder.sprite));
    holder.sprite.vbtable = vbtable_storage;
}

// 25. ui_sprite_definition_apply (VA 0x48b8f0)
void test_apply_sprite_definition() {
    // Case A: animated sheet with negative origin_u (-1.0f) and negative sub_rect_min[0] (skips sub_rect).
    {
        ApplyEnv env{};
        UiSpriteDefinitionApplyHooks hooks{};
        hooks.update_handle_18 = &apply_h18;
        hooks.update_handle_1c = &apply_h1c;
        hooks.set_sub_rect = &apply_sub_rect;
        hooks.destroy_base = &apply_destroy_base;
        hooks.user_data = &env;

        SpriteWithBase holder{};
        std::ptrdiff_t vb[2]{};
        init_sprite_with_base(holder, vb);
        holder.base.ref_count = 2u;
        holder.sprite.origin_u = -1.0f;
        holder.sprite.origin_v = -1.0f;
        holder.sprite.frame = 0xffffffffu;

        UiSpriteDefinition def{};
        def.handle_18.value = 5;
        def.handle_1c.value = 6;
        def.sub_rect_min[0] = -1.0f;
        set_definition_animated(def, 4u, 2u, 3u, 7u, 12.5f);
        def.flag_21 = 0u;

        apply_sprite_definition(def, &holder.sprite, hooks);
        assert(env.h18_calls == 1 && env.h1c_calls == 1 && env.sub_rect_calls == 0);
        assert(holder.sprite.handle_18.value == 5 && holder.sprite.handle_1c.value == 6);
        assert(holder.sprite.columns == 4u && holder.sprite.rows == 2u);
        assert(approx_equal(holder.sprite.frame_width, 0.25f));
        assert(approx_equal(holder.sprite.frame_height, 0.5f));
        assert(approx_equal(holder.sprite.size_x, 0.25f) && approx_equal(holder.sprite.size_y, 0.5f));
        assert(holder.sprite.frame == 3u);
        assert(holder.sprite.anim_start_frame == 3u && holder.sprite.anim_end_frame == 7u);
        assert(holder.sprite.anim_rate == 12.5f);
        assert(holder.sprite.flag_e3 == 0u);
        assert((holder.sprite.flags & (kUiVisualFlagFrameDirty | kUiVisualFlagSizeDirty)) ==
               (kUiVisualFlagFrameDirty | kUiVisualFlagSizeDirty));
        assert(holder.base.ref_count == 1u && env.destroyed.empty());
    }

    // Case B: animated sheet with sub_rect_min[0] >= 0.0f, flag_21 = 1, refcount drops to 0 -> destroy_base!
    {
        ApplyEnv env{};
        env.sub_rect_updates_sprite_uv = true;
        UiSpriteDefinitionApplyHooks hooks{};
        hooks.update_handle_18 = &apply_h18;
        hooks.update_handle_1c = &apply_h1c;
        hooks.set_sub_rect = &apply_sub_rect;
        hooks.destroy_base = &apply_destroy_base;
        hooks.user_data = &env;

        SpriteWithBase holder{};
        std::ptrdiff_t vb[2]{};
        init_sprite_with_base(holder, vb);
        holder.base.ref_count = 1u;
        holder.sprite.origin_u = -1.0f;
        holder.sprite.frame = 0xffffffffu;

        UiSpriteDefinition def{};
        def.sub_rect_min[0] = 0.2f;
        def.sub_rect_min[1] = 0.1f;
        def.sub_rect_max[0] = 0.8f;
        def.sub_rect_max[1] = 0.9f;
        set_definition_animated(def, 3u, 4u, 1u, 11u, 24.0f);
        def.flag_21 = 1u;

        apply_sprite_definition(def, &holder.sprite, hooks);
        assert(env.sub_rect_calls == 1);
        assert(approx_equal(holder.sprite.frame_width, 0.2f));
        assert(approx_equal(holder.sprite.frame_height, 0.2f));
        assert(holder.sprite.flag_e3 == 1u);
        assert(holder.base.ref_count == 0u && env.destroyed.size() == 1u && env.destroyed[0] == &holder.base);
    }

    // Case C: animated with NaN sub_rect_min[0] skips sub_rect; NaN origin_u uses [origin, max] branch (NaN).
    {
        ApplyEnv env{};
        UiSpriteDefinitionApplyHooks hooks{};
        hooks.update_handle_18 = &apply_h18;
        hooks.update_handle_1c = &apply_h1c;
        hooks.set_sub_rect = &apply_sub_rect;
        hooks.user_data = &env;

        SpriteWithBase holder{};
        std::ptrdiff_t vb[2]{};
        init_sprite_with_base(holder, vb);
        holder.base.ref_count = 2u;
        holder.sprite.origin_u = std::numeric_limits<float>::quiet_NaN();
        holder.sprite.origin_v = 0.0f;
        holder.sprite.max_u = 1.0f;
        holder.sprite.max_v = 0.5f;

        UiSpriteDefinition def{};
        def.sub_rect_min[0] = std::numeric_limits<float>::quiet_NaN();
        set_definition_animated(def, 2u, 2u, 0u, 3u, 1.0f);
        apply_sprite_definition(def, &holder.sprite, hooks);
        assert(env.sub_rect_calls == 0);
        assert(std::isnan(holder.sprite.frame_width));
        assert(approx_equal(holder.sprite.frame_height, 0.25f));
    }

    // Case D: static UV mode (unchanged u0/v0 vs changed u1/v1, reversed UV abs size, u0 == u1 vs u0 != u1).
    {
        ApplyEnv env{};
        UiSpriteDefinitionApplyHooks hooks{};
        hooks.update_handle_18 = &apply_h18;
        hooks.update_handle_1c = &apply_h1c;
        hooks.update_flag_bitmap = &apply_flag_bitmap;
        hooks.user_data = &env;

        SpriteWithBase holder{};
        std::ptrdiff_t vb[2]{};
        init_sprite_with_base(holder, vb);
        holder.base.ref_count = 3u;
        holder.sprite.u0 = 0.75f;
        holder.sprite.v0 = 0.80f;
        holder.sprite.u1 = 0.10f;
        holder.sprite.v1 = 0.10f;

        UiSpriteDefinition def{};
        set_definition_static_uv(def, 0.75f, 0.80f, 0.25f, 0.30f); // u0/v0 same, u1/v1 changed
        apply_sprite_definition(def, &holder.sprite, hooks);
        assert((holder.sprite.flags & kUiVisualFlagUv0Dirty) == 0u);
        assert((holder.sprite.flags & kUiVisualFlagUv1Dirty) != 0u);
        assert((holder.sprite.flags & kUiVisualFlagSizeDirty) != 0u);
        assert(env.flag_bitmap_calls == 1 && env.last_flag_bitmap == 1u);
        assert(approx_equal(holder.sprite.size_x, 0.50f));
        assert(approx_equal(holder.sprite.size_y, 0.50f));
        assert(holder.base.ref_count == 2u);

        // u0 == u1 passes enabled=0 to update_flag_bitmap.
        holder.sprite.flags = 0u;
        set_definition_static_uv(def, 0.5f, 0.2f, 0.5f, 0.9f);
        apply_sprite_definition(def, &holder.sprite, hooks);
        assert(env.flag_bitmap_calls == 2 && env.last_flag_bitmap == 0u);
        assert((holder.sprite.flags & (kUiVisualFlagUv0Dirty | kUiVisualFlagUv1Dirty | kUiVisualFlagSizeDirty)) ==
               (kUiVisualFlagUv0Dirty | kUiVisualFlagUv1Dirty | kUiVisualFlagSizeDirty));
        assert(approx_equal(holder.sprite.size_x, 0.0f) && approx_equal(holder.sprite.size_y, 0.7f));
    }
}

// 26. ui_item_set_colour (VA 0x448500)
void test_item_set_colour() {
    // Empty records list copies item.colour bit-for-bit.
    {
        UiItem item{};
        const float col[4] = {-0.0f, 0.25f, 0.5f, 1.0f};
        item_set_colour(item, col);
        assert(float_bits(item.colour[0]) == 0x80000000u);
        assert(item.colour[1] == 0.25f && item.colour[2] == 0.5f && item.colour[3] == 1.0f);
    }

    // Mixed records: null, unchanged visual, changed visual, and vertex-colour visual (255.99f packing).
    {
        UiVisual vis_unchanged{};
        vis_unchanged.colour[0] = 1.0f;
        vis_unchanged.colour[1] = 0.5f;
        vis_unchanged.colour[2] = 0.9999f;
        vis_unchanged.colour[3] = 0.0f;
        vis_unchanged.flags = 0u;

        UiVisual vis_changed{};
        vis_changed.colour[0] = 0.0f;
        vis_changed.flags = 0x10u;

        UiVisualVertex36 verts[3]{};
        for (int i = 0; i < 3; ++i) {
            verts[i].prefix_words[0] = 0xaaaa0000u + static_cast<std::uint32_t>(i);
            verts[i].prefix_words[1] = 0xbbbb0000u + static_cast<std::uint32_t>(i);
            verts[i].packed_colour = 0xdeadbeefu;
            verts[i].suffix_words[0] = 0xcccc0000u + static_cast<std::uint32_t>(i);
            verts[i].suffix_words[5] = 0xdddd0000u + static_cast<std::uint32_t>(i);
        }

        UiVisual vis_vertex{};
        vis_vertex.use_vertex_colours = 1u;
        vis_vertex.vertices_begin = verts;
        vis_vertex.vertices_end = verts + 3;
        vis_vertex.flags = 0u;

        UiOwnedRecord recs[4]{};
        recs[0].object = nullptr;
        recs[1].object = &vis_unchanged;
        recs[2].object = &vis_changed;
        recs[3].object = &vis_vertex;

        UiItem item{};
        item.records = {recs, recs + 4, recs + 4};

        // 1.0f*255.99f -> 255 (0xff), 0.5f*255.99f -> 127 (0x7f),
        // 0.9999f*255.99f -> 255.9644 -> 255 (0xff; distinguishes 255.99f from 255.0f!),
        // 0.0f*255.99f -> 0 (0x00).
        const float col[4] = {1.0f, 0.5f, 0.9999f, 0.0f};
        item_set_colour(item, col);

        assert(vis_unchanged.flags == 0u);
        assert(vis_changed.flags == (0x10u | kUiVisualFlagColourDirty));
        assert(vis_changed.colour[0] == 1.0f && vis_changed.colour[1] == 0.5f &&
               vis_changed.colour[2] == 0.9999f && vis_changed.colour[3] == 0.0f);

        assert(vis_vertex.flags == 0u); // vertex path does not set visual flag 0x100
        for (int i = 0; i < 3; ++i) {
            assert(verts[i].packed_colour == 0xff7fff00u);
            assert(verts[i].prefix_words[0] == 0xaaaa0000u + static_cast<std::uint32_t>(i));
            assert(verts[i].prefix_words[1] == 0xbbbb0000u + static_cast<std::uint32_t>(i));
            assert(verts[i].suffix_words[0] == 0xcccc0000u + static_cast<std::uint32_t>(i));
            assert(verts[i].suffix_words[5] == 0xdddd0000u + static_cast<std::uint32_t>(i));
        }

        // NaN/Inf channel packs to 0x00 without UB (matching x86 cvttss2si 0x80000000 -> low byte 0x00).
        const float nan_col[4] = {
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(),
            0.25f,
            1.0f,
        };
        item_set_colour(item, nan_col);
        assert(verts[0].packed_colour == 0x00003fffu); // 0.25*255.99=63.9975 -> 63 (0x3f), 1.0 -> 0xff
    }
}

// 24. screen-find-focused-item (Decomp/native/screen_find_focused_item.S, VA 0x447e90)
void test_find_focused_item() {
    struct Env {
        std::vector<UiItem*> destroyed;
        std::vector<std::uint32_t> flags;
    } env{};
    UiItemRefHooks hooks{};
    hooks.user_data = &env;
    hooks.destroy_item = [](UiItem* item, std::uint32_t flags, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->destroyed.push_back(item);
        e->flags.push_back(flags);
    };

    // Direct match: state == 1 matches even when flags bit 2 is clear.
    {
        UiItem item{};
        item.state = kUiItemStateFocused;
        item.flags = 0u;
        item.word_04 = 2u;
        UiItem* out = nullptr;
        UiItem** ret = find_focused_item(item, &out, hooks);
        assert(ret == &out && out == &item);
        assert(item.word_04 == 3u);
        assert(env.destroyed.empty());
    }

    // Direct match: state == 2 matches iff flags bit 2 (0x04) is set.
    {
        UiItem selectable{};
        selectable.state = kUiItemStateMenuSelectable;
        selectable.flags = kUiItemFlagMenuSelectableMask;
        selectable.word_04 = 5u;
        UiItem* out = nullptr;
        find_focused_item(selectable, &out, hooks);
        assert(out == &selectable && selectable.word_04 == 6u);

        UiItem non_selectable{};
        non_selectable.state = kUiItemStateMenuSelectable;
        non_selectable.flags = 0x03u; // bit 2 clear
        non_selectable.word_04 = 5u;
        out = &selectable;
        find_focused_item(non_selectable, &out, hooks);
        assert(out == nullptr && non_selectable.word_04 == 5u);
    }

    // Recursive left-to-right DFS stops at first match; skips non-matching branch & later matches.
    {
        UiItem root{};
        UiItem branch_a{};
        UiItem leaf_a1{};
        UiItem leaf_a2{};
        UiItem branch_b{};
        UiItem leaf_b1{};

        root.state = 0u;
        root.flags = kUiItemFlagMenuSelectableMask; // state 0 does not match
        branch_a.state = kUiItemStateMenuSelectable;
        branch_a.flags = 0u; // bit 2 clear -> descend
        leaf_a1.state = 0u;
        leaf_a2.state = kUiItemStateMenuSelectable;
        leaf_a2.flags = kUiItemFlagMenuSelectableMask;
        leaf_a2.word_04 = 10u;
        branch_b.state = kUiItemStateFocused;
        branch_b.word_04 = 20u;
        leaf_b1.state = kUiItemStateFocused;
        leaf_b1.word_04 = 30u;

        UiItem* a_children[2] = {&leaf_a1, &leaf_a2};
        branch_a.children_begin = a_children;
        branch_a.children_end = a_children + 2;

        UiItem* b_children[1] = {&leaf_b1};
        branch_b.children_begin = b_children;
        branch_b.children_end = b_children + 1;

        UiItem* root_children[2] = {&branch_a, &branch_b};
        root.children_begin = root_children;
        root.children_end = root_children + 2;

        UiItem* out = nullptr;
        UiItem** ret = find_focused_item(root, &out, hooks);
        assert(ret == &out && out == &leaf_a2);
        assert(leaf_a2.word_04 == 11u);
        assert(branch_b.word_04 == 20u && leaf_b1.word_04 == 30u);
        assert(env.destroyed.empty());
    }

    // 32-bit unsigned refcount wraparound stays balanced (+1 net) across recursion.
    {
        UiItem root{};
        UiItem child{};
        child.state = kUiItemStateFocused;
        child.word_04 = 0xfffffffeu;
        UiItem* kids[1] = {&child};
        root.children_begin = kids;
        root.children_end = kids + 1;

        UiItem* out = nullptr;
        find_focused_item(root, &out, hooks);
        assert(out == &child && child.word_04 == 0xffffffffu);
        assert(env.destroyed.empty());
    }

    // Null output pointer guard.
    {
        UiItem item{};
        assert(find_focused_item(item, nullptr, hooks) == nullptr);
    }
}

// 25. screen-set-focus-id (Decomp/native/screen_set_focus_id.S, VA 0x48f580)
void test_screen_set_focus_id() {
    struct Env {
        std::vector<UiItem*> destroyed;
        std::vector<std::uint32_t> destroy_flags;
        std::vector<UiItem*> focused_callbacks;
        UiItem* item_a = nullptr;
        UiItem* item_b = nullptr;
    } env{};

    UiItem root{};
    UiItem item_a{};
    UiItem item_b{};
    item_a.id = 10u;
    item_a.flags = kUiItemFlagFocusMask;
    item_a.state = kUiItemStateFocused;
    item_a.word_04 = 1u; // held solely by screen.focused_item
    item_b.id = 20u;
    item_b.flags = kUiItemFlagFocusMask;
    item_b.state = 0u;
    item_b.word_04 = 2u;

    UiItem* kids[2] = {&item_a, &item_b};
    root.flags = kUiItemFlagFocusMask;
    root.children_begin = kids;
    root.children_end = kids + 2;
    env.item_a = &item_a;
    env.item_b = &item_b;

    UiScreen screen{};
    screen.root_item = &root;
    screen.focused_item = &item_a;

    UiScreenFocusHooks hooks{};
    hooks.focus_hooks.user_data = &env;
    hooks.focus_hooks.set_focus = [](UiItem* target,
                                     std::int32_t arg1,
                                     std::int32_t arg2,
                                     void* ud) {
        auto* e = static_cast<Env*>(ud);
        assert(arg1 == 1 && arg2 == -1);
        e->focused_callbacks.push_back(target);
        e->item_a->state = 0u;
        e->item_b->state = 0u;
        target->state = kUiItemStateFocused;
    };
    hooks.ref_hooks.user_data = &env;
    hooks.ref_hooks.destroy_item = [](UiItem* item, std::uint32_t flags, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->destroyed.push_back(item);
        e->destroy_flags.push_back(flags);
    };

    // Switch focus from item_a to item_b: item_a drops 1->0 (destroyed), item_b rises 2->3.
    screen_set_focus_id(screen, 20u, hooks);
    assert(env.focused_callbacks.size() == 1u && env.focused_callbacks[0] == &item_b);
    assert(screen.focused_item == &item_b);
    assert(item_a.word_04 == 0u);
    assert(item_b.word_04 == 3u);
    assert(env.destroyed.size() == 1u && env.destroyed[0] == &item_a && env.destroy_flags[0] == 1u);

    // Re-selecting already focused item_b leaves refcount unchanged (3) and does not destroy.
    screen_set_focus_id(screen, 20u, hooks);
    assert(screen.focused_item == &item_b);
    assert(item_b.word_04 == 3u);
    assert(env.destroyed.size() == 1u);

    // Selecting absent ID when no item is focused clears screen.focused_item and releases item_b.
    item_b.state = 0u;
    item_b.word_04 = 1u;
    screen_set_focus_id(screen, 999u, hooks);
    assert(screen.focused_item == nullptr);
    assert(item_b.word_04 == 0u);
    assert(env.destroyed.size() == 2u && env.destroyed[1] == &item_b && env.destroy_flags[1] == 1u);
}

// 26. ui-sprite-set-definition (Decomp/native/ui_sprite_set_definition.S, VA 0x448830)
void test_set_sprite_definition() {
    struct SpriteObj {
        UiSprite sprite{};
        VirtualRefBase base{};
    };
    struct Env {
        std::vector<std::string> events;
        UiSprite* flag_sprite = nullptr;
        std::uint8_t flag_value = 0xffu;
        UiSprite* replacement_sprite = nullptr;
        UiOwnedRecord* record_to_mutate = nullptr;
    } env{};

    UiSpriteDefinition defs[2]{};
    defs[0].handle_18.value = 10;
    defs[0].handle_1c.value = 11;
    set_definition_static_uv(defs[0], 0.0f, 0.0f, 0.5f, 0.5f);
    defs[1].handle_18.value = 20;
    defs[1].handle_1c.value = 21;
    defs[1].flag_21 = 1u;
    set_definition_static_uv(defs[1], 0.25f, 0.5f, 0.75f, 1.0f);

    UiSpriteManager mgr{};
    mgr.definitions = defs;
    mgr.definition_count = 2u;

    SpriteObj obj{};
    std::ptrdiff_t vb[2]{
        0,
        static_cast<std::ptrdiff_t>(reinterpret_cast<std::uint8_t*>(&obj.base) -
                                    reinterpret_cast<std::uint8_t*>(&obj.sprite))};
    obj.sprite.vbtable = vb;
    obj.base.ref_count = 3u;

    UiOwnedRecord rec{};
    rec.object = &obj.sprite;

    UiItem item{};
    item.flags = 0x01u;
    item.records = {&rec, &rec + 1, &rec + 1};

    UiSpriteSetDefinitionHooks hooks{};
    hooks.user_data = &env;
    hooks.apply_hooks.user_data = &env;
    hooks.apply_hooks.update_handle_18 = [](UiVisual& v, const UiHandle& h, void*) {
        v.handle_18 = h;
    };
    hooks.apply_hooks.update_handle_1c = [](UiVisual& v, const UiHandle& h, void*) {
        v.handle_1c = h;
    };
    hooks.apply_hooks.update_flag_bitmap = [](UiSprite*, std::uint8_t en, void* ud) {
        static_cast<Env*>(ud)->events.push_back(en ? "bitmap:1" : "bitmap:0");
    };
    hooks.update_flag = [](UiSprite* s, std::uint8_t enabled, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back(enabled ? "flag:1" : "flag:0");
        e->flag_sprite = s;
        e->flag_value = enabled;
    };

    // In-range index 1: applies defs[1], retains+releases sprite (net 0), invokes update_flag(sprite, 1).
    set_sprite_definition(item, mgr, 1u, hooks);
    assert(rec.definition == &defs[1]);
    assert(obj.base.ref_count == 3u);
    assert(obj.sprite.handle_18.value == 20 && obj.sprite.handle_1c.value == 21);
    assert(obj.sprite.u0 == 0.25f && obj.sprite.v0 == 0.5f &&
           obj.sprite.u1 == 0.75f && obj.sprite.v1 == 1.0f);
    assert(obj.sprite.flag_e3 == 1u);
    assert(env.flag_sprite == &obj.sprite && env.flag_value == 1u);
    assert(env.events.size() == 2u && env.events[0] == "bitmap:1" && env.events[1] == "flag:1");

    // Out-of-range index 99 clamps to defs[0]; item.flags bit 0 clear passes enabled == 0.
    env.events.clear();
    item.flags = 0xfeu;
    set_sprite_definition(item, mgr, 99u, hooks);
    assert(rec.definition == &defs[0]);
    assert(obj.base.ref_count == 3u);
    assert(obj.sprite.handle_18.value == 10 && obj.sprite.handle_1c.value == 11);
    assert(env.flag_sprite == &obj.sprite && env.flag_value == 0u);
    assert(env.events.size() == 2u && env.events[1] == "flag:0");

    // Null sprite pointer still updates rec.definition and skips apply/update_flag.
    env.events.clear();
    rec.object = nullptr;
    rec.definition = nullptr;
    set_sprite_definition(item, mgr, 1u, hooks);
    assert(rec.definition == &defs[1]);
    assert(env.events.empty());

    // Reloading first_record->object after apply_definition_override sees mutated pointer.
    SpriteObj obj2{};
    obj2.sprite.vbtable = vb;
    obj2.base.ref_count = 1u;
    rec.object = &obj.sprite;
    item.flags = 0x05u; // bit 0 set
    env.replacement_sprite = &obj2.sprite;
    env.record_to_mutate = &rec;
    hooks.apply_definition_override = [](const UiSpriteDefinition&, UiSprite* s, void* ud) {
        auto* e = static_cast<Env*>(ud);
        e->events.push_back("override");
        e->record_to_mutate->object = e->replacement_sprite;
        // Release the retain taken by set_sprite_definition to keep refcount balanced.
        auto* base = reinterpret_cast<VirtualRefBase*>(
            reinterpret_cast<std::uint8_t*>(s) + s->vbtable[1]);
        --base->ref_count;
    };
    set_sprite_definition(item, mgr, 0u, hooks);
    assert(obj.base.ref_count == 3u);
    assert(env.flag_sprite == &obj2.sprite && env.flag_value == 1u);
}

// 27. ui-item-set-as-menu-item (Decomp/native/ui_item_set_as_menu_item.S, VA 0x44b530)
void test_item_set_as_menu_item() {
    struct Env {
        UiResourcePool pool{};
        std::int16_t h2d[6]{0, 1, 2, 3, 4, 5};
        UiPoolRecord recs[6]{};
        char arena[64]{};
        std::vector<std::int32_t> removed;
        std::vector<std::string> init_texts;
        std::int32_t next_empty_handle = 3;
    } env{};

    std::memset(env.arena, 0, sizeof(env.arena));
    // Names at arena + 4 + name_offset:
    // rec 0: "matA" (offset 0 -> arena[4..8])
    // rec 1: "matB" (offset 8 -> arena[12..16])
    // rec 2: "matC" (offset 16 -> arena[20..24])
    // rec 3,4,5: "" (offset 32 -> arena[36] == '\0')
    std::memcpy(env.arena + 4, "matA", 5);
    std::memcpy(env.arena + 12, "matB", 5);
    std::memcpy(env.arena + 20, "matC", 5);
    env.recs[0] = {0u, 1u};
    env.recs[1] = {8u, 1u};
    env.recs[2] = {16u, 1u};
    env.recs[3] = {32u, 0u};
    env.recs[4] = {32u, 0u};
    env.recs[5] = {32u, 0u};
    env.pool.handle_to_dense = env.h2d;
    env.pool.records = env.recs;

    UiSpriteManager mgr{};
    mgr.default_handle_134.value = 0;
    mgr.default_handle_138.value = 1;
    mgr.default_handle_13c.value = 2;

    UiMenuItemHooks hooks{};
    hooks.user_data = &env;
    hooks.handle_hooks.user_data = &env;
    hooks.handle_hooks.get_pool = [](void* ud) -> UiResourcePool* {
        return &static_cast<Env*>(ud)->pool;
    };
    hooks.handle_hooks.get_arena_base = [](void* ud) -> const char* {
        return static_cast<Env*>(ud)->arena;
    };
    hooks.handle_hooks.remove_handle = [](UiResourcePool&, std::int32_t h, void* ud) {
        static_cast<Env*>(ud)->removed.push_back(h);
    };
    hooks.init_empty_handle = [](const char* empty_text, void* ud) -> UiHandle {
        auto* e = static_cast<Env*>(ud);
        e->init_texts.emplace_back(empty_text);
        const std::int32_t h = e->next_empty_handle++;
        ++e->recs[h].references;
        return UiHandle{h};
    };

    UiItem item{};
    item.flags = 0x123456f9u; // bits 1..2 clear, all other bits preserved

    // enabled == 1: sets bits 1..2, assigns handles 0/1/2 (+1 net ref each).
    item_set_as_menu_item(item, mgr, 1u, hooks);
    assert(item.flags == (0x123456f9u | kUiItemFlagFocusMask));
    assert(item.handle_134.value == 0 && item.handle_138.value == 1 && item.handle_13c.value == 2);
    assert(env.recs[0].references == 2u && env.recs[1].references == 2u && env.recs[2].references == 2u);
    assert(env.removed.empty());

    // enabled == 0: clears bits 1..2, invokes init_empty_handle("") 3 times, releases old handles 0/1/2
    // (dropping 2->1) and removes temporary empty handles 3/4/5 (dropping 1->0).
    item_set_as_menu_item(item, mgr, 0u, hooks);
    assert(item.flags == 0x123456f9u);
    assert(item.handle_134.value == -1 && item.handle_138.value == -1 && item.handle_13c.value == -1);
    assert(env.recs[0].references == 1u && env.recs[1].references == 1u && env.recs[2].references == 1u);
    assert(env.init_texts.size() == 3u && env.init_texts[0].empty() &&
           env.init_texts[1].empty() && env.init_texts[2].empty());
    assert(env.removed.size() == 3u && env.removed[0] == 3 &&
           env.removed[1] == 4 && env.removed[2] == 5);

    // enabled == 2 (even nonzero): clears bits 1..2 (low bit is 0), yet still assigns manager defaults!
    item.flags = 0x000000ffu;
    item_set_as_menu_item(item, mgr, 2u, hooks);
    assert(item.flags == (0x000000ffu & ~kUiItemFlagFocusMask));
    assert(item.handle_134.value == 0 && item.handle_138.value == 1 && item.handle_13c.value == 2);
    assert(env.recs[0].references == 2u && env.recs[1].references == 2u && env.recs[2].references == 2u);
}

// 28. named-record-narrow-data (Decomp/native/named_record_narrow_data.S, VA 0x44bf30)
void test_named_record_narrow_data() {
    const char* heap_text = "heap_allocated_narrow_name";
    UiNamedRecord rec{};
    std::memcpy(rec.inline_buffer, "inline_name", 12);
    rec.heap_pointer = heap_text;

    rec.name_capacity = 0u;
    assert(named_record_narrow_data(rec) == rec.inline_buffer);
    rec.name_capacity = 15u;
    assert(named_record_narrow_data(rec) == rec.inline_buffer);

    rec.name_capacity = 16u;
    assert(named_record_narrow_data(rec) == heap_text);
    rec.name_capacity = 31u;
    assert(named_record_narrow_data(rec) == heap_text);
    // Unsigned threshold check: 0xffffffffu >= 0x10u -> heap pointer.
    rec.name_capacity = 0xffffffffu;
    assert(named_record_narrow_data(rec) == heap_text);
}

// 29. ui-item-text-setter (Decomp/native/ui_item_text_setter.S, VA 0x450930)
void test_item_set_text() {
    struct Env {
        UiItemTextLayoutParams captured{};
        unsigned layout_calls = 0;
        unsigned assign_calls = 0;
        std::string assigned_text;
        std::size_t assigned_length = 999u;
        AnchorCoordinates custom_return{};
        bool use_custom_return = false;
    } env{};

    UiVisual text_vis{};
    int fake_font = 42;

    UiItem item{};
    item.result_x = 12.5f;
    item.result_y = -4.25f;
    item.text_visual = &text_vis;
    item.text_word_1c8 = 0x11223344u;
    item.font_object = &fake_font;
    item.text_word_1d0 = 0x55667788u;
    item.text_word_1d4 = 0x99aabbcdu;
    item.text_float_1d8 = 1.75f;
    item.text_flag_1dc = 1u;
    item.text_flag_1de = 3u;
    item.text_float_1e0 = 2.5f;

    UiItemTextSetterHooks hooks{};
    hooks.user_data = &env;
    hooks.layout_text = [](const UiItemTextLayoutParams& params,
                           AnchorCoordinates* out_size,
                           void* ud) -> AnchorCoordinates* {
        auto* e = static_cast<Env*>(ud);
        ++e->layout_calls;
        e->captured = params;
        if (e->use_custom_return) {
            return &e->custom_return;
        }
        out_size->x = 320.5f;
        out_size->y = 48.25f;
        return out_size;
    };

    // Default narrow cache update (no assign_text override).
    item_set_text(item, "Now Playing", hooks);
    assert(env.layout_calls == 1u);
    assert(env.captured.font_object == &fake_font);
    assert(std::strcmp(env.captured.text, "Now Playing") == 0);
    assert(env.captured.text_visual == &text_vis);
    assert(env.captured.word_1c8 == 0x11223344u);
    assert(env.captured.position.x == 12.5f && env.captured.position.y == -4.25f);
    assert(env.captured.word_1d0 == 0x55667788u && env.captured.word_1d4 == 0x99aabbcdu);
    assert(env.captured.float_1d8 == 1.75f && env.captured.flag_1dc == 1u);
    assert(env.captured.float_1e0 == 2.5f && env.captured.flag_1de == 3u);
    assert(item.width == 320.5f && item.height == 48.25f);
    assert(item.text_cache == "Now Playing");

    // Empty string + alternate returned AnchorCoordinates pointer preserving -0.0f bits.
    env.use_custom_return = true;
    env.custom_return.x = -0.0f;
    env.custom_return.y = 14.0f;
    hooks.assign_text = [](UiItem& target, const char* text, std::size_t len, void* ud) {
        auto* e = static_cast<Env*>(ud);
        ++e->assign_calls;
        e->assigned_length = len;
        e->assigned_text.assign(text, len);
        target.text_cache.assign(text, len);
    };
    item_set_text(item, "", hooks);
    assert(env.layout_calls == 2u);
    assert(float_bits(item.width) == 0x80000000u && item.height == 14.0f);
    assert(env.assign_calls == 1u && env.assigned_length == 0u && env.assigned_text.empty());
    assert(item.text_cache.empty());
}

} // namespace

int main() {
    test_anchor_coordinates();
    test_update_layout();
    test_set_sprite_frame();
    test_set_focus_id();
    test_item_set_scale();
    test_set_visual_colour();
    test_forward_text_colour();
    test_assign_handle();
    test_visual_handle_updates();
    test_set_sprite_handle_13c();
    test_append_owned_record();
    test_ensure_record20_spare();
    test_release_sprite_record_range();
    test_copy_sprite_record_range();
    test_reserve_sprite_records();
    test_ensure_pointer_vector_spare();
    test_viewport_add_content();
    test_set_sprite_handles_134_138();
    test_update_item_property();
    test_construct_ui_item();
    test_create_sprite_and_button_sprite();
    test_apply_sprite_definition();
    test_item_set_colour();
    test_find_focused_item();
    test_screen_set_focus_id();
    test_set_sprite_definition();
    test_item_set_as_menu_item();
    test_named_record_narrow_data();
    test_item_set_text();
    std::printf("PASS: test-ui (32 routines)\n");
    return 0;
}
