.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence from Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# Original VA 0x41abf0, size 0x14b; byte comparison does not establish semantic recovery.
# External calls, globals and exception metadata remain dependencies.
.equ target_416520,0x416520
.equ target_417810,0x417810
.global original_resource_name_normalize_41abf0
original_resource_name_normalize_41abf0:
 push ebp
 {load} mov ebp,esp
 push 0xffffffff
 push 0x8fd915
 mov eax,fs:0x0
 push eax
 sub esp,0x14
 push ebx
 push esi
 push edi
 mov eax,ds:0xbaabc0
 {load} xor eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0x0,eax
 {load} mov edi,ecx
 mov DWORD PTR [ebp-0x1c],edi
 mov DWORD PTR [ebp-0x4],0x0
 mov DWORD PTR [ebp-0x14],0x0
 mov DWORD PTR [edi+0x14],0xf
 mov DWORD PTR [edi+0x10],0x0
 mov BYTE PTR [edi],0x0
 cmp BYTE PTR [edx],0x0
 jne .L41ac45
 {load} xor ecx,ecx
 jmp .L41ac59
.L41ac45:
 {load} mov ecx,edx
 lea esi,[ecx+0x1]
 {disp32} lea ebx,[ebx+0x0]
.L41ac50:
 mov al,BYTE PTR [ecx]
 inc ecx
 test al,al
 jne .L41ac50
 {load} sub ecx,esi
.L41ac59:
 push ecx
 push edx
 {load} mov ecx,edi
 call target_416520
 mov DWORD PTR [ebp-0x4],0x0
 {load} xor ecx,ecx
 mov edx,DWORD PTR [edi+0x10]
 mov DWORD PTR [ebp-0x14],0x1
 mov DWORD PTR [ebp-0x18],edx
 mov DWORD PTR [ebp-0x10],ecx
 test edx,edx
 je .L41ad27
.L41ac83:
 cmp DWORD PTR [edi+0x14],0x10
 jb .L41ac8d
 mov eax,DWORD PTR [edi]
 jmp .L41ac8f
.L41ac8d:
 {load} mov eax,edi
.L41ac8f:
 mov esi,DWORD PTR ds:0xc0d3dc
 movsx ebx,BYTE PTR [eax+ecx*1]
 test esi,esi
 jne .L41acec
 push 0x58
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,0x4
 mov DWORD PTR [ebp-0x20],esi
 mov DWORD PTR [ebp-0x4],0x1
 test esi,esi
 je .L41acda
 push 0xbaac7c
 lea ecx,[esi+0x4]
 mov WORD PTR [esi],0x100
 mov BYTE PTR [esi+0x2],0x5c
 call target_417810
 mov WORD PTR [esi+0x54],0x100
 mov BYTE PTR [esi+0x56],0x5c
 jmp .L41acdc
.L41acda:
 {load} xor esi,esi
.L41acdc:
 mov ecx,DWORD PTR [ebp-0x10]
 mov edx,DWORD PTR [ebp-0x18]
 mov BYTE PTR [ebp-0x4],0x0
 mov DWORD PTR ds:0xc0d3dc,esi
.L41acec:
 cmp BYTE PTR [esi+0x54],0x0
 jne .L41acfd
 lea eax,[ebx-0x41]
 cmp eax,0x19
 ja .L41acfd
 add ebx,0x20
.L41acfd:
 cmp BYTE PTR [esi+0x55],0x0
 je .L41ad0c
 cmp ebx,0x5c
 jne .L41ad0c
 movsx ebx,BYTE PTR [esi+0x56]
.L41ad0c:
 cmp DWORD PTR [edi+0x14],0x10
 jb .L41ad16
 mov eax,DWORD PTR [edi]
 jmp .L41ad18
.L41ad16:
 {load} mov eax,edi
.L41ad18:
 mov BYTE PTR [eax+ecx*1],bl
 inc ecx
 mov DWORD PTR [ebp-0x10],ecx
 {load} cmp ecx,edx
 jb .L41ac83
.L41ad27:
 {load} mov eax,edi
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0x0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
