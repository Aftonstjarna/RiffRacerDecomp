# Mechanically transcribed reference evidence; no behavioral or source recovery claim.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x49f090,0x49f0b8); caller 0x49c944; padding excluded.
.intel_syntax noprefix
.code32
.text
.global original_graphics_slot16_copy_range
original_graphics_slot16_copy_range:
 push ebp
 mov.s ebp,esp
 mov eax,DWORD PTR [ebp+8]
 cmp.s ecx,edx
 je .done
 {disp32} lea ebx,[ebx+0]
.loop:
 test eax,eax
 je .next
 movdqu xmm0,XMMWORD PTR [ecx]
 movdqu XMMWORD PTR [eax],xmm0
.next:
 add ecx,0x10
 add eax,0x10
 cmp.s ecx,edx
 jne .loop
.done:
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
