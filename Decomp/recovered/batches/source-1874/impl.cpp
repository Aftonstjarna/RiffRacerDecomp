#include "impl.hpp"

float float_sin_precise_bridge(float value, PreciseSin precise_sin) {
    return static_cast<float>(precise_sin(static_cast<double>(value)));
}
