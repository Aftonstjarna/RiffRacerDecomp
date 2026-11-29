# Mechanically transcribed reference evidence, not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x457bb0,0x457cdf); excludes padding and exception handlers.
.intel_syntax noprefix
.code32
.text
.global original_viewport_add_content
.equ vector_grow,0x43ef50
original_viewport_add_content:
 push ebp
 mov.s ebp,esp
 push -1
 push 0x8ff4f8
 mov eax,fs:0
 push eax
 push ecx
 push ebx
 push esi
 push edi
 mov eax,DWORD PTR ds:0xbaabc0
 xor.s eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 mov.s esi,ecx
 test DWORD PTR [esi+0x180],0x1000
 je .unlocked
 mov ecx,DWORD PTR ds:0xc0d408
 mov eax,DWORD PTR [ecx]
 call DWORD PTR [eax+0x168]
.unlocked:
 mov eax,DWORD PTR [esi+0x1b4]
 add esi,0x1b0
 mov edi,DWORD PTR [ebp+8]
 xor.s edx,edx
 sub eax,DWORD PTR [esi]
 sar eax,2
 test.s eax,eax
 je .append
 mov ecx,DWORD PTR [esi]
 mov.s edi,edi
.loop:
 cmp DWORD PTR [ecx],edi
 je .finish
 mov eax,DWORD PTR [esi+4]
 inc edx
 sub eax,DWORD PTR [esi]
 add ecx,4
 sar eax,2
 cmp.s edx,eax
 jb .loop
.append:
 mov DWORD PTR [ebp-0x10],edi
 test.s edi,edi
 je .temporary_ready
 mov eax,DWORD PTR [edi]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+edi+4]
.temporary_ready:
 mov DWORD PTR [ebp-4],0
 lea ecx,[ebp-0x10]
 mov eax,DWORD PTR [esi+4]
 cmp.s ecx,eax
 jae .external
 mov ecx,DWORD PTR [esi]
 lea edx,[ebp-0x10]
 cmp.s ecx,edx
 ja .external
 mov.s ebx,edx
 sub.s ebx,ecx
 sar ebx,2
 cmp eax,DWORD PTR [esi+8]
 jne .internal_ready
 push 1
 mov.s ecx,esi
 call vector_grow
.internal_ready:
 mov eax,DWORD PTR [esi]
 lea ecx,[eax+ebx*4]
 mov eax,DWORD PTR [esi+4]
 test.s eax,eax
 je .advance
 mov ecx,DWORD PTR [ecx]
 mov DWORD PTR [eax],ecx
 test.s ecx,ecx
 je .advance
 mov eax,DWORD PTR [ecx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+ecx+4]
 jmp .advance
.external:
 cmp eax,DWORD PTR [esi+8]
 jne .external_ready
 push 1
 mov.s ecx,esi
 call vector_grow
.external_ready:
 mov eax,DWORD PTR [esi+4]
 test.s eax,eax
 je .advance
 mov DWORD PTR [eax],edi
 test.s edi,edi
 je .advance
 mov eax,DWORD PTR [edi]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+edi+4]
.advance:
 add DWORD PTR [esi+4],4
 mov DWORD PTR [ebp-4],-1
 test.s edi,edi
 je .finish
 mov eax,DWORD PTR [edi]
 mov ecx,DWORD PTR [eax+4]
 add.s ecx,edi
 dec DWORD PTR [ecx+4]
 jne .finish
 mov eax,DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
.finish:
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
