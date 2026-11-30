#include "impl.hpp"

// Game.exe VA 0x543360, callee pops the single count argument. There is no
// observable object argument. The caller at 0x543424 uses this for vector
// storage with 24-byte elements. The original performs no initialization.
extern "C" void* RECORD24_STDCALL record24_allocate(uint32_t count) {
    void* storage = 0;
    if (count != 0) {
        if (count <= 0x0aaaaaaau) {
            storage = record24_operator_new(count * 24u);
            if (storage) return storage;
        }
        record24_bad_alloc();
    }
    return storage;
}
