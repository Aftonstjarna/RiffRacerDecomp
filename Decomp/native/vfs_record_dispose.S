# Mechanically transcribed reference evidence, NOT high-level recovery.
# Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x598770,0x5987b9); INT3 padding and next function excluded.
# Closed function: entered only at 0x598770 by four direct calls; branches stay
# in range. Calls 0x598ba0 conditionally and frees four fields through imported
# function pointers. Instruction transcription only; object layout and the
# exact meaning of every field are not established here.
.intel_syntax noprefix
.code32
.text
.global original_vfs_record_dispose
original_vfs_record_dispose:
 push ebx
 mov.s ebx,ecx
 test ebx,ebx
 jne .Llive
 lea eax,[ecx-0x66]
 pop ebx
 ret
.Llive:
 cmp DWORD PTR [ebx+0x58],0x0
 je .Lfields
 call 0x598ba0
.Lfields:
 push esi
 mov esi,DWORD PTR ds:0x92d0d4
 push edi
 mov edi,DWORD PTR [ebx]
 push DWORD PTR [edi+0x3c]
 call esi
 push DWORD PTR [edi]
 call esi
 push DWORD PTR [edi+0x6c]
 mov esi,DWORD PTR ds:0x92d3a4
 call esi
 push DWORD PTR [edi+0x70]
 call esi
 push edi
 call esi
 push ebx
 call esi
 add esp,0x10
 xor.s eax,eax
 pop edi
 pop esi
 pop ebx
 ret
.section .note.GNU-stack,"",@progbits
