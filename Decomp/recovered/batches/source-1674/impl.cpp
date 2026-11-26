#include "impl.hpp"

namespace riff {

MaterialOwner* material_owner = 0;

namespace {

// The accepted setter routines at 0x41F7E0/0x41F880/0x41F920 first obtain the
// source token's name.  A negative token never reaches the resource manager and
// is treated as the empty string.  A non-negative token with an empty name also
// takes the clear path.
bool source_name_is_empty(int32_t source) {
    if (source < 0) return true;
    return resource_handle_name_is_empty(source);
}

// Common body of the three original material setters.  The clear path is the
// important boundary: when the source name is empty the destination is cleared
// only if it is non-negative.  A negative destination other than -1 is left
// untouched (the original setter's 'test esi,esi; js return' fast path).
void assign_material_slot(int32_t* destination, const MaterialHandle* source) {
    const int32_t incoming = source->id;

    if (!source_name_is_empty(incoming)) {
        // 0x4183C0: equal handles are a no-op; otherwise release the old
        // reference, store the new token, then take a reference.
        if (*destination == incoming) return;
        if (*destination >= 0) resource_handle_release(*destination);
        *destination = incoming;
        resource_handle_retain(incoming);
        return;
    }

    const int32_t old = *destination;
    if (old >= 0) {
        resource_handle_release(old);
        *destination = -1;
    }
}

} // namespace

void RIFF_THISCALL UiItem::set_material_134(const MaterialHandle* source) {
    assign_material_slot(&material_134, source);
}

void RIFF_THISCALL UiItem::set_material_138(const MaterialHandle* source) {
    assign_material_slot(&material_138, source);
}

void RIFF_THISCALL UiItem::set_material_13c(const MaterialHandle* source) {
    assign_material_slot(&material_13c, source);
}

void RIFF_THISCALL UiItem::set_as_menu_item(uint8_t enabled) {
    // The original loads the owner singleton once at 0x44B578 and reuses that
    // snapshot for all three slots, even if a dependency mutates the global.
    MaterialOwner* const owner = material_owner;

    // Bits 1 and 2 of +0x174 are rewritten from bit 0 of the argument; every
    // other bit is preserved.  The full byte, not just its low bit, selects the
    // material branches.
    const uint8_t bit = static_cast<uint8_t>(enabled & 1u);
    flags_174 = static_cast<uint8_t>(
        (flags_174 & 0xF9u) |
        static_cast<uint8_t>(bit << 1) |
        static_cast<uint8_t>(bit << 2));

    MaterialHandle temporary;

    if (enabled != 0) {
        temporary.id = owner->material_0;
        if (temporary.id >= 0) resource_handle_retain(temporary.id);
        set_material_134(&temporary);
        if (temporary.id >= 0) resource_handle_release(temporary.id);
    } else {
        temporary.id = -1;
        set_material_134(&temporary);
    }

    if (enabled != 0) {
        temporary.id = owner->material_1;
        if (temporary.id >= 0) resource_handle_retain(temporary.id);
        set_material_138(&temporary);
        if (temporary.id >= 0) resource_handle_release(temporary.id);
    } else {
        temporary.id = -1;
        set_material_138(&temporary);
    }

    if (enabled != 0) {
        temporary.id = owner->material_2;
        if (temporary.id >= 0) resource_handle_retain(temporary.id);
        set_material_13c(&temporary);
        if (temporary.id >= 0) resource_handle_release(temporary.id);
    } else {
        temporary.id = -1;
        set_material_13c(&temporary);
    }
}

} // namespace riff
