# Mechanically transcribed reference evidence; no behavioral or source recovery claim.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x49f0c0,0x49f118); caller 0x49c9c5; dependency 0x427010 and padding excluded.
.intel_syntax noprefix
.code32
.text
.global original_graphics_record68_copy_range
.equ COPY_MEMBER,0x427010
original_graphics_record68_copy_range:
 push ebp
 mov.s ebp,esp
 push ebx
 mov.s ebx,edx
 cmp.s ecx,ebx
 je .empty
 push esi
 mov esi,DWORD PTR [ebp+8]
 push edi
 lea edi,[ecx+0x34]
.loop:
 test esi,esi
 je .next
 mov eax,DWORD PTR [edi-0x34]
 lea ecx,[esi+4]
 mov DWORD PTR [esi],eax
 lea eax,[edi-0x30]
 push eax
 call COPY_MEMBER
 mov eax,DWORD PTR [edi]
 mov DWORD PTR [esi+0x34],eax
 mov eax,DWORD PTR [edi+4]
 mov DWORD PTR [esi+0x38],eax
 mov eax,DWORD PTR [edi+8]
 mov DWORD PTR [esi+0x3c],eax
 mov eax,DWORD PTR [edi+0xc]
 mov DWORD PTR [esi+0x40],eax
.next:
 add edi,0x44
 add esi,0x44
 lea eax,[edi-0x34]
 cmp.s eax,ebx
 jne .loop
 pop edi
 mov.s eax,esi
 pop esi
 pop ebx
 pop ebp
 ret
.empty:
 mov eax,DWORD PTR [ebp+8]
 pop ebx
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
