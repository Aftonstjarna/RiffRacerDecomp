#include "impl.hpp"

// Recovered from original Game.exe instructions, VA [0x5c1060,0x5c108a):
//
//   push ebp; mov ebp,esp
//   eax = [ecx+0xc0]; [ecx+0xc4] = eax
//   eax = [ebp+8];    [ecx+0xd0] = 1
//   [ecx+0xd4] = eax; [ecx+0x64] = 0
//   pop ebp; ret 4
//
// thiscall: ECX receives the connection object, the single dword argument is
// on the stack and is popped by the callee. The original performs no calls,
// no reads through pointer members, no allocation/free and no FS/TLS access.
// Only four disjoint field groups are written. The copy of +0xc0 into +0xc4
// leaves the buffer allocation untouched and discards the current cursor.
// Write order is not observable for disjoint scalar fields and is kept as
// observed only for review.
void HttpConnection::reset(uint32_t value) {
    buffer_cursor_c4 = buffer_begin_c0;
    flag_d0 = 1;
    value_d4 = value;
    state_64 = 0;
}
