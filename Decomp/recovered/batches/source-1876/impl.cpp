#include "impl.hpp"

// Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
// VA 0x4f2590: promote both inputs, call the precise power import via the
// thunk at 0x8f8f2e, then narrow its double result to float. There is no
// object or field access; the imported function may have its own side effects.
float float_pow_precise_bridge(float base, float exponent, PrecisePower power)
{
    return static_cast<float>(power(static_cast<double>(base),
                                    static_cast<double>(exponent)));
}
