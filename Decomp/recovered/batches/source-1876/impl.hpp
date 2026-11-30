#ifndef RIFF_FLOAT_POW_PRECISE_BRIDGE_HPP
#define RIFF_FLOAT_POW_PRECISE_BRIDGE_HPP

// The original is cdecl with two float stack arguments and an x87 float
// return. The CRT's private XMM calling convention is expressed as an
// ordinary callback for portable integration; it must be supplied by caller.
typedef double (*PrecisePower)(double base, double exponent);
float float_pow_precise_bridge(float base, float exponent, PrecisePower power);

#endif
