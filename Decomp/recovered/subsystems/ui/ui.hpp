#pragma once
// Consolidated Tier-3 behavioral recovery for Riff Racer UI subsystem:
// anchor coordinates, layout update, sprite frame/handle setters (+0x134/+0x138/+0x13c),
// item construction, sprite/button sprite creation, item property update,
// sprite definition apply/select, item menu-item & text setters, item colour
// propagation (vertex-packed + visual), item/screen focus lookup & update,
// item scale propagation, visual/text colour updates, handle assignment,
// visual handle updates, named-record narrow data accessor, owned 20-byte
// record append/copy/release/reserve, 20-byte record vector growth,
// pointer-vector spare growth, and viewport content insertion.
//
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace rr::recovered::ui {

// Verified 32-bit Game.exe field offsets (image base 0x400000).
inline constexpr std::uint32_t kUiItemVtableAddress = 0x9f9c44u;
inline constexpr std::uint32_t kUiItemIdOffset = 0x08u;
inline constexpr std::uint32_t kUiItemField0cOffset = 0x0cu;
inline constexpr std::uint32_t kUiItemStateOrKindOffset = 0x10u;
inline constexpr std::uint32_t kUiItemParentOffset = 0x18u;
inline constexpr std::uint32_t kUiItemOwner1cOffset = 0x1cu;
inline constexpr std::uint32_t kUiItemPosOffset = 0x20u;
inline constexpr std::uint32_t kUiItemResultPosOffset = 0x28u;
inline constexpr std::uint32_t kUiItemSizeOffset = 0x30u;
inline constexpr std::uint32_t kUiItemAnchorOffset = 0x38u;
inline constexpr std::uint32_t kUiItemButtonId40Offset = 0x40u;
inline constexpr std::uint32_t kUiItemColourOffset = 0x54u;
inline constexpr std::uint32_t kUiItemScaleOffset = 0xacu;
inline constexpr std::uint32_t kUiItemBaseScaleOffset = 0xc4u;
inline constexpr std::uint32_t kUiItemFactorScaleOffset = 0xe4u;
inline constexpr std::uint32_t kUiItemRotationOffset = 0xf4u;
inline constexpr std::uint32_t kUiItemHandle134Offset = 0x134u;
inline constexpr std::uint32_t kUiItemHandle138Offset = 0x138u;
inline constexpr std::uint32_t kUiItemHandle13cOffset = 0x13cu;
inline constexpr std::uint32_t kUiItemDirtyFlagsOffset = 0x170u;
inline constexpr std::uint32_t kUiItemFlagsOffset = 0x174u;
inline constexpr std::uint32_t kUiItemChildrenOffset = 0x178u;
inline constexpr std::uint32_t kUiItemRecordsOffset = 0x184u;
inline constexpr std::uint32_t kUiItemAlternateEligibleOffset = 0x190u;
inline constexpr std::uint32_t kUiItemTextCacheOffset = 0x194u;
inline constexpr std::uint32_t kUiItemTextVisualOffset = 0x1c4u;
inline constexpr std::uint32_t kUiItemTextWord1c8Offset = 0x1c8u;
inline constexpr std::uint32_t kUiItemFontObjectOffset = 0x1ccu;
inline constexpr std::uint32_t kUiItemTextWord1d0Offset = 0x1d0u;
inline constexpr std::uint32_t kUiItemTextWord1d4Offset = 0x1d4u;
inline constexpr std::uint32_t kUiItemTextFloat1d8Offset = 0x1d8u;
inline constexpr std::uint32_t kUiItemTextFlag1dcOffset = 0x1dcu;
inline constexpr std::uint32_t kUiItemTextFlag1deOffset = 0x1deu;
inline constexpr std::uint32_t kUiItemTextFloat1e0Offset = 0x1e0u;

inline constexpr std::uint32_t kUiScreenRootItemOffset = 0x0cu;
inline constexpr std::uint32_t kUiScreenFocusedItemOffset = 0x14u;

inline constexpr std::uint32_t kUiNamedRecordNarrowOffset = 0x08u;
inline constexpr std::uint32_t kUiNamedRecordCapacityOffset = 0x1cu;
inline constexpr std::uint32_t kUiNamedRecordInlineCapacityThreshold = 0x10u;

inline constexpr std::uint32_t kUiVisualNextOffset = 0x0cu;
inline constexpr std::uint32_t kUiVisualHandle18Offset = 0x18u;
inline constexpr std::uint32_t kUiVisualHandle1cOffset = 0x1cu;
inline constexpr std::uint32_t kUiVisualPosOffset = 0x68u;
inline constexpr std::uint32_t kUiVisualScaleOffset = 0x70u;
inline constexpr std::uint32_t kUiVisualSizeOffset = 0x78u;
inline constexpr std::uint32_t kUiVisualColourOffset = 0x90u;
inline constexpr std::uint32_t kUiVisualAnchorOffset = 0xb0u;
inline constexpr std::uint32_t kUiVisualFlagE3Offset = 0xe3u;
inline constexpr std::uint32_t kUiVisualVerticesOffset = 0x120u;
inline constexpr std::uint32_t kUiVisualUseVertexColoursOffset = 0x12cu;
inline constexpr std::uint32_t kUiVisualFlagsOffset = 0x170u;

inline constexpr std::uint32_t kUiSpriteUvOffset = 0x80u;
inline constexpr std::uint32_t kUiSpriteFrameSizeOffset = 0xfcu;
inline constexpr std::uint32_t kUiSpriteColumnsOffset = 0x104u;
inline constexpr std::uint32_t kUiSpriteRowsOffset = 0x108u;
inline constexpr std::uint32_t kUiSpriteFrameOffset = 0x10cu;
inline constexpr std::uint32_t kUiSpriteAnimStartOffset = 0x114u;
inline constexpr std::uint32_t kUiSpriteAnimEndOffset = 0x118u;
inline constexpr std::uint32_t kUiSpriteAnimRateOffset = 0x11cu;
inline constexpr std::uint32_t kUiSpriteHandle134Offset = 0x134u;
inline constexpr std::uint32_t kUiSpriteHandle138Offset = 0x138u;
inline constexpr std::uint32_t kUiSpriteHandle13cOffset = 0x13cu;
inline constexpr std::uint32_t kUiSpriteOriginUvOffset = 0x160u;
inline constexpr std::uint32_t kUiSpriteMaxUvOffset = 0x168u;

// Verified UI item / visual flags and constants.
inline constexpr std::uint32_t kUiVisualFlagPositionDirty = 0x0001u;
inline constexpr std::uint32_t kUiVisualFlagScaleDirty = 0x0008u;
inline constexpr std::uint32_t kUiVisualFlagSizeDirty = 0x0020u;
inline constexpr std::uint32_t kUiVisualFlagUv0Dirty = 0x0040u;
inline constexpr std::uint32_t kUiVisualFlagUv1Dirty = 0x0080u;
inline constexpr std::uint32_t kUiVisualFlagColourDirty = 0x0100u;
inline constexpr std::uint32_t kUiVisualFlagHandle18Dirty = 0x0800u;
inline constexpr std::uint32_t kUiVisualFlagHandle1cDirty = 0x1000u;
inline constexpr std::uint32_t kUiVisualFlagLayoutUpdated = 0x2000u;
inline constexpr std::uint32_t kUiVisualFlagFrameDirty = 0x8000u;

inline constexpr std::uint32_t kUiItemFlagFocusMask = 0x06u;
inline constexpr std::uint32_t kUiItemFlagMenuSelectableMask = 0x04u;
inline constexpr std::uint32_t kUiItemFlagUseGrandparentTransform = 0x400u;
inline constexpr std::uint32_t kUiItemConstructInitialFlagsLow = 0x4fu;
inline constexpr std::uint32_t kUiItemConstructFinalFlagsLow = 0x0fu;
inline constexpr std::uint32_t kUiItemConstructInitialRecordCapacity = 8u;
inline constexpr std::uint32_t kUiItemStateFocused = 1u;
inline constexpr std::uint32_t kUiItemStateMenuSelectable = 2u;
inline constexpr std::uint32_t kUiItemStateSkipFocusAndTextVisual = 3u;

inline constexpr std::uint32_t kUiVertex36Size = 36u;
inline constexpr std::uint32_t kUiSpriteDefinitionSize = 0x64u;
// Exact Game.exe .rdata VA 0xa067f0 constant (IEEE-754 0x437ffd71).
inline constexpr float kUiVertexColourScale = 255.99f;

inline constexpr std::uint32_t kRecord20Size = 20u;
inline constexpr std::uint32_t kMaxRecord20Count = 0x0cccccccu;
inline constexpr std::uint32_t kMaxPointerVectorCount = 0x3fffffffu;
inline constexpr const char* kVectorTooLongMessage = "vector<T> too long";

inline constexpr std::uint32_t kUiViewportFlagsOffset = 0x180u;
inline constexpr std::uint32_t kUiViewportContentOffset = 0x1b0u;
inline constexpr std::uint32_t kUiViewportFlagNotifyService = 0x1000u;

struct AnchorCoordinates {
    float x = 0.0f;
    float y = 0.0f;
};
static_assert(sizeof(AnchorCoordinates) == 8, "AnchorCoordinates size mismatch");

struct UiHandle {
    std::int32_t value = -1;
};
static_assert(sizeof(UiHandle) == 4, "UiHandle size mismatch");

struct UiPoolRecord {
    std::uint32_t name_offset = 0;
    std::uint32_t references = 0;
};
static_assert(sizeof(UiPoolRecord) == 8, "UiPoolRecord size mismatch");

struct UiResourcePool {
    std::int16_t* handle_to_dense = nullptr;
    std::int16_t* handle_to_dense_end = nullptr;
    std::int16_t* handle_to_dense_capacity = nullptr;
    std::int16_t* dense_to_handle = nullptr;
    std::int16_t* dense_to_handle_end = nullptr;
    std::int16_t* dense_to_handle_capacity = nullptr;
    std::int16_t* free_handles = nullptr;
    std::int16_t* free_handles_end = nullptr;
    std::int16_t* free_handles_capacity = nullptr;
    UiPoolRecord* records = nullptr;
    UiPoolRecord* records_end = nullptr;
    UiPoolRecord* records_capacity = nullptr;
    std::int16_t live_count = 0;
};

struct VirtualRefBase {
    std::uint32_t vtable_address = 0; // +0x00
    std::uint32_t ref_count = 0;      // +0x04
};
static_assert(offsetof(VirtualRefBase, ref_count) == 4, "VirtualRefBase ref_count offset mismatch");

struct UiVisualVertex36 {
    std::uint32_t prefix_words[2]{};  // +0x00..+0x07
    std::uint32_t packed_colour = 0;  // +0x08 (written by item_set_colour)
    std::uint32_t suffix_words[6]{};  // +0x0c..+0x23
};
static_assert(sizeof(UiVisualVertex36) == kUiVertex36Size, "UiVisualVertex36 size mismatch");

// 100-byte (0x64) sprite definition table entry referenced by create_sprite
// (VA 0x422030) and apply_sprite_definition (VA 0x48b8f0).
struct UiSpriteDefinition {
    UiHandle handle_18{};             // +0x00
    UiHandle handle_1c{};             // +0x04
    float width = 0.0f;               // +0x08
    float height = 0.0f;              // +0x0c
    float sub_rect_min[2]{};          // +0x10..+0x17
    float sub_rect_max[2]{};          // +0x18..+0x1f
    std::uint8_t is_animated = 0;     // +0x20 (nonzero = animated sheet, zero = static UV)
    std::uint8_t flag_21 = 0;         // +0x21 (nonzero sets sprite.flag_e3 = 1)
    std::uint32_t raw_24 = 0;         // +0x24 (columns or float bits of u0)
    std::uint32_t raw_28 = 0;         // +0x28 (rows or float bits of v0)
    std::uint32_t raw_2c = 0;         // +0x2c (start_frame or float bits of u1)
    std::uint32_t raw_30 = 0;         // +0x30 (end_frame or float bits of v1)
    float anim_rate = 0.0f;           // +0x34
};

inline void set_definition_animated(UiSpriteDefinition& def,
                                    std::uint32_t columns,
                                    std::uint32_t rows,
                                    std::uint32_t start_frame,
                                    std::uint32_t end_frame,
                                    float rate) {
    def.is_animated = 1u;
    def.raw_24 = columns;
    def.raw_28 = rows;
    def.raw_2c = start_frame;
    def.raw_30 = end_frame;
    def.anim_rate = rate;
}

inline void set_definition_static_uv(UiSpriteDefinition& def,
                                     float u0,
                                     float v0,
                                     float u1,
                                     float v1) {
    def.is_animated = 0u;
    std::memcpy(&def.raw_24, &u0, sizeof(def.raw_24));
    std::memcpy(&def.raw_28, &v0, sizeof(def.raw_28));
    std::memcpy(&def.raw_2c, &u1, sizeof(def.raw_2c));
    std::memcpy(&def.raw_30, &v1, sizeof(def.raw_30));
}

struct UiSpriteManager {
    const UiSpriteDefinition* definitions = nullptr; // +0x0c
    std::uint32_t definition_count = 0;              // +0x10
    UiHandle default_handle_134{};                   // +0x60
    UiHandle default_handle_138{};                   // +0x68
    UiHandle default_handle_13c{};                   // +0x70
};

struct UiVisual {
    const std::ptrdiff_t* vbtable = nullptr;   // +0x00 (vbtable[1] offsets to VirtualRefBase)
    UiVisual* next = nullptr;                  // +0x0c (bitmap helper chain link)
    UiHandle handle_18{};                      // +0x18
    UiHandle handle_1c{};                      // +0x1c
    float x = 0.0f;                            // +0x68
    float y = 0.0f;                            // +0x6c
    float scale_x = 0.0f;                      // +0x70
    float scale_y = 0.0f;                      // +0x74
    float size_x = 0.0f;                       // +0x78
    float size_y = 0.0f;                       // +0x7c
    float colour[4]{};                         // +0x90..+0x9f
    std::uint32_t anchor = 0;                  // +0xb0
    std::uint8_t flag_e3 = 0;                  // +0xe3
    UiVisualVertex36* vertices_begin = nullptr; // +0x120
    UiVisualVertex36* vertices_end = nullptr;   // +0x124
    std::uint32_t use_vertex_colours = 0;      // +0x12c
    std::uint32_t flags = 0;                   // +0x170
};

struct UiSprite : UiVisual {
    float u0 = 0.0f;                         // +0x80
    float v0 = 0.0f;                         // +0x84
    float u1 = 0.0f;                         // +0x88
    float v1 = 0.0f;                         // +0x8c
    float frame_width = 0.0f;                // +0xfc
    float frame_height = 0.0f;               // +0x100
    std::uint32_t columns = 0;               // +0x104
    std::uint32_t rows = 0;                  // +0x108
    std::uint32_t frame = 0;                 // +0x10c
    std::uint32_t anim_start_frame = 0;      // +0x114
    std::uint32_t anim_end_frame = 0;        // +0x118
    float anim_rate = 0.0f;                  // +0x11c
    UiHandle handle_134{};                   // +0x134
    UiHandle handle_138{};                   // +0x138
    UiHandle handle_13c{};                   // +0x13c
    float origin_u = 0.0f;                   // +0x160
    float origin_v = 0.0f;                   // +0x164
    float max_u = 0.0f;                      // +0x168
    float max_v = 0.0f;                      // +0x16c
};

// Portable representation of the 20-byte (0x14) UI record shared by layout
// visuals, scale attachments, and owned record append.
struct UiOwnedRecord {
    void* object = nullptr;      // +0x00 (UiVisual* in layout/scale, or vbtable-headed object)
    std::uint32_t word4 = 0;     // +0x04
    std::uint32_t word8 = 0;     // +0x08 (bit pattern of float offset_x in layout)
    std::uint32_t word12 = 0;    // +0x0c (bit pattern of float offset_y in layout)
    std::uint8_t flag16 = 0;     // +0x10
    std::uint8_t padding[3]{};   // +0x11..+0x13 (untouched by append)
    const UiSpriteDefinition* definition = nullptr; // portable pointer view of +0x04 in create_sprite
};

inline float record_offset_x(const UiOwnedRecord& record) {
    float value = 0.0f;
    std::memcpy(&value, &record.word8, sizeof(value));
    return value;
}

inline float record_offset_y(const UiOwnedRecord& record) {
    float value = 0.0f;
    std::memcpy(&value, &record.word12, sizeof(value));
    return value;
}

inline void set_record_offsets(UiOwnedRecord& record, float offset_x, float offset_y) {
    std::memcpy(&record.word8, &offset_x, sizeof(record.word8));
    std::memcpy(&record.word12, &offset_y, sizeof(record.word12));
}

struct UiOwnedRecords {
    UiOwnedRecord* begin = nullptr;
    UiOwnedRecord* end = nullptr;
    UiOwnedRecord* capacity_end = nullptr;
};

using UiRecord20Vector = VectorHeader32;

struct UiItem {
    std::uint32_t vtable_address = 0;         // +0x00 (0x9f9c44 after construct_ui_item)
    std::uint32_t word_04 = 0;                // +0x04
    std::uint32_t id = 0;                     // +0x08
    std::uint32_t field_0c = 0;               // +0x0c
    std::uint32_t state = 0;                  // +0x10 (also kind in forward_text_colour)
    std::uint32_t word_14 = 0;                // +0x14
    UiItem* parent = nullptr;                 // +0x18
    void* owner_1c = nullptr;                 // +0x1c (vbtable-headed refcounted object)
    float x = 0.0f;                           // +0x20
    float y = 0.0f;                           // +0x24
    float result_x = 0.0f;                    // +0x28
    float result_y = 0.0f;                    // +0x2c
    float width = 0.0f;                       // +0x30
    float height = 0.0f;                      // +0x34
    std::uint32_t anchor = 0;                 // +0x38
    std::uint32_t word_3c = 0;                // +0x3c
    std::uint32_t button_id_40 = 0;           // +0x40
    std::uint32_t word_44 = 0;                // +0x44
    std::uint32_t word_48 = 0;                // +0x48
    std::int32_t word_4c = 0;                 // +0x4c
    std::uint32_t word_50 = 0;                // +0x50
    float colour[4]{};                        // +0x54..+0x63
    float colour_64[4]{};                     // +0x64..+0x73
    float colour_74[4]{};                     // +0x74..+0x83
    float colour_84[4]{};                     // +0x84..+0x93
    std::uint32_t word_94 = 0;                // +0x94
    std::uint32_t word_98 = 0;                // +0x98
    std::int32_t slot_9c[4]{};                // +0x9c..+0xab
    float scale_x = 0.0f;                     // +0xac
    float scale_y = 0.0f;                     // +0xb0
    float scale_b4[2]{};                      // +0xb4..+0xbb
    std::uint32_t word_bc = 0;                // +0xbc
    std::uint32_t word_c0 = 0;                // +0xc0
    float base_x = 0.0f;                      // +0xc4
    float base_y = 0.0f;                      // +0xc8
    std::uint32_t word_cc = 0;                // +0xcc
    std::uint8_t byte_d0 = 0;                 // +0xd0
    std::uint32_t words_d4[4]{};              // +0xd4..+0xe3
    float factor_x = 0.0f;                    // +0xe4
    float factor_y = 0.0f;                    // +0xe8
    std::uint32_t word_ec = 0;                // +0xec (from global 0xbbd004)
    std::uint32_t word_f0 = 0;                // +0xf0 (from global 0xbbd008)
    float rotation = 0.0f;                    // +0xf4
    std::uint32_t words_f8[6]{};              // +0xf8..+0x10f
    std::uint8_t byte_110 = 0;                // +0x110
    std::uint32_t words_114[8]{};             // +0x114..+0x133
    UiHandle handle_134{};                    // +0x134
    UiHandle handle_138{};                    // +0x138
    UiHandle handle_13c{};                    // +0x13c
    std::uint32_t words_140[6]{};             // +0x140..+0x157
    float pair_158[2]{};                      // +0x158..+0x15f
    std::uint32_t word_160 = 0;               // +0x160
    std::uint32_t word_164 = 0;               // +0x164
    std::int32_t word_168 = 0;                // +0x168
    std::uint32_t word_16c = 0;               // +0x16c
    std::uint32_t dirty_flags = 0;            // +0x170
    std::uint32_t flags = 0;                  // +0x174 (bits 1..2: focus; bit 10: grandparent)
    UiItem** children_begin = nullptr;        // +0x178
    UiItem** children_end = nullptr;          // +0x17c
    UiItem** children_capacity_end = nullptr; // +0x180
    UiOwnedRecords records{};                 // +0x184..+0x18f (visuals / attachments)
    std::uint8_t alternate_eligible = 0;      // +0x190
    std::string text_cache{};                 // +0x194 (byte-oriented narrow text cache)
    UiVisual* text_visual = nullptr;          // +0x1c4
    std::uint32_t text_word_1c8 = 0;          // +0x1c8
    void* font_object = nullptr;              // +0x1cc (ECX to shared font layout 0x455520)
    std::uint32_t text_word_1d0 = 0;          // +0x1d0
    std::uint32_t text_word_1d4 = 0;          // +0x1d4
    float text_float_1d8 = 0.0f;              // +0x1d8
    std::uint8_t text_flag_1dc = 0;           // +0x1dc
    std::uint8_t text_flag_1de = 0;           // +0x1de
    float text_float_1e0 = 0.0f;              // +0x1e0
};

struct UiScreen {
    UiItem* root_item = nullptr;              // +0x0c
    UiItem* focused_item = nullptr;           // +0x14
};

// Portable representation of a named record carrying an MSVC SSO narrow string
// at +0x08 (inline_buffer when name_capacity < 16, heap_pointer otherwise;
// original VA 0x44bf30).
struct UiNamedRecord {
    std::uint32_t word_00 = 0;                // +0x00
    std::uint32_t word_04 = 0;                // +0x04
    char inline_buffer[16]{};                 // +0x08 (used when name_capacity < 16)
    const char* heap_pointer = nullptr;       // +0x08 (used when name_capacity >= 16)
    std::uint32_t name_length = 0;            // +0x18
    std::uint32_t name_capacity = 15;         // +0x1c
};

using GetPoolFn = UiResourcePool* (*)(void* user_data);
using RemoveHandleFn = void (*)(UiResourcePool& pool, std::int32_t handle, void* user_data);
using GetArenaBaseFn = const char* (*)(void* user_data);
using AssignHandleOverrideFn = void (*)(UiHandle& dst, const UiHandle& src, void* user_data);
using MarkVisualChainFn = void (*)(UiVisual* visual, void* user_data);

struct UiResourceHooks {
    GetPoolFn get_pool = nullptr;
    RemoveHandleFn remove_handle = nullptr;
    void* user_data = nullptr;
};

struct UiVisualHandleHooks {
    GetPoolFn get_pool = nullptr;
    RemoveHandleFn remove_handle = nullptr;
    MarkVisualChainFn mark_chain = nullptr;
    void* user_data = nullptr;
};

struct UiSpriteHandleHooks {
    GetPoolFn get_pool = nullptr;
    RemoveHandleFn remove_handle = nullptr;
    GetArenaBaseFn get_arena_base = nullptr;
    AssignHandleOverrideFn assign_handle_override = nullptr;
    void* user_data = nullptr;
};

using LayoutTrigFn = float (*)(float angle, void* user_data);
using RetainVisualFn = void (*)(UiVisual* visual, void* user_data);
using ReleaseVisualFn = void (*)(UiVisual* visual, void* user_data);
using DestroyVirtualBaseFn = void (*)(VirtualRefBase* base,
                                      std::uint32_t flags,
                                      void* user_data);
using UpdateChildLayoutFn = void (*)(UiItem* child, void* user_data);

struct UiLayoutHooks {
    LayoutTrigFn cos_fn = nullptr;
    LayoutTrigFn sin_fn = nullptr;
    RetainVisualFn retain_visual = nullptr;
    ReleaseVisualFn release_visual = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    UpdateChildLayoutFn update_child = nullptr;
    void* user_data = nullptr;
};

using SetFocusFn = void (*)(UiItem* item,
                            std::int32_t arg1,
                            std::int32_t arg2,
                            void* user_data);

struct UiFocusHooks {
    SetFocusFn set_focus = nullptr;
    void* user_data = nullptr;
};

using NotifySlot74Fn = void (*)(UiItem* item, void* user_data);

struct UiScaleHooks {
    NotifySlot74Fn notify_slot_74 = nullptr;
    void* user_data = nullptr;
};

using SetItemBaseColourFn = void (*)(UiItem& item, const float* colour, void* user_data);
using SetVisualColourFn = void (*)(UiVisual* visual, const float* colour, void* user_data);

struct UiTextColourHooks {
    SetItemBaseColourFn set_base_colour = nullptr;
    SetVisualColourFn set_visual_colour = nullptr;
    void* user_data = nullptr;
};

using EnsureOwnedRecordSpareFn = void (*)(UiOwnedRecords& records,
                                          UiOwnedRecord* old_end,
                                          void* user_data);
using RetainOwnedObjectFn = void (*)(void* object, void* user_data);

struct UiOwnedRecordHooks {
    EnsureOwnedRecordSpareFn ensure_spare = nullptr;
    RetainOwnedObjectFn retain_object = nullptr;
    void* user_data = nullptr;
};

using Record20LengthErrorFn = void (*)(const char* message, void* user_data);
using Record20ReserveFn = void (*)(UiRecord20Vector& vec,
                                   std::uint32_t capacity,
                                   void* user_data);

struct UiRecord20ReserveHooks {
    Record20LengthErrorFn length_error = nullptr;
    Record20ReserveFn reserve_records = nullptr;
    void* user_data = nullptr;
};

struct UiOwnedRecordReleaseHooks {
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiOwnedRecordCopyHooks {
    RetainOwnedObjectFn retain_object = nullptr;
    void* user_data = nullptr;
};

struct UiSpriteRecordReserveHooks {
    void* (*allocate)(std::size_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_bad_alloc)(void* user_data) = nullptr;
    RetainOwnedObjectFn retain_object = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiContentVector {
    void** begin = nullptr;
    void** end = nullptr;
    void** capacity_end = nullptr;
};

struct UiContentVectorSpareHooks {
    Record20LengthErrorFn length_error = nullptr;
    void (*reallocate)(UiContentVector& vec, std::uint32_t capacity, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiPointerVector32SpareHooks {
    Record20LengthErrorFn length_error = nullptr;
    void (*reallocate)(VectorHeader32& vec, std::uint32_t capacity, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiViewport {
    std::uint32_t flags = 0;      // original +0x180
    UiContentVector content{};    // original +0x1b0..+0x1bb
};

struct UiViewportHooks {
    void (*notify_service)(void* user_data) = nullptr;
    void (*grow)(UiContentVector& vec, std::uint32_t extra, void* user_data) = nullptr;
    RetainOwnedObjectFn retain_object = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiItemPropertyHooks {
    void (*notify_slot_50)(UiItem* item, void* user_data) = nullptr;
    NotifySlot74Fn notify_slot_74 = nullptr;
    void (*notify_slot_4c)(UiItem* item, void* owner_1c, void* user_data) = nullptr;
    RetainOwnedObjectFn retain_object = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiItemConstructHooks {
    std::uint32_t default_word_ec = 0; // original global [0xbbd004]
    std::uint32_t default_word_f0 = 0; // original global [0xbbd008]
    bool (*reserve_records)(UiOwnedRecords& records,
                            std::uint32_t capacity,
                            void* user_data) = nullptr;
    UiSpriteRecordReserveHooks reserve_hooks{};
    void* user_data = nullptr;
};

struct UiSpriteCreateHooks {
    UiItem* (*allocate_item)(void* user_data) = nullptr;
    UiItemConstructHooks construct_hooks{};
    UiSpriteHandleHooks handle_hooks{};
    UiItemPropertyHooks property_hooks{};
    UiOwnedRecordHooks append_hooks{};
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiButtonSpriteHooks {
    UiItem* (*create_sprite_override)(const UiSpriteManager& manager,
                                      std::uint32_t definition_index,
                                      const AnchorCoordinates* position,
                                      std::uint32_t anchor,
                                      std::uint32_t item_id,
                                      void* user_data) = nullptr;
    UiSpriteCreateHooks create_hooks{};
    void* user_data = nullptr;
};

struct UiSpriteDefinitionApplyHooks {
    UiVisualHandleHooks visual_handle_hooks{};
    void (*update_handle_18)(UiVisual& visual,
                             const UiHandle& source,
                             void* user_data) = nullptr;
    void (*update_handle_1c)(UiVisual& visual,
                             const UiHandle& source,
                             void* user_data) = nullptr;
    void (*set_sub_rect)(UiSprite* sprite,
                         const float* min_uv,
                         const float* max_uv,
                         void* user_data) = nullptr;
    void (*set_frame)(UiSprite& sprite,
                      std::uint32_t frame,
                      std::uint8_t force,
                      void* user_data) = nullptr;
    void (*update_flag_bitmap)(UiSprite* sprite,
                               std::uint8_t enabled,
                               void* user_data) = nullptr;
    ReleaseVisualFn release_visual = nullptr;
    DestroyVirtualBaseFn destroy_base = nullptr;
    void* user_data = nullptr;
};

struct UiItemRefHooks {
    void (*destroy_item)(UiItem* item, std::uint32_t flags, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiScreenFocusHooks {
    UiFocusHooks focus_hooks{};
    UiItemRefHooks ref_hooks{};
    bool (*set_focus_id_override)(UiItem& root,
                                  std::uint32_t target,
                                  void* user_data) = nullptr;
    UiItem** (*find_focused_override)(UiItem& root,
                                      UiItem** output,
                                      void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiSpriteSetDefinitionHooks {
    UiSpriteDefinitionApplyHooks apply_hooks{};
    RetainVisualFn retain_visual = nullptr;
    void (*apply_definition_override)(const UiSpriteDefinition& def,
                                      UiSprite* sprite,
                                      void* user_data) = nullptr;
    void (*update_flag)(UiSprite* sprite,
                        std::uint8_t enabled,
                        void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiMenuItemHooks {
    UiSpriteHandleHooks handle_hooks{};
    UiHandle (*init_empty_handle)(const char* empty_text, void* user_data) = nullptr;
    void (*set_handle_134_override)(UiItem& item,
                                    const UiHandle& source,
                                    void* user_data) = nullptr;
    void (*set_handle_138_override)(UiItem& item,
                                    const UiHandle& source,
                                    void* user_data) = nullptr;
    void (*set_handle_13c_override)(UiItem& item,
                                    const UiHandle& source,
                                    void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct UiItemTextLayoutParams {
    void* font_object = nullptr;              // ECX (item +0x1cc)
    const char* text = nullptr;               // [esp+0x04]
    UiVisual* text_visual = nullptr;          // [esp+0x08] (item +0x1c4)
    std::uint32_t word_1c8 = 0;               // [esp+0x0c] (item +0x1c8)
    AnchorCoordinates position{};             // &[item +0x28] (item.result_x, item.result_y)
    std::uint32_t word_1d0 = 0;               // [esp+0x14] (item +0x1d0)
    std::uint32_t word_1d4 = 0;               // [esp+0x18] (item +0x1d4)
    float float_1d8 = 0.0f;                   // [esp+0x1c] (item +0x1d8)
    std::uint8_t flag_1dc = 0;                // [esp+0x20] (item +0x1dc)
    float float_1e0 = 0.0f;                   // [esp+0x24] (item +0x1e0)
    std::uint8_t flag_1de = 0;                // [esp+0x28] (item +0x1de)
};

struct UiItemTextSetterHooks {
    AnchorCoordinates* (*layout_text)(const UiItemTextLayoutParams& params,
                                      AnchorCoordinates* out_size,
                                      void* user_data) = nullptr;
    void (*assign_text)(UiItem& item,
                        const char* text,
                        std::size_t length,
                        void* user_data) = nullptr;
    void* user_data = nullptr;
};

/// Computes normalized row-major 3x3 anchor coordinates (0, 0.5, 1) from
/// item.anchor (+0x38); values > 8 produce (0, 0) (original VA 0x449040).
AnchorCoordinates* anchor_coordinates(const UiItem& item, AnchorCoordinates* output);

/// Computes scaled/rotated parent-relative position and anchor offsets, updates
/// non-null visual records with temporary retain/release, and updates children
/// (original VA 0x449130).
void update_layout(UiItem& item, const UiLayoutHooks& hooks = {});

/// Updates sprite UV rectangle from new_frame (or 0xffffffff full quad) unless
/// frame matches and force == 0, setting kUiVisualFlagFrameDirty (VA 0x41f140).
void set_sprite_frame(UiSprite& sprite, std::uint32_t new_frame, std::uint8_t force);

/// Eligibility-gated depth-first focus lookup by item ID; invokes hooks.set_focus(this, 1, -1)
/// when state != 3 and returns true on first match (original VA 0x448180).
bool set_focus_id(UiItem& item, std::uint32_t target, const UiFocusHooks& hooks = {});

/// Stores incoming (x, y) scale pair, propagates factor * (base * scale) to
/// non-null attachments with kUiVisualFlagScaleDirty on change, and invokes
/// slot 0x74 on self then children (original VA 0x448a10).
void item_set_scale(UiItem& item, const float* values, const UiScaleHooks& hooks = {});

/// Compares 4-component colour with unordered NaN inequality; on difference,
/// copies colour and sets kUiVisualFlagColourDirty (original VA 0x442f50).
void set_visual_colour(UiVisual& visual, const float* value);

/// Invokes hooks.set_base_colour then forwards colour to item.text_visual
/// unless item.state == 3 (original VA 0x450c40).
void forward_text_colour(UiItem& item, const float* value, const UiTextColourHooks& hooks);

/// Assigns a 32-bit resource handle with reference-count decrement/removal
/// and reloads across removal (original VA 0x4183c0).
UiHandle& assign_handle(UiHandle& dst, const UiHandle& src, const UiResourceHooks& hooks);

/// Updates visual.handle_1c (+0x1c), sets kUiVisualFlagHandle1cDirty, and
/// invokes hooks.mark_chain (original VA 0x455010).
void update_visual_handle_1c(UiVisual& visual,
                             const UiHandle& source,
                             const UiVisualHandleHooks& hooks);

/// Updates visual.handle_18 (+0x18), sets kUiVisualFlagHandle18Dirty, and
/// invokes hooks.mark_chain (original VA 0x454f90).
void update_visual_handle_18(UiVisual& visual,
                             const UiHandle& source,
                             const UiVisualHandleHooks& hooks);

/// Resolves source handle name via arena_base + 4 + name_offset; nonempty
/// assigns handle_134, empty releases nonnegative handle_134 and sets -1
/// (original VA 0x41f7e0, Decomp/native/ui_sprite_set_handle_134.S).
void set_sprite_handle_134(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks);

/// Resolves source handle name via arena_base + 4 + name_offset; nonempty
/// assigns handle_138, empty releases nonnegative handle_138 and sets -1
/// (original VA 0x41f880, Decomp/native/ui_sprite_set_handle_138.S).
void set_sprite_handle_138(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks);

/// Resolves source handle name via arena_base + 4 + name_offset; nonempty
/// assigns handle_13c, empty releases nonnegative handle_13c and sets -1
/// (original VA 0x41f920).
void set_sprite_handle_13c(UiSprite& sprite,
                           const UiHandle& source,
                           const UiSpriteHandleHooks& hooks);

/// UiItem variants of the +0x134/+0x138/+0x13c named handle setters
/// (original VAs 0x41f7e0, 0x41f880, 0x41f920).
void set_item_handle_134(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks);
void set_item_handle_138(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks);
void set_item_handle_13c(UiItem& item,
                         const UiHandle& source,
                         const UiSpriteHandleHooks& hooks);

/// Updates item.anchor (+0x38) when changed, holding item.owner_1c (+0x1c)
/// across vtable[0x50] -> vtable[0x74] -> retain+vtable[0x4c] -> release
/// (original VA 0x4482b0, Decomp/native/ui_sprite_update_property.S).
void update_item_property(UiItem& item,
                          std::uint32_t new_anchor,
                          const UiItemPropertyHooks& hooks = {});

/// Initializes a UiItem (0x194-byte elUIItem base) with defaults, reserves 8
/// owned record slots while flags byte +0x174 is 0x4f then clears bit 6 to 0x0f,
/// preserves bit 7 / sets bit 1 of byte +0x175, and copies default words
/// +0xec/+0xf0 (original VA 0x4431f0, Decomp/native/ui_sprite_construct.S).
UiItem* construct_ui_item(UiItem& item,
                          float x,
                          float y,
                          float width,
                          float height,
                          std::uint32_t id,
                          std::uint32_t field_0c = 0u,
                          const UiItemConstructHooks& hooks = {});

/// Looks up sprite definition (clamping out-of-range index to slot 0),
/// allocates and constructs a UiItem, sets default handles +0x134/+0x138/+0x13c,
/// updates anchor property, clears focus bits 1..2 of flags, and appends an
/// owned record referencing the definition (original VA 0x422030,
/// Decomp/native/ui_sprite_create.S).
UiItem* create_sprite(const UiSpriteManager& manager,
                      std::uint32_t definition_index,
                      const AnchorCoordinates* position,
                      std::uint32_t anchor,
                      std::uint32_t item_id,
                      const UiSpriteCreateHooks& hooks = {});

/// Creates a sprite item via create_sprite, sets focus bits 1..2 (|= 0x06) on
/// item.flags (+0x174), and stores button_id_40 at +0x40 (original VA 0x4222c0,
/// Decomp/native/ui_create_button_sprite.S).
UiItem* create_button_sprite(const UiSpriteManager& manager,
                             std::uint32_t definition_index,
                             std::uint32_t item_id,
                             std::uint32_t button_id_40,
                             const AnchorCoordinates* position,
                             std::uint32_t anchor,
                             const UiButtonSpriteHooks& hooks = {});

/// Applies a 100-byte UiSpriteDefinition to a UiSprite: updates handles +0x18
/// and +0x1c, configures either animated sheet grid/frame/rate or static UV
/// rect + flag bitmap + abs-size, optionally sets flag_e3, and releases one
/// strong reference on sprite (original VA 0x48b8f0,
/// Decomp/native/ui_sprite_definition_apply.S).
void apply_sprite_definition(const UiSpriteDefinition& def,
                             UiSprite* sprite,
                             const UiSpriteDefinitionApplyHooks& hooks = {});

/// Copies 4-float colour into item.colour (+0x54..+0x60) and propagates to all
/// non-null owned visual records: either packing 8-bit channels scaled by
/// 255.99f (0x437ffd71) into 36-byte vertex records when use_vertex_colours!=0,
/// or updating visual.colour with kUiVisualFlagColourDirty (original VA 0x448500,
/// Decomp/native/ui_item_set_colour.S).
void item_set_colour(UiItem& item, const float* value);

/// Appends a UiOwnedRecord to records with internal-source rebasing across
/// ensure_spare, vbtable[1] retain, and padding preservation (original VA 0x44b9a0).
void append_owned_record(UiOwnedRecords& records,
                         const UiOwnedRecord* source,
                         const UiOwnedRecordHooks& hooks = {});

/// Count==1 spare-capacity reserve and 1.5x growth for 20-byte record vectors
/// using exact 32-bit signed division by 20 and unsigned checks (original VA 0x44bd30).
void ensure_record20_spare(UiRecord20Vector& vec,
                           std::uint32_t unused_argument,
                           const UiRecord20ReserveHooks& hooks);

/// Traverses half-open [first, last) of owned sprite records, releasing each
/// non-null object's virtual-base refcount (wrapping 32-bit decrement, invoking
/// destroy_base(base, 1) on zero) without modifying records (VA 0x44bdd0, source-2079).
void release_sprite_record_range(UiOwnedRecord* first,
                                 UiOwnedRecord* last,
                                 const UiOwnedRecordReleaseHooks& hooks = {});

/// Forward-copies [first, last) of owned sprite records into destination,
/// retaining each non-null object's virtual-base refcount, preserving the 3
/// trailing padding bytes, and advancing null destination by one record per
/// iteration (original VA 0x44be90, source-2080).
UiOwnedRecord* copy_sprite_record_range(const UiOwnedRecord* first,
                                        const UiOwnedRecord* last,
                                        UiOwnedRecord* destination,
                                        const UiOwnedRecordCopyHooks& hooks = {});

/// Reserves storage for `capacity` owned sprite records, copies & retains
/// existing entries, releases and deallocates old storage, and replaces vector
/// pointers. Returns false if nonzero capacity fails allocation (VA 0x44bc30, source-2084).
bool reserve_sprite_records(UiOwnedRecords& records,
                            std::uint32_t capacity,
                            const UiSpriteRecordReserveHooks& hooks = {});

/// Ensures room for at least one pointer slot in a host UiContentVector using
/// 1.5x geometric growth clamped to kMaxPointerVectorCount (VA 0x4428f0, source-2062).
void ensure_content_vector_spare(UiContentVector& vec,
                                 void** unused_argument,
                                 const UiContentVectorSpareHooks& hooks);

/// Exact 32-bit SAR-by-2 variant of pointer-vector spare capacity growth
/// matching the PE32 arithmetic at VA 0x4428f0 (source-2062).
void ensure_pointer_vector32_spare(VectorHeader32& vec,
                                   std::uint32_t unused_argument,
                                   const UiPointerVector32SpareHooks& hooks);

/// Inserts `value` into viewport.content: calls notify_service when flag 0x1000
/// is set, returns on duplicate pointer, retains a temporary strong reference
/// across growth, appends a retained pointer (including null), and releases the
/// temporary (original VA 0x457bb0, source-2006).
void viewport_add_content(UiViewport& viewport,
                          void* value,
                          const UiViewportHooks& hooks = {});

/// Recursively searches a UiItem tree for the first focused item (state == 1,
/// or state == 2 with item.flags bit 2 set), writes a strong-referenced pointer
/// into *output (incrementing item.word_04 on match), and returns output
/// (original VA 0x447e90, Decomp/native/screen_find_focused_item.S).
UiItem** find_focused_item(UiItem& item,
                           UiItem** output,
                           const UiItemRefHooks& hooks = {});

/// Updates screen focus by invoking set_focus_id on screen.root_item (+0x0c),
/// locating the focused item via find_focused_item, and replacing
/// screen.focused_item (+0x14) with intrusive refcount bookkeeping
/// (original VA 0x48f580, Decomp/native/screen_set_focus_id.S).
void screen_set_focus_id(UiScreen& screen,
                         std::uint32_t target_id,
                         const UiScreenFocusHooks& hooks = {});

/// Selects a UiSpriteDefinition from manager (clamping out-of-range index to
/// slot 0), stores it in item.records.begin->definition, and when the first
/// owned visual is non-null retains it, calls apply_sprite_definition, reloads
/// the first owned visual pointer, and calls update_flag with (item.flags & 1)
/// (original VA 0x448830, Decomp/native/ui_sprite_set_definition.S).
void set_sprite_definition(UiItem& item,
                           const UiSpriteManager& manager,
                           std::uint32_t definition_index,
                           const UiSpriteSetDefinitionHooks& hooks = {});

/// Updates elUIItem.setAsMenuItem: rewrites item.flags bits 1..2 from
/// (enabled & 1), then assigns handles +0x134/+0x138/+0x13c from manager
/// defaults (when enabled != 0) or empty-string handles (when enabled == 0)
/// with temporary pool reference-count bookkeeping
/// (original VA 0x44b530, Decomp/native/ui_item_set_as_menu_item.S).
void item_set_as_menu_item(UiItem& item,
                           const UiSpriteManager& manager,
                           std::uint8_t enabled,
                           const UiMenuItemHooks& hooks = {});

/// Returns the narrow string data pointer for a named record (+0x08 inline
/// buffer when capacity at +0x1c is < 16, else heap pointer)
/// (original VA 0x44bf30, Decomp/native/named_record_narrow_data.S).
const char* named_record_narrow_data(const UiNamedRecord& record);

/// Forwards item text visual and layout fields (+0x28, +0x1c4..+0x1e0) to the
/// shared font layout callback (0x455520), stores the returned 8-byte size in
/// item.width/item.height (+0x30/+0x34), and updates the byte-oriented narrow
/// text cache at +0x194 (original VA 0x450930, Decomp/native/ui_item_text_setter.S).
void item_set_text(UiItem& item,
                   const char* text,
                   const UiItemTextSetterHooks& hooks = {});

} // namespace rr::recovered::ui
