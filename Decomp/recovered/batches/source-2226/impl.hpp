#ifndef SWAP_16_BYTES_TWO_BUFFERS_HPP
#define SWAP_16_BYTES_TWO_BUFFERS_HPP

#include <stdint.h>

// The original routine at VA 0x562390 uses the Microsoft __fastcall
// convention: the first buffer arrives in ECX, the second in EDX, and the
// routine returns with a plain RET (no stack arguments).
#if defined(_MSC_VER)
#define SWAP16_FASTCALL __fastcall
#else
#define SWAP16_FASTCALL __attribute__((fastcall))
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Exchanges the 16 bytes at "first" with the 16 bytes at "second" as eight
// little-endian 16-bit words, in ascending address order.  Equal pointers
// are a no-op.  Both pointers must address at least 16 readable and writable
// bytes for unequal operands.
void SWAP16_FASTCALL swap_16_bytes_two_buffers(uint16_t* first,
                                               uint16_t* second);

#ifdef __cplusplus
}
#endif

#endif
