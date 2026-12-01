# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x52c9b0,0x52c9ec); INT3 padding excluded.
# Record40 destination-range copy loop: ECX=source begin, EDX=source end, [ESP+4]=destination.
.intel_syntax noprefix
.code32
.text
.global original_record40_range_copy_52c9b0
original_record40_range_copy_52c9b0:
 push ebp
 mov.s ebp,esp
 mov eax,DWORD PTR [ebp+0x8]
 {load} cmp ecx,edx
 je .L52c9ea
 {disp32} lea ebx,[ebx+0x0]
.L52c9c0:
 test eax,eax
 je .L52c9e0
 movdqu xmm0,XMMWORD PTR [ecx]
 movdqu XMMWORD PTR [eax],xmm0
 movdqu xmm0,XMMWORD PTR [ecx+0x10]
 movdqu XMMWORD PTR [eax+0x10],xmm0
 movq xmm0,QWORD PTR [ecx+0x20]
 movq QWORD PTR [eax+0x20],xmm0
.L52c9e0:
 add ecx,0x28
 add eax,0x28
 {load} cmp ecx,edx
 jne .L52c9c0
.L52c9ea:
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
