#ifndef INPUT_DEACTIVATE_IMPL_HPP
#define INPUT_DEACTIVATE_IMPL_HPP
#include <stdint.h>

// Layout inferred from the stores at 0x48d240; names of the cleared fields
// and the surrounding object are not established by this routine.
struct InputState {
    uint8_t unknown_00[0x18];
    uint32_t fields_18_38[9];
    uint8_t unknown_3c[4];
    uint8_t input_bytes[0x100];
    uint8_t active;

    void deactivate();
};

#ifdef _MSC_VER
#define INPUT_STDCALL __stdcall
#elif defined(__i386__)
#define INPUT_STDCALL __attribute__((stdcall))
#else
#define INPUT_STDCALL
#endif

// Platform integration must supply XInputEnable (XINPUT1_3 ordinal 5).
extern "C" void INPUT_STDCALL input_xinput_enable(int32_t enabled);
#endif
