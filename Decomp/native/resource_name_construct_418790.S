.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x418790, 0xd3 bytes.
# Byte equality is not semantic recovery; external calls, globals, and SEH metadata remain dependencies.
.equ helper_make,0x41abf0
.equ helper_find,0x41a9a0
.equ helper_insert,0x41ab30
.equ helper_pool,0x4174b0
.equ helper_cookie,0x8f8958
.global original_resource_name_construct_418790
original_resource_name_construct_418790:
 push ebp
 {load} mov ebp,esp
 and esp,-8
 push -1
 push 0x8fd828
 mov eax,fs:0
 push eax
 sub esp,0x24
 mov eax,ds:0xbaabc0
 {load} xor eax,esp
 mov [esp+0x1c],eax
 push esi
 push edi
 mov eax,ds:0xbaabc0
 {load} xor eax,esp
 push eax
 lea eax,[esp+0x30]
 mov fs:0,eax
 {load} mov edi,ecx
 mov edx,[ebp+8]
 mov DWORD PTR [edi],-1
 test edx,edx
 je .Ldone
 cmp BYTE PTR [edx],0
 je .Ldone
 lea ecx,[esp+0x10]
 call helper_make
 mov DWORD PTR [esp+0x38],0
 lea ecx,[esp+0x10]
 cmp DWORD PTR [esp+0x24],0x10
 cmovae ecx,[esp+0x10]
 call helper_find
 test eax,eax
 jns .Lfound
 cmp DWORD PTR [esp+0x24],0x10
 lea ecx,[esp+0x10]
 cmovae ecx,[esp+0x10]
 call helper_insert
.Lfound:
 mov [edi],eax
 {load} mov esi,eax
 call helper_pool
 {load} mov edx,eax
 mov eax,[edx+4]
 movsx ecx,WORD PTR [eax+esi*2]
 mov eax,[edx+0x28]
 inc DWORD PTR [eax+ecx*8+4]
 cmp DWORD PTR [esp+0x24],0x10
 jb .Ldone
 push DWORD PTR [esp+0x10]
 call DWORD PTR ds:0x92d4b0
 add esp,4
.Ldone:
 {load} mov eax,edi
 mov ecx,[esp+0x30]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 mov ecx,[esp+0x1c]
 {load} xor ecx,esp
 call helper_cookie
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
