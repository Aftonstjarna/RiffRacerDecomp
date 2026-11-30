#include "impl.hpp"

// Game.exe 0x41f920, thiscall, callers include 0x4220ee and 0x42222e.
// The source is a handle, not a direct string. A negative handle resolves
// to the original empty string. Pool offsets are relative to arena + 4.
void UiSprite::set_handle_13c(const UiHandle& source) {
    int32_t index = source.value;
    const char* text = "";
    if (index >= 0) {
        UiResourcePool& pool = ui_resource_singleton_get()->pool;
        text = ui_resource_arena_base() + 4 +
               pool.records[pool.handle_to_dense[index]].name_offset;
    }
    // The original scans through the terminating NUL before choosing a branch.
    const char* end = text;
    while (*end) ++end;
    if (end != text) {
        handle_13c.assign(source);
    } else if (handle_13c.value >= 0) {
        int32_t old = handle_13c.value;
        UiResourcePool& pool = ui_resource_singleton_get()->pool;
        UiPoolRecord& record = pool.records[pool.handle_to_dense[old]];
        --record.references; // unsigned arithmetic preserves machine wraparound
        if (record.references == 0) {
            old = handle_13c.value;
            ui_resource_singleton_get()->pool.remove(old);
        }
        handle_13c.value = -1;
    }
}
