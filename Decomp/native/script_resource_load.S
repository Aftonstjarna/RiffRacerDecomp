.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x453150.
.equ format_path,0x452ca0
.equ allocate_buffer,0x8f87c8
.equ check_cookie,0x8f8958
.global original_script_resource_load
original_script_resource_load:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x8ffe2b
 mov eax,fs:0
 push eax
 sub esp,0x108
 mov eax,ds:0xbaabc0
 {load} xor eax,ebp
 mov [ebp-0x10],eax
 push ebx
 push esi
 push edi
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 {load} mov esi,ecx
 push DWORD PTR ds:0x9f8d64
 mov edi,[ebp+0x8]
 lea eax,[ebp-0x110]
 push edi
 push 0x9fa4b0
 push 0x100
 push eax
 call format_path
 mov ecx,DWORD PTR ds:0xc0d414
 lea edx,[ebp-0x110]
 add esp,0x14
 mov eax,[ecx]
 push edx
 mov eax,[eax+0x18]
 call eax
 test al,al
 jne .Lopen
 push DWORD PTR ds:0x9f8d64
 lea eax,[ebp-0x110]
 push edi
 push 0x9fa4c0
 push 0x100
 push eax
 call format_path
 mov ecx,DWORD PTR ds:0xc0d414
 lea edx,[ebp-0x110]
 add esp,0x14
 mov eax,[ecx]
 push edx
 mov eax,[eax+0x18]
 call eax
 test al,al
 je .Lexit
.Lopen:
 mov ecx,DWORD PTR ds:0xc0d414
 lea edx,[ebp-0x110]
 push 1
 push edx
 lea edx,[ebp-0x114]
 mov eax,[ecx]
 push edx
 call DWORD PTR [eax+0x4]
 mov DWORD PTR [ebp-0x4],0
 mov ecx,[ebp-0x114]
 test ecx,ecx
 je .Lfail
 mov eax,[ecx]
 mov eax,[eax+0x4]
 call eax
 test al,al
 je .Lreload_fail
 mov ecx,[ebp-0x114]
 mov eax,[ecx]
 call DWORD PTR [eax+0x18]
 mov [esi+0x20],eax
 inc eax
 push eax
 call allocate_buffer
 add esp,4
 mov [esi+0x1c],eax
 test eax,eax
 je .Lreload_fail
 mov ecx,[ebp-0x114]
 mov edi,[esi+0x20]
 push edi
 push eax
 mov edx,[ecx]
 call DWORD PTR [edx+0x8]
 {load} cmp eax,edi
 jne .Lreload_fail
 mov eax,[esi+0x1c]
 cmp BYTE PTR [eax],0x1b
 jne .Lterminate
 cmp BYTE PTR [eax+1],0x4c
 jne .Lterminate
 cmp BYTE PTR [eax+2],0x75
 jne .Lterminate
 cmp BYTE PTR [eax+3],0x61
 je .Lsuccess
.Lterminate:
 mov BYTE PTR [eax+edi],0
 inc DWORD PTR [esi+0x20]
.Lsuccess:
 mov ecx,[ebp-0x114]
 mov bl,1
 jmp .Lrelease
.Lreload_fail:
 mov ecx,[ebp-0x114]
.Lfail:
 mov DWORD PTR [esi+0x20],0
 {load} xor bl,bl
.Lrelease:
 mov DWORD PTR [ebp-0x4],-1
 test ecx,ecx
 je .Lresult
 dec DWORD PTR [ecx+4]
 cmp DWORD PTR [ecx+4],0
 jne .Lresult
 mov edx,[ecx]
 push 1
 call DWORD PTR [edx]
.Lresult:
 {load} mov al,bl
.Lexit:
 mov ecx,[ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 mov ecx,[ebp-0x10]
 {load} xor ecx,ebp
 call check_cookie
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
