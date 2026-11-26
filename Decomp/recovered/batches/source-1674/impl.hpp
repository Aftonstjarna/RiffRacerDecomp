#ifndef RIFF_UI_ITEM_SET_AS_MENU_ITEM_HPP
#define RIFF_UI_ITEM_SET_AS_MENU_ITEM_HPP

#include <stdint.h>
#include <stddef.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

namespace riff {

// A material resource handle is a signed 32-bit token.  Negative values are
// invalid/empty tokens; -1 is the canonical empty token written by the
// original handle constructor at 0x418130.
struct MaterialHandle {
    int32_t id;
};

// Resource-manager dependency contract used by the material slot setters.
// The original items store only integer tokens; resolving a token to its name
// and maintaining the token's intrusive reference count lives in the resource
// manager at 0x417390 and is outside this target's recovered scope.
// resource_handle_release performs the original dec-then-remove-if-zero tail.
bool resource_handle_name_is_empty(int32_t handle);
void resource_handle_retain(int32_t handle);
void resource_handle_release(int32_t handle);

// The singleton at original absolute address 0xBFBAA4.  Only the three
// material tokens at +0x60, +0x68 and +0x70 are read by this routine.  The
// 8-byte spacing is original layout, not three packed words.
struct MaterialOwner {
    uint8_t unknown_000[0x60];
    int32_t material_0;       // +0x60
    int32_t unknown_064;      // +0x64
    int32_t material_1;       // +0x68
    int32_t unknown_06c;      // +0x6C
    int32_t material_2;       // +0x70
};

// Original 0x194-byte elUIItem storage.  setAsMenuItem mutates the option byte
// at +0x174 and the three material handles at +0x134/+0x138/+0x13C.  The three
// slot setters below model the accepted handle setters at 0x41F7E0, 0x41F880
// and 0x41F920; they are dependencies, not additional recovered targets.
struct UiItem {
    uint8_t unknown_000[0x134];
    int32_t material_134;     // +0x134
    int32_t material_138;     // +0x138
    int32_t material_13c;     // +0x13C
    uint8_t unknown_140[0x34];
    uint8_t flags_174;        // +0x174
    uint8_t unknown_175[0x1f];

    // Original VA 0x0044B530, 861 bytes, thiscall plus one caller-cleaned
    // stack byte, RET 4.
    void RIFF_THISCALL set_as_menu_item(uint8_t enabled);

    // Models of the three original material-handle setters.  They are public
    // only so the behavioral harness can compare each slot independently.
    void RIFF_THISCALL set_material_134(const MaterialHandle* source);
    void RIFF_THISCALL set_material_138(const MaterialHandle* source);
    void RIFF_THISCALL set_material_13c(const MaterialHandle* source);
};

// Portable replacement for the original load from absolute 0xBFBAA4.
extern MaterialOwner* material_owner;

#if defined(__i386__) || defined(_M_IX86)
static_assert(sizeof(MaterialHandle) == 4, "32-bit material handle");
static_assert(offsetof(MaterialOwner, material_0) == 0x60, "material owner +60");
static_assert(offsetof(MaterialOwner, material_1) == 0x68, "material owner +68");
static_assert(offsetof(MaterialOwner, material_2) == 0x70, "material owner +70");
static_assert(offsetof(UiItem, material_134) == 0x134, "item material +134");
static_assert(offsetof(UiItem, material_138) == 0x138, "item material +138");
static_assert(offsetof(UiItem, material_13c) == 0x13c, "item material +13C");
static_assert(offsetof(UiItem, flags_174) == 0x174, "item option byte +174");
static_assert(sizeof(UiItem) == 0x194, "original elUIItem size");
#endif

} // namespace riff

#endif
