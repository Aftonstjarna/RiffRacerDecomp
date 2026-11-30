.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x4582a0.
# Byte identity is not source recovery or behavioral validation; normalization is an external dependency.
.global original_matrix_basis_from_vectors
original_matrix_basis_from_vectors:
 push ebp
 mov.s ebp, esp
 sub esp, 0xc
 mov eax, DWORD PTR [ebp+8]
 push esi
 push edi
 mov.s edi, ecx
 movq xmm0, QWORD PTR [eax]
 movq QWORD PTR [edi+0x18], xmm0
 lea ecx, [edi+0x18]
 mov eax, DWORD PTR [eax+8]
 mov DWORD PTR [edi+0x20], eax
 call target_426d90
 mov eax, DWORD PTR [ebp+0xc]
 mov.s ecx, edi
 movss xmm7, DWORD PTR [eax+4]
 movss xmm6, DWORD PTR [eax+8]
 movaps xmm5, xmm7
 mulss xmm5, DWORD PTR [edi+0x20]
 movaps xmm0, xmm6
 mulss xmm0, DWORD PTR [edi+0x1c]
 movss xmm2, DWORD PTR [eax]
 mulss xmm6, DWORD PTR [edi+0x18]
 mulss xmm7, DWORD PTR [edi+0x18]
 subss xmm5, xmm0
 movaps xmm0, xmm2
 mulss xmm2, DWORD PTR [edi+0x1c]
 mulss xmm0, DWORD PTR [edi+0x20]
 subss xmm2, xmm7
 subss xmm6, xmm0
 movss DWORD PTR [ebp-4], xmm2
 mov eax, DWORD PTR [ebp-4]
 unpcklps xmm5, xmm6
 movq QWORD PTR [edi], xmm5
 mov DWORD PTR [edi+8], eax
 call target_426d90
 movss xmm4, DWORD PTR [edi+8]
 movss xmm5, DWORD PTR [edi+4]
 movaps xmm7, xmm4
 movss xmm1, DWORD PTR [edi]
 movaps xmm0, xmm5
 mulss xmm7, DWORD PTR [edi+0x1c]
 movaps xmm3, xmm1
 mulss xmm0, DWORD PTR [edi+0x20]
 mulss xmm3, DWORD PTR [edi+0x20]
 mulss xmm4, DWORD PTR [edi+0x18]
 subss xmm7, xmm0
 mulss xmm5, DWORD PTR [edi+0x18]
 mulss xmm1, DWORD PTR [edi+0x1c]
 subss xmm3, xmm4
 subss xmm5, xmm1
 unpcklps xmm7, xmm3
 movq QWORD PTR [edi+0xc], xmm7
 movss DWORD PTR [ebp-4], xmm5
 mov eax, DWORD PTR [ebp-4]
 mov DWORD PTR [edi+0x14], eax
 pop edi
 pop esi
 mov.s esp, ebp
 pop ebp
 ret 8
.equ target_426d90,0x426d90
.section .note.GNU-stack,"",@progbits
