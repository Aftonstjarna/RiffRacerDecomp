# Mechanically transcribed reference evidence, not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x418460,0x418533); excludes padding and exception handlers.
.intel_syntax noprefix
.code32
.text
.global original_resource_name_handle_construct
.equ string_construct,0x41a850
.equ name_find,0x41a600
.equ name_insert,0x41a790
.equ manager_get,0x417420
.equ check_cookie,0x8f8958
original_resource_name_handle_construct:
 push ebp
 mov.s ebp,esp
 and esp,0xfffffff8
 push -1
 push 0x8fd828
 mov eax,fs:0
 push eax
 sub esp,0x24
 mov eax,DWORD PTR ds:0xbaabc0
 xor.s eax,esp
 mov DWORD PTR [esp+0x1c],eax
 push esi
 push edi
 mov eax,DWORD PTR ds:0xbaabc0
 xor.s eax,esp
 push eax
 lea eax,[esp+0x30]
 mov fs:0,eax
 mov.s edi,ecx
 mov edx,DWORD PTR [ebp+8]
 mov DWORD PTR [edi],0xffffffff
 test.s edx,edx
 je .done
 cmp BYTE PTR [edx],0
 je .done
 lea ecx,[esp+0x10]
 call string_construct
 mov DWORD PTR [esp+0x38],0
 lea ecx,[esp+0x10]
 cmp DWORD PTR [esp+0x24],0x10
 cmovae ecx,DWORD PTR [esp+0x10]
 call name_find
 test.s eax,eax
 jns .found
 cmp DWORD PTR [esp+0x24],0x10
 lea ecx,[esp+0x10]
 cmovae ecx,DWORD PTR [esp+0x10]
 call name_insert
.found:
 mov DWORD PTR [edi],eax
 mov.s esi,eax
 call manager_get
 mov.s edx,eax
 mov eax,DWORD PTR [edx+4]
 movsx ecx,WORD PTR [eax+esi*2]
 mov eax,DWORD PTR [edx+0x28]
 inc DWORD PTR [eax+ecx*8+4]
 cmp DWORD PTR [esp+0x24],0x10
 jb .done
 push DWORD PTR [esp+0x10]
 call DWORD PTR ds:0x92d4b0
 add esp,4
.done:
 mov.s eax,edi
 mov ecx,DWORD PTR [esp+0x30]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 mov ecx,DWORD PTR [esp+0x1c]
 xor.s ecx,esp
 call check_cookie
 mov.s esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
