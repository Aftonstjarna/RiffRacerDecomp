# Mechanically transcribed reference evidence; not semantic or source recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x5981c0,0x598265); relies on original reader at 0x597fc0 and its external state.
.intel_syntax noprefix
.code32
.text
.global original_archive_read_le32
.equ archive_read,0x597fc0
original_archive_read_le32:
 push ebp
 mov.s ebp,esp
 push ecx
 push ebx
 push esi
 push edi
 push ecx
 mov.s ebx,edx
 mov.s edi,ecx
 push 1
 lea edx,[ebp-1]
 call archive_read
 add esp,8
 cmp eax,1
 jne .zero1
 movzx esi,BYTE PTR [ebp-1]
 jmp .next1
.zero1:
 xor.s esi,esi
.next1:
 push ecx
 push 1
 lea edx,[ebp-1]
 mov.s ecx,edi
 call archive_read
 add esp,8
 cmp eax,1
 jne .zero2
 movzx eax,BYTE PTR [ebp-1]
 jmp .next2
.zero2:
 xor.s eax,eax
.next2:
 push ecx
 shl eax,8
 lea edx,[ebp-1]
 push 1
 mov.s ecx,edi
 add.s esi,eax
 call archive_read
 add esp,8
 cmp eax,1
 jne .zero3
 movzx eax,BYTE PTR [ebp-1]
 jmp .next3
.zero3:
 xor.s eax,eax
.next3:
 push ecx
 shl eax,16
 lea edx,[ebp-1]
 push 1
 mov.s ecx,edi
 add.s esi,eax
 call archive_read
 add esp,8
 cmp eax,1
 jne .zero4
 movzx eax,BYTE PTR [ebp-1]
 shl eax,24
 add.s eax,esi
 mov DWORD PTR [ebx],eax
 xor.s eax,eax
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.zero4:
 xor.s eax,eax
 shl eax,24
 add.s eax,esi
 pop edi
 mov DWORD PTR [ebx],eax
 xor.s eax,eax
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
