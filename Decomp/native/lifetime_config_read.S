# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA [0x44e470,0x44e5ce); imports and original literals/table remain external.
.intel_syntax noprefix
.code32
.text
.global original_lifetime_config_read
.equ array_new,0x8f87c8
original_lifetime_config_read:
 push ebp
 mov.s ebp,esp
 sub esp,0x10
 push ebx
 push esi
 mov esi,DWORD PTR ds:[0x92d3cc]
 lea eax,[ebp-8]
 push 0x9fa078
 push 0x9fa090
 {load} xor bl,bl
 mov DWORD PTR [ebp-0x10],ecx
 push eax
 mov BYTE PTR [ebp-1],bl
 mov DWORD PTR [ebp-8],0
 call esi
 add esp,0xc
 test eax,eax
 je .opened
 push 0x9fa078
 lea eax,[ebp-8]
 push 0x9fa080
 push eax
 call esi
 add esp,0xc
 test eax,eax
 jne .finish
.opened:
 mov eax,DWORD PTR [ebp-8]
 test eax,eax
 je .finish
 push edi
 mov edi,DWORD PTR ds:[0x92d3c0]
 push 2
 push 0
 push eax
 call edi
 add esp,0xc
 test eax,eax
 jne .close
 push DWORD PTR [ebp-8]
 call DWORD PTR ds:[0x92d3c4]
 mov.s esi,eax
 add esp,4
 test esi,esi
 jle .close
 push 0
 push 0
 push DWORD PTR [ebp-8]
 call edi
 add esp,0xc
 test eax,eax
 jne .close
 lea eax,[esi+1]
 push eax
 call array_new
 mov.s ebx,eax
 add esp,4
 test ebx,ebx
 je .restore_result
 push DWORD PTR [ebp-8]
 push esi
 push 1
 push ebx
 call DWORD PTR ds:[0x92d3c8]
 add esp,0x10
 {load} cmp eax,esi
 jne .free
 {load} xor esi,esi
 mov BYTE PTR [eax+ebx],0
 cmp DWORD PTR ds:[0x99a0c0],esi
 je .free
 mov edi,0x99a0c0
 {disp32} lea ebx,[ebx]
.loop:
 mov edx,DWORD PTR [edi]
 mov.s ecx,edx
 lea eax,[ecx+1]
 mov DWORD PTR [ebp-0xc],eax
 {disp32} lea ebx,[ebx]
.length:
 mov al,BYTE PTR [ecx]
 inc ecx
 test al,al
 jne .length
 sub ecx,DWORD PTR [ebp-0xc]
 push ecx
 push ebx
 push edx
 call DWORD PTR ds:[0x92d3d4]
 add esp,0xc
 test eax,eax
 je .found
 inc esi
 lea eax,[esi+esi*2]
 cmp DWORD PTR [eax*4+0x99a0c0],0
 lea edi,[eax*4+0x99a0c0]
 jne .loop
 jmp .free
.found:
 mov ecx,DWORD PTR [ebp-0x10]
 mov eax,DWORD PTR [edi+4]
 mov BYTE PTR [ebp-1],1
 mov DWORD PTR [ecx+0x24],eax
 movzx eax,BYTE PTR [edi+8]
 mov BYTE PTR [ecx+0x28],al
 movzx eax,BYTE PTR [edi+9]
 mov BYTE PTR [ecx+0x29],al
.free:
 push ebx
 call DWORD PTR ds:[0x92d4a0]
 add esp,4
.restore_result:
 mov bl,BYTE PTR [ebp-1]
.close:
 push DWORD PTR [ebp-8]
 call DWORD PTR ds:[0x92d470]
 add esp,4
 pop edi
.finish:
 pop esi
 mov.s al,bl
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
