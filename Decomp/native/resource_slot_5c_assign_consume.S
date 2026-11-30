.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x43f1b0.
# Byte identity is not source recovery or behavioral validation; virtual calls and SEH require original context.
.global original_resource_slot_5c_assign_consume
original_resource_slot_5c_assign_consume:
 push ebp
 mov.s ebp, esp
 push -1
 push 0x8feef8
 mov eax, DWORD PTR fs:0
 push eax
 push esi
 mov eax, DWORD PTR [0xbaabc0]
 xor.s eax, ebp
 push eax
 lea eax, [ebp-0xc]
 mov DWORD PTR fs:0, eax
 mov.s esi, ecx
 mov DWORD PTR [ebp-4], 0
 mov edx, DWORD PTR [esi+0x5c]
 mov eax, DWORD PTR [ebp+8]
 cmp.s edx, eax
 je .Lassigned
 test edx, edx
 je .Lstore
 mov eax, DWORD PTR [edx]
 mov ecx, DWORD PTR [eax+4]
 add.s ecx, edx
 dec DWORD PTR [ecx+4]
 jne .Lreload
 mov eax, DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
.Lreload:
 mov eax, DWORD PTR [ebp+8]
.Lstore:
 mov DWORD PTR [esi+0x5c], eax
 test eax, eax
 je .Lassigned
 mov ecx, DWORD PTR [eax]
 mov ecx, DWORD PTR [ecx+4]
 inc DWORD PTR [ecx+eax+4]
 mov eax, DWORD PTR [ebp+8]
.Lassigned:
 mov DWORD PTR [ebp-4], -1
 test eax, eax
 je .Lfinish
 mov ecx, DWORD PTR [eax]
 mov ecx, DWORD PTR [ecx+4]
 add.s ecx, eax
 dec DWORD PTR [ecx+4]
 jne .Lfinish
 mov eax, DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
.Lfinish:
 mov ecx, DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0, ecx
 pop ecx
 pop esi
 mov.s esp, ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
