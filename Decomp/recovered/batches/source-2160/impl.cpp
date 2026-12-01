#include "impl.hpp"

// Game.exe 0x49f090: ECX=first, EDX=last, stack=destination; caller cleans.
// Each load completes before its corresponding store, even when ranges overlap.
// Address arithmetic is explicitly 32-bit, as in the original i386 routine.
uintptr_t graphics_slot16_copy_range(const void* first, const void* last,
                                      void* destination) {
    uint32_t source = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(first));
    const uint32_t end = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(last));
    uint32_t output = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(destination));
    while (source != end) {
        if (output != 0) {
            const unsigned char* in = reinterpret_cast<const unsigned char*>(static_cast<uintptr_t>(source));
            unsigned char* out = reinterpret_cast<unsigned char*>(static_cast<uintptr_t>(output));
            unsigned char slot[16];
            for (unsigned int i = 0; i != 16; ++i) slot[i] = in[i];
            for (unsigned int i = 0; i != 16; ++i) out[i] = slot[i];
        }
        source += 16;
        output += 16;
    }
    return static_cast<uintptr_t>(output);
}
