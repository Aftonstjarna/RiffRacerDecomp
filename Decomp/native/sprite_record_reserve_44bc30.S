.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x44bc30, 0xf5 bytes.
# Byte equality is not semantic recovery; external calls, globals, and SEH metadata remain dependencies.
.equ copy_records,0x44be90
.equ release_records,0x44bdd0
.equ exception_dispatch,0x8f8d5a
.global original_sprite_record_reserve_44bc30
original_sprite_record_reserve_44bc30:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x8ff790
 mov eax,fs:0
 push eax
 sub esp,8
 push ebx
 push esi
 push edi
 mov eax,ds:0xbaabc0
 {load} xor eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 mov [ebp-0x10],esp
 {load} mov ebx,ecx
 mov edi,[ebp+8]
 {load} xor esi,esi
 mov [ebp-0x14],esi
 test edi,edi
 je .Lallocated
 cmp edi,0xccccccc
 ja .Lbad
 lea eax,[edi+edi*4]
 shl eax,2
 push eax
 call DWORD PTR ds:0x92d4b4
 {load} mov esi,eax
 add esp,4
 mov [ebp-0x14],esi
 test esi,esi
 jne .Lallocated
.Lbad:
 call DWORD PTR ds:0x92d164
.Lallocated:
 mov DWORD PTR [ebp-4],0
 push DWORD PTR [ebp+8]
 mov edx,[ebx+4]
 mov ecx,[ebx]
 sub esp,8
 push esi
 call copy_records
 mov DWORD PTR [ebp-4],-1
 mov eax,0x66666667
 mov ecx,[ebx+4]
 add esp,0x10
 sub ecx,[ebx]
 imul ecx
 mov eax,[ebx]
 sar edx,3
 {load} mov ecx,edx
 shr ecx,0x1f
 {load} add ecx,edx
 mov [ebp+8],ecx
 test eax,eax
 je .Lreplace
 push DWORD PTR [ebx+4]
 push eax
 call release_records
 push DWORD PTR [ebx]
 call DWORD PTR ds:0x92d4b0
 mov ecx,[ebp+8]
 add esp,4
.Lreplace:
 lea eax,[edi+edi*4]
 mov [ebx],esi
 lea eax,[esi+eax*4]
 mov [ebx+8],eax
 lea eax,[ecx+ecx*4]
 lea eax,[esi+eax*4]
 mov [ebx+4],eax
 mov ecx,[ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret 4
# Exception cleanup continuation immediately follows the normal return.
 push DWORD PTR [ebp-0x14]
 call DWORD PTR ds:0x92d4b0
 add esp,4
 push 0
 push 0
 call exception_dispatch
.section .note.GNU-stack,"",@progbits
