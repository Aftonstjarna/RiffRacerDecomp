#ifndef FLOAT_SIN_PRECISE_BRIDGE_HPP
#define FLOAT_SIN_PRECISE_BRIDGE_HPP
// Game.exe 0x41f4d0: cdecl(float), returned in the i386 x87 stack.
// The dependency supplies the original platform's precise double sine.
typedef double (*PreciseSin)(double);
float float_sin_precise_bridge(float value, PreciseSin precise_sin);
#endif
