.intel_syntax noprefix
.code32
.text
.global original_ui_sprite_set_frame
# Mechanical transcription from Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x41f140..0x41f274.
# Reference evidence only; constant at 0xa063ec remains external and behavior is not certified.
original_ui_sprite_set_frame:
 push ebp
 {load} mov ebp,esp
 mov eax,DWORD PTR [ebp+8]
 cmp DWORD PTR [ecx+0x10c],eax
 jne .Lupdate
 cmp BYTE PTR [ebp+0xc],0
 je .Lreturn
.Lupdate:
 mov DWORD PTR [ecx+0x10c],eax
 cmp eax,-1
 jne .Lcalculate
 mov DWORD PTR [ecx+0x80],0
 mov DWORD PTR [ecx+0x84],0
 mov DWORD PTR [ecx+0x88],0x3f800000
 mov DWORD PTR [ecx+0x8c],0x3f800000
 or DWORD PTR [ecx+0x170],0x8000
 pop ebp
 ret 8
.Lcalculate:
 {load} xor edx,edx
 div DWORD PTR [ecx+0x104]
 movd xmm1,eax
 inc eax
 cvtdq2ps xmm1,xmm1
 movd xmm0,edx
 mulss xmm1,DWORD PTR [ecx+0x100]
 cvtdq2ps xmm0,xmm0
 mulss xmm0,DWORD PTR [ecx+0xfc]
 movss DWORD PTR [ecx+0x84],xmm1
 movd xmm1,eax
 lea eax,[edx+1]
 movss DWORD PTR [ecx+0x80],xmm0
 movd xmm0,eax
 cvtdq2ps xmm0,xmm0
 cvtdq2ps xmm1,xmm1
 mulss xmm0,DWORD PTR [ecx+0xfc]
 mulss xmm1,DWORD PTR [ecx+0x100]
 movss DWORD PTR [ecx+0x88],xmm0
 movss DWORD PTR [ecx+0x8c],xmm1
 movss xmm0,DWORD PTR [ecx+0x160]
 comiss xmm0,DWORD PTR [0xa063ec]
 jb .Ldirty
 addss xmm0,DWORD PTR [ecx+0x80]
 movss DWORD PTR [ecx+0x80],xmm0
 movss xmm0,DWORD PTR [ecx+0x164]
 addss xmm0,DWORD PTR [ecx+0x84]
 movss DWORD PTR [ecx+0x84],xmm0
 movss xmm0,DWORD PTR [ecx+0x160]
 addss xmm0,DWORD PTR [ecx+0x88]
 movss DWORD PTR [ecx+0x88],xmm0
 movss xmm0,DWORD PTR [ecx+0x164]
 addss xmm0,xmm1
 movss DWORD PTR [ecx+0x8c],xmm0
.Ldirty:
 or DWORD PTR [ecx+0x170],0x8000
.Lreturn:
 pop ebp
 ret 8
.section .note.GNU-stack,"",@progbits
