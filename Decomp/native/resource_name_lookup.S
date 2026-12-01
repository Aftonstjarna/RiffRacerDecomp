.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x419ec0, length 0x18d; byte evidence, not semantic or source certification.
.equ handle_construct,0x426a30
.equ singleton_get,0x417270
.equ pool_construct,0x417810
.equ handle_destroy,0x426be0
.global original_resource_name_lookup
original_resource_name_lookup:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x8fd8a0
 mov eax,fs:0
 push eax
 sub esp,0x14
 push ebx
 push esi
 push edi
 mov eax,ds:0xbaabc0
 {load} xor eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 push ecx
 lea ecx,[ebp-0x20]
 call handle_construct
 mov DWORD PTR [ebp-0x1c],0
 mov DWORD PTR [ebp-4],0
 mov DWORD PTR [ebp-0x10],-1
 call singleton_get
 {load} xor edi,edi
 movsx eax,WORD PTR [eax+0x34]
 mov [ebp-0x14],eax
 test eax,eax
 je Lfd3
 mov esi,DWORD PTR ds:0xc0d3f8
 mov ebx,DWORD PTR ds:0xbfcb38
Lf28:
 test esi,esi
 jne Lf78
 push 0x58
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,4
 mov [ebp-0x18],esi
 mov BYTE PTR [ebp-4],1
 test esi,esi
 je Lf66
 push 0xbaac48
 lea ecx,[esi+4]
 mov WORD PTR [esi],0x100
 mov BYTE PTR [esi+2],0x5c
 call pool_construct
 mov WORD PTR [esi+0x54],0x100
 mov BYTE PTR [esi+0x56],0x5c
 jmp Lf68
Lf66:
 {load} xor esi,esi
Lf68:
 mov BYTE PTR [ebp-4],0
 mov ebx,DWORD PTR ds:0xbfcb38
 mov DWORD PTR ds:0xc0d3f8,esi
Lf78:
 mov eax,[esi+0x2c]
 mov edx,[esi+0x28]
 {load} sub eax,edx
 sar eax,3
 {load} cmp eax,edi
 jbe L1042
 mov ecx,[ebp-0x20]
 mov eax,[edx+edi*8]
 add ecx,4
 add eax,4
 {load} add ecx,ebx
 {load} add eax,ebx
 jmp Lfa0
 {disp8} lea ecx,[ecx]
Lfa0:
 mov dl,[eax]
 cmp dl,[ecx]
 jne Lfc0
 test dl,dl
 je Lfbc
 mov dl,[eax+1]
 cmp dl,[ecx+1]
 jne Lfc0
 add eax,2
 add ecx,2
 test dl,dl
 jne Lfa0
Lfbc:
 {load} xor eax,eax
 jmp Lfc5
Lfc0:
 {load} sbb eax,eax
 or eax,1
Lfc5:
 test eax,eax
 je Lff0
 inc edi
 cmp edi,[ebp-0x14]
 jb Lf28
Lfd3:
 lea ecx,[ebp-0x20]
 call handle_destroy
 mov eax,[ebp-0x10]
 mov ecx,[ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret
Lff0:
 test esi,esi
 jne L1036
 push 0x58
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,4
 mov [ebp-0x18],esi
 mov BYTE PTR [ebp-4],2
 test esi,esi
 je L102e
 push 0xbaac48
 lea ecx,[esi+4]
 mov WORD PTR [esi],0x100
 mov BYTE PTR [esi+2],0x5c
 call pool_construct
 mov WORD PTR [esi+0x54],0x100
 mov BYTE PTR [esi+0x56],0x5c
 jmp L1030
L102e:
 {load} xor esi,esi
L1030:
 mov DWORD PTR ds:0xc0d3f8,esi
L1036:
 mov eax,[esi+0x10]
 movsx eax,WORD PTR [eax+edi*2]
 mov [ebp-0x10],eax
 jmp Lfd3
L1042:
 push 0x999ec8
 call DWORD PTR ds:0x92d16c
.section .note.GNU-stack,"",@progbits
