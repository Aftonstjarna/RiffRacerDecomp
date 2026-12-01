.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x457ce0, length 0x118; byte evidence, not a semantic or source certification.
.equ remove_tail,0x457fd0
.global original_worker_slot_remove
original_worker_slot_remove:
 push ebp
 {load} mov ebp,esp
 sub esp,0x10
 push ebx
 {load} mov ebx,ecx
 push edi
 mov [ebp-0x10],ebx
 test DWORD PTR [ebx+0x180],0x1000
 je L07
 mov ecx,DWORD PTR ds:0xc0d408
 mov eax,[ecx]
 call DWORD PTR [eax+0x168]
L07:
 mov edx,[ebx+0x1b4]
 lea edi,[ebx+0x1b0]
 sub edx,[edi]
 {load} xor ecx,ecx
 sar edx,2
 mov [ebp-8],edi
 mov [ebp-0xc],edx
 mov [ebp-4],ecx
 test edx,edx
 je Lf0
 lea ebx,[edx-1]
 push esi
 nop
L30:
 mov eax,[edi]
 lea esi,[eax+ecx*4]
 mov eax,[ebp+8]
 cmp eax,[esi]
 jne Le3
 mov edx,[esi]
 test edx,edx
 je L61
 mov eax,[edx]
 mov ecx,[eax+4]
 {load} add ecx,edx
 dec DWORD PTR [ecx+4]
 jne L58
 mov eax,[ecx]
 push 1
 call DWORD PTR [eax]
L58:
 mov ecx,[ebp-4]
 mov DWORD PTR [esi],0
L61:
 {load} mov esi,ecx
 {load} cmp ecx,ebx
 jae Ld0
L67:
 mov eax,[edi]
 mov edx,[eax+esi*4]
 lea edi,[eax+esi*4]
 cmp edx,[edi+4]
 je L9c
 test edx,edx
 je L8a
 mov eax,[edx]
 mov ecx,[eax+4]
 {load} add ecx,edx
 dec DWORD PTR [ecx+4]
 jne L8a
 mov eax,[ecx]
 push 1
 call DWORD PTR [eax]
L8a:
 mov ecx,[edi+4]
 mov [edi],ecx
 test ecx,ecx
 je L9c
 mov eax,[ecx]
 mov eax,[eax+4]
 inc DWORD PTR [eax+ecx+4]
L9c:
 mov eax,[ebp-0x10]
 mov eax,[eax+0x1b0]
 lea edi,[eax+esi*4]
 mov eax,[edi+4]
 test eax,eax
 je Lc8
 mov ecx,[eax]
 mov ecx,[ecx+4]
 {load} add ecx,eax
 dec DWORD PTR [ecx+4]
 jne Lc1
 mov eax,[ecx]
 push 1
 call DWORD PTR [eax]
Lc1:
 mov DWORD PTR [edi+4],0
Lc8:
 mov edi,[ebp-8]
 inc esi
 {load} cmp esi,ebx
 jb L67
Ld0:
 push ebx
 {load} mov ecx,edi
 call remove_tail
 mov edx,[ebp-0xc]
 mov ecx,[ebp-4]
 dec edx
 mov [ebp-0xc],edx
 dec ebx
Le3:
 inc ecx
 mov [ebp-4],ecx
 {load} cmp ecx,edx
 jb L30
 pop esi
Lf0:
 pop edi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
