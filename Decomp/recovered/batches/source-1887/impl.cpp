#include "impl.hpp"
extern "C" double floor(double);

// The original widens with SSE, calls the CRT double floor import, then stores
// the result as a float before returning it through x87. The CRT is a dependency.
extern "C" float recovered_floor_float(float value) {
    const double widened = static_cast<double>(value);
    const double rounded = floor(widened);
    return static_cast<float>(rounded);
}
