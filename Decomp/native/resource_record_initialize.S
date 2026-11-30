# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x442690,0x44270c); excludes padding; no calls or branches.
.intel_syntax noprefix
.code32
.text
.global original_resource_record_initialize
original_resource_record_initialize:
 push ebp
 mov.s ebp,esp
 push ecx
 mov DWORD PTR [ecx],0x9f9c00
 mov DWORD PTR [ecx+0x2c],0xba20bc
 mov DWORD PTR [ecx+0x30],0
 mov eax,DWORD PTR [ecx]
 mov DWORD PTR [ebp-4],0
 mov eax,DWORD PTR [eax+4]
 mov DWORD PTR [ecx+eax],0x9f9c0c
 mov.s eax,ecx
 mov DWORD PTR [ecx+4],0
 mov DWORD PTR [ecx+8],-1
 mov DWORD PTR [ecx+0xc],0
 mov DWORD PTR [ecx+0x10],0
 mov DWORD PTR [ecx+0x14],0
 mov WORD PTR [ecx+0x28],0
 mov BYTE PTR [ecx+0x2a],0
 mov DWORD PTR [ecx+0x24],0
 mov DWORD PTR [ecx+0x20],0
 mov DWORD PTR [ecx+0x1c],0
 mov DWORD PTR [ecx+0x18],0
 mov.s esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
