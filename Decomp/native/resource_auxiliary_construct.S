# Mechanically transcribed reference evidence, not source recovery or behavioral certification.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x43f0e0,0x43f133); absolute vtable and global addresses remain original.
.intel_syntax noprefix
.code32
.text
.global original_resource_auxiliary_construct
original_resource_auxiliary_construct:
 push ebp
 {load} mov ebp,esp
 push ecx
 mov DWORD PTR [ecx],0x9f9b8c
 mov DWORD PTR [ecx+0x18],0xba20bc
 mov DWORD PTR [ecx+0x1c],0
 mov eax,[ecx]
 mov DWORD PTR [ebp-4],0
 mov eax,[eax+4]
 mov DWORD PTR [ecx+eax],0xba4fd0
 {load} mov eax,ecx
 mov DWORD PTR [ecx+4],0
 mov DWORD PTR [ecx+8],0
 mov DWORD PTR [ecx+0xc],0
 mov DWORD PTR [ecx+0x10],0
 mov BYTE PTR [ecx+0x14],0
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
