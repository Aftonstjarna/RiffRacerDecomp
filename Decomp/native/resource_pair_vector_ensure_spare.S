# Mechanically transcribed reference evidence; not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x41c4e0,0x41c553); INT3 padding excluded.
# 8-byte-element vector capacity guard and growth path called by 0x41c3a0.
# Limits: instruction-level reference only; no high-level source or behavioral claim.
# The length-error import at 0x92d168 and tail target 0x41c5e0 remain external.
.intel_syntax noprefix
.code32
.text
.global original_resource_pair_vector_ensure_spare
.equ reallocate_pair,0x41c5e0
original_resource_pair_vector_ensure_spare:
 push ebp
 {load} mov ebp,esp
 mov edx,DWORD PTR [ecx+0x8]
 {load} mov eax,edx
 push esi
 mov esi,DWORD PTR [ecx+0x4]
 {load} sub eax,esi
 push edi
 mov edi,DWORD PTR [ebp+0x8]
 sar eax,0x3
 {load} cmp eax,edi
 jae .L41c54d
 sub esi,DWORD PTR [ecx]
 push ebx
 mov ebx,0x1fffffff
 sar esi,0x3
 {load} mov eax,ebx
 {load} sub eax,esi
 {load} cmp eax,edi
 jae .L41c517
 push 0x999938
 call DWORD PTR [0x92d168]
.L41c517:
 sub edx,DWORD PTR [ecx]
 {load} add esi,edi
 sar edx,0x3
 {load} mov eax,edx
 shr eax,1
 {load} sub ebx,eax
 {load} cmp ebx,edx
 pop ebx
 jae .L41c53b
 {load} xor edx,edx
 {load} cmp edx,esi
 pop edi
 cmovb edx,esi
 pop esi
 mov DWORD PTR [ebp+0x8],edx
 pop ebp
 jmp reallocate_pair
.L41c53b:
 {load} add edx,eax
 {load} cmp edx,esi
 pop edi
 cmovb edx,esi
 pop esi
 mov DWORD PTR [ebp+0x8],edx
 pop ebp
 jmp reallocate_pair
.L41c54d:
 pop edi
 pop esi
 pop ebp
 ret 0x4
.section .note.GNU-stack,"",@progbits
