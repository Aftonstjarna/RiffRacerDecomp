#ifndef RIFF_UI_HANDLE_ASSIGN_HPP
#define RIFF_UI_HANDLE_ASSIGN_HPP
#include <stdint.h>

// Observed i386 pool layout, beginning four bytes into the singleton.
// The unmodeled bytes are retained because the removal helper owns them.
struct UiPoolRecord {
    uint32_t name_offset;
    uint32_t references;
};
struct UiResourcePool {
    int16_t* handle_to_dense;       // singleton +0x04
    int16_t* handle_to_dense_end;
    int16_t* handle_to_dense_capacity;
    int16_t* dense_to_handle;
    int16_t* dense_to_handle_end;
    int16_t* dense_to_handle_capacity;
    int16_t* free_handles;
    int16_t* free_handles_end;
    int16_t* free_handles_capacity;
    UiPoolRecord* records;          // singleton +0x28
    UiPoolRecord* records_end;
    UiPoolRecord* records_capacity;
    int16_t live_count;
    void remove(int32_t handle);
};
struct UiPoolSingleton {
    uint8_t prefix[4];
    UiResourcePool pool;
};

// Integration dependencies: singleton getter and the pool's removal method.
// Their implementations belong to other recovered scopes.
UiPoolSingleton* ui_resource_singleton_get();

struct UiHandle {
    int32_t value;
    UiHandle& assign(const UiHandle& source);
};
#endif
