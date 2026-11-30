#include "impl.hpp"

// Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
// VA 0x41f4a0 promotes to double, calls the 0x8f8f22 import thunk,
// narrows its result to float, and returns through x87. No object fields are read.
// The imported helper may have additional side effects and is deliberately external.

float float_cos_precise_bridge(float angle, PreciseCosine precise_cosine)
{
    return static_cast<float>(precise_cosine(static_cast<double>(angle)));
}
