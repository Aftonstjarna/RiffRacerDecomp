#include "impl.hpp"

namespace riff {
// Game.exe VA 0x449040, RVA 0x49040. Indices enumerate rows from
// left to right, top to bottom. Any value outside 0..8 selects (0, 0).
AnchorCoordinates* UIAnchorObject::coordinates(AnchorCoordinates* output) const {
    switch (anchor) {
    case 1: output->x = 0.5f; output->y = 0.0f; break;
    case 2: output->x = 1.0f; output->y = 0.0f; break;
    case 3: output->x = 0.0f; output->y = 0.5f; break;
    case 4: output->x = 0.5f; output->y = 0.5f; break;
    case 5: output->x = 1.0f; output->y = 0.5f; break;
    case 6: output->x = 0.0f; output->y = 1.0f; break;
    case 7: output->x = 0.5f; output->y = 1.0f; break;
    case 8: output->x = 1.0f; output->y = 1.0f; break;
    default: output->x = 0.0f; output->y = 0.0f; break;
    }
    return output;
}
}
