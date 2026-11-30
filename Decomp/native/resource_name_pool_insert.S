# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA [0x41a790,0x41a842); excludes alignment and external SEH handlers.
# Calls and global state retain original addresses; byte equality does not establish semantics.
.intel_syntax noprefix
.code32
.text
.global original_resource_name_pool_insert
.equ allocate,0x8f87c8
.equ zero_memory,0x8f8d7e
.equ pool_string_allocate,0x426a30
.equ manager_get,0x417420
.equ manager_insert,0x41bf60
.equ pool_slot_release,0x426be0
original_resource_name_pool_insert:
 push ebp
 mov.s ebp,esp
 push -1
 push 0x8fd8c8
 mov eax,fs:0
 push eax
 sub esp,0xc
 push esi
 mov eax,DWORD PTR [0xbaabc0]
 xor.s eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 mov.s esi,ecx
 cmp DWORD PTR [0xbfcb38],0
 mov DWORD PTR [ebp-0x14],0
 jne initialized
 push 0x20000
 call allocate
 push 0x20000
 push 0
 push eax
 mov DWORD PTR [0xbfcb38],eax
 call zero_memory
 mov eax,DWORD PTR [0xbfcb38]
 add esp,0x10
 mov DWORD PTR [eax],0x80000001
 mov eax,DWORD PTR [0xbfcb38]
 mov DWORD PTR [eax+8],0x4000bfff
initialized:
 mov DWORD PTR [ebp-0x10],0
 push esi
 lea ecx,[ebp-0x14]
 mov DWORD PTR [ebp-0x4],0
 call pool_string_allocate
 call manager_get
 lea ecx,[ebp-0x14]
 push ecx
 lea ecx,[eax+4]
 call manager_insert
 lea ecx,[ebp-0x14]
 mov.s esi,eax
 call pool_slot_release
 mov.s eax,esi
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop esi
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
