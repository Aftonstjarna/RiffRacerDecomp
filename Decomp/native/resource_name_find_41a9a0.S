.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence from Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# Original VA 0x41a9a0, size 0x18d; byte comparison does not establish semantic recovery.
# External calls, globals and exception metadata remain dependencies.
.equ target_4174b0,0x4174b0
.equ target_417810,0x417810
.equ target_426a30,0x426a30
.equ target_426be0,0x426be0
.global original_resource_name_find_41a9a0
original_resource_name_find_41a9a0:
 push ebp
 {load} mov ebp,esp
 push 0xffffffff
 push 0x8fd8a0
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
 push ecx
 lea ecx,[ebp-0x20]
 call target_426a30
 mov DWORD PTR [ebp-0x1c],0x0
 mov DWORD PTR [ebp-0x4],0x0
 mov DWORD PTR [ebp-0x10],0xffffffff
 call target_4174b0
 {load} xor edi,edi
 movsx eax,WORD PTR [eax+0x34]
 mov DWORD PTR [ebp-0x14],eax
 test eax,eax
 je .L41aab3
 mov esi,DWORD PTR ds:0xc0d3dc
 mov ebx,DWORD PTR ds:0xbfcb38
.L41aa08:
 test esi,esi
 jne .L41aa58
 push 0x58
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,0x4
 mov DWORD PTR [ebp-0x18],esi
 mov BYTE PTR [ebp-0x4],0x1
 test esi,esi
 je .L41aa46
 push 0xbaac7c
 lea ecx,[esi+0x4]
 mov WORD PTR [esi],0x100
 mov BYTE PTR [esi+0x2],0x5c
 call target_417810
 mov WORD PTR [esi+0x54],0x100
 mov BYTE PTR [esi+0x56],0x5c
 jmp .L41aa48
.L41aa46:
 {load} xor esi,esi
.L41aa48:
 mov BYTE PTR [ebp-0x4],0x0
 mov ebx,DWORD PTR ds:0xbfcb38
 mov DWORD PTR ds:0xc0d3dc,esi
.L41aa58:
 mov eax,DWORD PTR [esi+0x2c]
 mov edx,DWORD PTR [esi+0x28]
 {load} sub eax,edx
 sar eax,0x3
 {load} cmp eax,edi
 jbe .L41ab22
 mov ecx,DWORD PTR [ebp-0x20]
 mov eax,DWORD PTR [edx+edi*8]
 add ecx,0x4
 add eax,0x4
 {load} add ecx,ebx
 {load} add eax,ebx
 jmp .L41aa80
 {disp8} lea ecx,[ecx+0x0]
.L41aa80:
 mov dl,BYTE PTR [eax]
 cmp dl,BYTE PTR [ecx]
 jne .L41aaa0
 test dl,dl
 je .L41aa9c
 mov dl,BYTE PTR [eax+0x1]
 cmp dl,BYTE PTR [ecx+0x1]
 jne .L41aaa0
 add eax,0x2
 add ecx,0x2
 test dl,dl
 jne .L41aa80
.L41aa9c:
 {load} xor eax,eax
 jmp .L41aaa5
.L41aaa0:
 {load} sbb eax,eax
 or eax,0x1
.L41aaa5:
 test eax,eax
 je .L41aad0
 inc edi
 cmp edi,DWORD PTR [ebp-0x14]
 jb .L41aa08
.L41aab3:
 lea ecx,[ebp-0x20]
 call target_426be0
 mov eax,DWORD PTR [ebp-0x10]
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0x0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret
.L41aad0:
 test esi,esi
 jne .L41ab16
 push 0x58
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,0x4
 mov DWORD PTR [ebp-0x18],esi
 mov BYTE PTR [ebp-0x4],0x2
 test esi,esi
 je .L41ab0e
 push 0xbaac7c
 lea ecx,[esi+0x4]
 mov WORD PTR [esi],0x100
 mov BYTE PTR [esi+0x2],0x5c
 call target_417810
 mov WORD PTR [esi+0x54],0x100
 mov BYTE PTR [esi+0x56],0x5c
 jmp .L41ab10
.L41ab0e:
 {load} xor esi,esi
.L41ab10:
 mov DWORD PTR ds:0xc0d3dc,esi
.L41ab16:
 mov eax,DWORD PTR [esi+0x10]
 movsx eax,WORD PTR [eax+edi*2]
 mov DWORD PTR [ebp-0x10],eax
 jmp .L41aab3
.L41ab22:
 push 0x999ec8
 call DWORD PTR ds:0x92d16c
.section .note.GNU-stack,"",@progbits
