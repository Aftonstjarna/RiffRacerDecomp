# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x5a07d0,0x5a081a); instruction-contiguous extent, INT3 padding excluded.
# HTTP response string assignment: inline/heap capacity threshold 0x10 and byte copy used by response parsing.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x5a07d0..0x5a081a
.intel_syntax noprefix
.code32
.text
.global original_http_response_string_assign
original_http_response_string_assign:
.L5a07d0:
 push   ebp
.L5a07d1:
 {load} mov    ebp,esp
.L5a07d3:
 push   esi
.L5a07d4:
 {load} mov    esi,ecx
.L5a07d6:
 push   edi
.L5a07d7:
 cmp    DWORD PTR [esi+0x14],0x10
.L5a07db:
 jb .L5a07e1
.L5a07dd:
 mov    eax,DWORD PTR [esi]
.L5a07df:
 jmp .L5a07e3
.L5a07e1:
 {load} mov    eax,esi
.L5a07e3:
 mov    ecx,DWORD PTR [ebp+0xc]
.L5a07e6:
 test   ecx,ecx
.L5a07e8:
 jne .L5a07ee
.L5a07ea:
 {load} xor    edi,edi
.L5a07ec:
 jmp .L5a07f2
.L5a07ee:
 {load} mov    edi,ecx
.L5a07f0:
 {load} sub    edi,eax
.L5a07f2:
 mov    eax,DWORD PTR [ebp+0x10]
.L5a07f5:
 test   eax,eax
.L5a07f7:
 je .L5a07fb
.L5a07f9:
 {load} sub    eax,ecx
.L5a07fb:
 push   eax
.L5a07fc:
 push   edi
.L5a07fd:
 {load} mov    ecx,esi
.L5a07ff:
 call target_416660
.L5a0804:
 cmp    DWORD PTR [esi+0x14],0x10
.L5a0808:
 jb .L5a080c
.L5a080a:
 mov    esi,DWORD PTR [esi]
.L5a080c:
 mov    eax,DWORD PTR [ebp+0x8]
.L5a080f:
 lea    ecx,[esi+edi*1]
.L5a0812:
 pop    edi
.L5a0813:
 pop    esi
.L5a0814:
 mov    DWORD PTR [eax],ecx
.L5a0816:
 pop    ebp
.L5a0817:
 ret    0xc
.equ target_416660,0x416660
