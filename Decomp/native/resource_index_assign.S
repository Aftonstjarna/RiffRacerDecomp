.intel_syntax noprefix
.code32
.text
.global original_resource_index_assign
# Mechanically transcribed reference evidence, Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x43f070.
# Byte equality is not semantic or behavior validation; manager and release calls remain dependencies.
.equ manager_get,0x4174b0
.equ release_index,0x41c090
original_resource_index_assign:
 push ebp
 {load} mov ebp,esp
 push ebx
 mov ebx,DWORD PTR [ebp+8]
 push esi
 push edi
 {load} mov edi,ecx
 mov esi,DWORD PTR [edi+8]
 cmp esi,DWORD PTR [ebx]
 je .Ldone
 test esi,esi
 js .Lassign
 call manager_get
 mov ecx,DWORD PTR [eax+4]
 mov eax,DWORD PTR [eax+0x28]
 movsx ecx,WORD PTR [ecx+esi*2]
 dec DWORD PTR [eax+ecx*8+4]
 jne .Lassign
 mov esi,DWORD PTR [edi+8]
 call manager_get
 push esi
 lea ecx,[eax+4]
 call release_index
.Lassign:
 mov esi,DWORD PTR [ebx]
 mov DWORD PTR [edi+8],esi
 test esi,esi
 js .Ldone
 call manager_get
 mov ecx,DWORD PTR [eax+4]
 mov eax,DWORD PTR [eax+0x28]
 movsx ecx,WORD PTR [ecx+esi*2]
 inc DWORD PTR [eax+ecx*8+4]
.Ldone:
 mov BYTE PTR [edi+0x29],1
 pop edi
 pop esi
 pop ebx
 pop ebp
 ret 8
.section .note.GNU-stack,"",@progbits
