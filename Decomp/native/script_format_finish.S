# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x485e70,0x485f65); both returns included, INT3 padding excluded.
.intel_syntax noprefix
.code32
.text
.global original_script_format_finish
.equ script_table_construct,0x4f0900
.equ script_table_get_integer,0x4f0ae0
.equ script_table_new_key,0x4f09e0
.equ script_stack_resize,0x4f4ef0
.equ absent_key_sentinel,0x99a41c
original_script_format_finish:
 push ebp
 mov.s ebp,esp
 and esp,0xfffffff8
 sub esp,0x14
 push ebx
 push esi
 mov.s ebx,edx
 mov.s esi,ecx
 push edi
 test ebx,ebx
 je .empty
 cmp BYTE PTR [ebx+6],0
 jne .empty
 push 0
 xor.s edx,edx
 call script_table_construct
 mov ecx,DWORD PTR [ebx+0x10]
 xor.s edi,edi
 add esp,4
 mov DWORD PTR [esp+0x10],eax
 mov edx,DWORD PTR [ecx+0x14]
 mov DWORD PTR [esp+0x14],edx
 cmp DWORD PTR [ecx+0x30],edi
 jle .store
 jmp .entry
.next_iter:
 mov eax,DWORD PTR [esp+0x10]
.entry:
 mov edx,DWORD PTR [edx+edi*4]
 mov.s ecx,eax
 call script_table_get_integer
 cmp eax,absent_key_sentinel
 jne .skip_key
 mov eax,DWORD PTR [esp+0x14]
 mov.s ecx,esi
 mov edx,DWORD PTR [esp+0x10]
 mov DWORD PTR [esp+0x1c],3
 movd xmm0,DWORD PTR [eax+edi*4]
 lea eax,[esp+0x18]
 cvtdq2ps xmm0,xmm0
 push eax
 movss DWORD PTR [esp+0x1c],xmm0
 call script_table_new_key
 add esp,4
.skip_key:
 mov edx,DWORD PTR [esp+0x14]
 inc edi
 mov DWORD PTR [eax],1
 mov DWORD PTR [eax+4],1
 mov eax,DWORD PTR [ebx+0x10]
 cmp edi,DWORD PTR [eax+0x30]
 jl .next_iter
.store:
 mov eax,DWORD PTR [esi+8]
 mov ecx,DWORD PTR [esp+0x10]
 mov DWORD PTR [eax],ecx
 mov DWORD PTR [eax+4],5
 jmp .check_stack
.empty:
 mov eax,DWORD PTR [esi+8]
 mov DWORD PTR [eax+4],0
.check_stack:
 mov eax,DWORD PTR [esi+0x1c]
 sub eax,DWORD PTR [esi+8]
 cmp eax,8
 jg .advance
 mov edx,DWORD PTR [esi+0x2c]
 mov.s ecx,esi
 cmp edx,1
 jl .grow_small
 add.s edx,edx
 call script_stack_resize
 add DWORD PTR [esi+8],8
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.grow_small:
 inc edx
 call script_stack_resize
.advance:
 add DWORD PTR [esi+8],8
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
