#include "impl.hpp"
#include <stddef.h>
extern "C" void *memset(void *, int, size_t);

// Original thiscall method at VA 0x48d240, called on the inactive branch
// of the window message handler at 0x48c84d. The XInput call observes the
// active flag already cleared, but the remaining fields still untouched.
void InputState::deactivate() {
    active = 0;
    input_xinput_enable(0);
    fields_18_38[0] = 0;
    fields_18_38[1] = 0;
    fields_18_38[2] = 0;
    fields_18_38[3] = 0;
    fields_18_38[4] = 0;
    fields_18_38[5] = 0;
    fields_18_38[7] = 0;
    fields_18_38[6] = 0;
    fields_18_38[8] = 0;
    memset(input_bytes, 0, sizeof(input_bytes));
}
