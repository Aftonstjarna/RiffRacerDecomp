#include "impl.hpp"
#include <stdint.h>
namespace riff {
// Game.exe 0x482bc0: thiscall constructor, returns this. The original first
// calls the nonthrowing identity constructor at 0x422650, initializes the
// remaining fields, resets the transform to identity, and registers this in
// the global manager's vector. The byte pair at +62 is not initialized.
WorkerEmbedded* RIFF_THISCALL WorkerEmbedded::construct() {
    vtable = 0x009fb588u;
    for (unsigned i = 0; i < 12; ++i)
        transform[i] = (i == 0 || i == 4 || i == 8) ? 1.0f : 0.0f;
    for (unsigned i = 0; i < 7; ++i) unknown_34[i] = 0;
    unknown_50 = 10.0f;
    for (unsigned i = 0; i < 3; ++i) unknown_54[i] = 0;
    flags_60 = 1;
    for (unsigned i = 0; i < 3; ++i) unknown_64[i] = 0;
    for (unsigned i = 0; i < 12; ++i)
        transform[i] = (i == 0 || i == 4 || i == 8) ? 1.0f : 0.0f;
    uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this));
    worker_manager()->workers.append(&address);
    return this;
}
}
