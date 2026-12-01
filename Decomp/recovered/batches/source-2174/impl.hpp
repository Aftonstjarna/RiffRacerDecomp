#ifndef RIFF_UI_ANCHOR_COORDINATES_HPP
#define RIFF_UI_ANCHOR_COORDINATES_HPP
#include <stdint.h>

namespace riff {
struct AnchorCoordinates { float x, y; };

// Only the 0x38 field is identified; this is not the full UI object layout.
struct UIAnchorObject {
    uint8_t unknown[0x38];
    uint32_t anchor;
    AnchorCoordinates* coordinates(AnchorCoordinates* output) const;
};
}
#endif
