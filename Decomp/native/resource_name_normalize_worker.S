# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x41a850,0x41a99b); excludes padding and exception handlers.
.intel_syntax noprefix
.code32
.text
.global original_resource_name_normalize_worker
original_resource_name_normalize_worker:
.L41a850:
 push   ebp
.L41a851:
 {load} mov    ebp,esp
.L41a853:
 push   0xffffffff
.L41a855:
 push   0x8fd915
.L41a85a:
 mov    eax,fs:0x0
.L41a860:
 push   eax
.L41a861:
 sub    esp,0x14
.L41a864:
 push   ebx
.L41a865:
 push   esi
.L41a866:
 push   edi
.L41a867:
 mov    eax,ds:0xbaabc0
.L41a86c:
 {load} xor    eax,ebp
.L41a86e:
 push   eax
.L41a86f:
 lea    eax,[ebp-0xc]
.L41a872:
 mov    fs:0x0,eax
.L41a878:
 {load} mov    edi,ecx
.L41a87a:
 mov    DWORD PTR [ebp-0x1c],edi
.L41a87d:
 mov    DWORD PTR [ebp-0x4],0x0
.L41a884:
 mov    DWORD PTR [ebp-0x14],0x0
.L41a88b:
 mov    DWORD PTR [edi+0x14],0xf
.L41a892:
 mov    DWORD PTR [edi+0x10],0x0
.L41a899:
 mov    BYTE PTR [edi],0x0
.L41a89c:
 cmp    BYTE PTR [edx],0x0
.L41a89f:
 jne .L41a8a5
.L41a8a1:
 {load} xor    ecx,ecx
.L41a8a3:
 jmp .L41a8b9
.L41a8a5:
 {load} mov    ecx,edx
.L41a8a7:
 lea    esi,[ecx+0x1]
.L41a8aa:
 {disp32} lea    ebx,[ebx+0x0]
.L41a8b0:
 mov    al,BYTE PTR [ecx]
.L41a8b2:
 inc    ecx
.L41a8b3:
 test   al,al
.L41a8b5:
 jne .L41a8b0
.L41a8b7:
 {load} sub    ecx,esi
.L41a8b9:
 push   ecx
.L41a8ba:
 push   edx
.L41a8bb:
 {load} mov    ecx,edi
.L41a8bd:
 call target_416520
.L41a8c2:
 mov    DWORD PTR [ebp-0x4],0x0
.L41a8c9:
 {load} xor    ecx,ecx
.L41a8cb:
 mov    edx,DWORD PTR [edi+0x10]
.L41a8ce:
 mov    DWORD PTR [ebp-0x14],0x1
.L41a8d5:
 mov    DWORD PTR [ebp-0x18],edx
.L41a8d8:
 mov    DWORD PTR [ebp-0x10],ecx
.L41a8db:
 test   edx,edx
.L41a8dd:
 je .L41a987
.L41a8e3:
 cmp    DWORD PTR [edi+0x14],0x10
.L41a8e7:
 jb .L41a8ed
.L41a8e9:
 mov    eax,DWORD PTR [edi]
.L41a8eb:
 jmp .L41a8ef
.L41a8ed:
 {load} mov    eax,edi
.L41a8ef:
 mov    esi,DWORD PTR ds:0xc0d3e0
.L41a8f5:
 movsx  ebx,BYTE PTR [eax+ecx*1]
.L41a8f9:
 test   esi,esi
.L41a8fb:
 jne .L41a94c
.L41a8fd:
 push   0x58
.L41a8ff:
 call   DWORD PTR ds:0x92d4b4
.L41a905:
 {load} mov    esi,eax
.L41a907:
 add    esp,0x4
.L41a90a:
 mov    DWORD PTR [ebp-0x20],esi
.L41a90d:
 mov    DWORD PTR [ebp-0x4],0x1
.L41a914:
 test   esi,esi
.L41a916:
 je .L41a93a
.L41a918:
 push   0xbaac9c
.L41a91d:
 lea    ecx,[esi+0x4]
.L41a920:
 mov    WORD PTR [esi],0x100
.L41a925:
 mov    BYTE PTR [esi+0x2],0x5c
.L41a929:
 call target_417810
.L41a92e:
 mov    WORD PTR [esi+0x54],0x100
.L41a934:
 mov    BYTE PTR [esi+0x56],0x5c
.L41a938:
 jmp .L41a93c
.L41a93a:
 {load} xor    esi,esi
.L41a93c:
 mov    ecx,DWORD PTR [ebp-0x10]
.L41a93f:
 mov    edx,DWORD PTR [ebp-0x18]
.L41a942:
 mov    BYTE PTR [ebp-0x4],0x0
.L41a946:
 mov    DWORD PTR ds:0xc0d3e0,esi
.L41a94c:
 cmp    BYTE PTR [esi+0x54],0x0
.L41a950:
 jne .L41a95d
.L41a952:
 lea    eax,[ebx-0x41]
.L41a955:
 cmp    eax,0x19
.L41a958:
 ja .L41a95d
.L41a95a:
 add    ebx,0x20
.L41a95d:
 cmp    BYTE PTR [esi+0x55],0x0
.L41a961:
 je .L41a96c
.L41a963:
 cmp    ebx,0x5c
.L41a966:
 jne .L41a96c
.L41a968:
 movsx  ebx,BYTE PTR [esi+0x56]
.L41a96c:
 cmp    DWORD PTR [edi+0x14],0x10
.L41a970:
 jb .L41a976
.L41a972:
 mov    eax,DWORD PTR [edi]
.L41a974:
 jmp .L41a978
.L41a976:
 {load} mov    eax,edi
.L41a978:
 mov    BYTE PTR [eax+ecx*1],bl
.L41a97b:
 inc    ecx
.L41a97c:
 mov    DWORD PTR [ebp-0x10],ecx
.L41a97f:
 {load} cmp    ecx,edx
.L41a981:
 jb .L41a8e3
.L41a987:
 {load} mov    eax,edi
.L41a989:
 mov    ecx,DWORD PTR [ebp-0xc]
.L41a98c:
 mov    DWORD PTR fs:0x0,ecx
.L41a993:
 pop    ecx
.L41a994:
 pop    edi
.L41a995:
 pop    esi
.L41a996:
 pop    ebx
.L41a997:
 {load} mov    esp,ebp
.L41a999:
 pop    ebp
.L41a99a:
 ret
.equ target_416520,0x416520
.equ target_417810,0x417810
.section .note.GNU-stack,"",@progbits
