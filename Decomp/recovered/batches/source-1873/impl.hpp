#ifndef RIFF_FLOAT_COS_PRECISE_BRIDGE_HPP
#define RIFF_FLOAT_COS_PRECISE_BRIDGE_HPP

// VA 0x41f4a0: cdecl float argument and x87 float return on 32-bit x86.
// The imported helper computes a double cosine; its platform-specific SSE2
// entry convention is represented here by an ordinary C++ callback.
typedef double (*PreciseCosine)(double);
float float_cos_precise_bridge(float angle, PreciseCosine precise_cosine);

#endif
