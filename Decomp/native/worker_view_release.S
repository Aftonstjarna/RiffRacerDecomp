# Mechanically transcribed reference evidence; not a source or behavioral recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x421e00,0x421e4c); callees and object layout are external.
.intel_syntax noprefix
.code32
.text
.global original_worker_view_release
.equ detach,0x457ce0
original_worker_view_release:
 push ebx
 mov.s ebx,ecx
 cmp DWORD PTR [ebx+0x14],0
 je finish_detach
 push esi
 push edi
 lea esi,[ebx+0x18]
 mov edi,4
loop_detach:
 mov eax,DWORD PTR [esi]
 test eax,eax
 je next_detach
 mov ecx,DWORD PTR [ebx+0x14]
 push eax
 call detach
next_detach:
 add esi,4
 dec edi
 jne loop_detach
 pop edi
 pop esi
finish_detach:
 mov edx,DWORD PTR [ebx+0x14]
 test edx,edx
 je done
 mov eax,DWORD PTR [edx]
 mov ecx,DWORD PTR [eax+4]
 add.s ecx,edx
 dec DWORD PTR [ecx+4]
 jne clear
 mov eax,DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
clear:
 mov DWORD PTR [ebx+0x14],0
done:
 pop ebx
 ret
.section .note.GNU-stack,"",@progbits
