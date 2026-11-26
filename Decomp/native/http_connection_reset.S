# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x5c1060,0x5c108a); instruction-contiguous extent, INT3 padding excluded.
# HTTP connection state reset: clears the connection counters/fields and records the supplied value; called from the response parser.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x5c1060..0x5c108a
.intel_syntax noprefix
.code32
.text
.global original_http_connection_reset
original_http_connection_reset:
.L5c1060:
 push   ebp
.L5c1061:
 {load} mov    ebp,esp
.L5c1063:
 mov    eax,DWORD PTR [ecx+0xc0]
.L5c1069:
 mov    DWORD PTR [ecx+0xc4],eax
.L5c106f:
 mov    eax,DWORD PTR [ebp+0x8]
.L5c1072:
 mov    BYTE PTR [ecx+0xd0],0x1
.L5c1079:
 mov    DWORD PTR [ecx+0xd4],eax
.L5c107f:
 mov    DWORD PTR [ecx+0x64],0x0
.L5c1086:
 pop    ebp
.L5c1087:
 ret    0x4
