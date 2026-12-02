# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4f2230,0x4f2313); the alignment NOP at 0x4f2313 and the
# external dispatch table at 0x4f2314 are excluded.
# Closed GC state-step function: one direct-call entry at 0x4f2230, all branches
# stay inside. Calls accepted GC routines 0x4f20e0, 0x4f2190, 0x4f16f0,
# 0x4f19f0, 0x4f1bc0 and 0x4f1b50; object state layout remains external.
.intel_syntax noprefix
.code32
.text
.global original_script_gc_state_step
.equ begin_mark,0x4f20e0
.equ finish_mark,0x4f2190
.equ propagate_one,0x4f16f0
.equ free_list_sweep,0x4f19f0
.equ finalize_one,0x4f1bc0
.equ shrink_buffers,0x4f1b50
.equ dispatch_table,0x4f2314
original_script_gc_state_step:
 push ebx
 push esi
 push edi
 mov.s edi,ecx
 mov esi,DWORD PTR [edi+0x10]
 movzx eax,BYTE PTR [esi+0x15]
 cmp eax,0x4
 ja .Ldone
 jmp DWORD PTR [eax*4+dispatch_table]
.Lcase0:
 call begin_mark
 pop edi
 pop esi
 xor.s eax,eax
 pop ebx
 ret
.Lcase1:
 cmp DWORD PTR [esi+0x24],0x0
 je .Lfinish
 pop edi
 mov.s ecx,esi
 pop esi
 pop ebx
 jmp propagate_one
.Lfinish:
 call finish_mark
 pop edi
 pop esi
 xor.s eax,eax
 pop ebx
 ret
.Lcase2:
 mov ecx,DWORD PTR [esi+0x18]
 mov eax,DWORD PTR [esi]
 mov ebx,DWORD PTR [esi+0x44]
 push -3
 lea edx,[eax+ecx*4]
 lea eax,[ecx+0x1]
 mov.s ecx,edi
 mov DWORD PTR [esi+0x18],eax
 call free_list_sweep
 mov eax,DWORD PTR [esi+0x18]
 add esp,0x4
 cmp eax,DWORD PTR [esi+0x8]
 jl .Lafter_position
 mov BYTE PTR [esi+0x15],0x3
.Lafter_position:
 mov eax,DWORD PTR [esi+0x44]
 sub.s eax,ebx
 add DWORD PTR [esi+0x48],eax
 mov eax,0xa
 pop edi
 pop esi
 pop ebx
 ret
.Lcase3:
 mov edx,DWORD PTR [esi+0x20]
 mov ebx,DWORD PTR [esi+0x44]
 push 0x28
 call free_list_sweep
 add esp,0x4
 mov DWORD PTR [esi+0x20],eax
 cmp DWORD PTR [eax],0x0
 jne .Lafter_shrink
 mov.s ecx,edi
 call shrink_buffers
 mov BYTE PTR [esi+0x15],0x4
.Lafter_shrink:
 mov eax,DWORD PTR [esi+0x44]
 sub.s eax,ebx
 add DWORD PTR [esi+0x48],eax
 mov eax,0x190
 pop edi
 pop esi
 pop ebx
 ret
.Lcase4:
 cmp DWORD PTR [esi+0x30],0x0
 je .Lreset
 call finalize_one
 mov eax,DWORD PTR [esi+0x48]
 cmp eax,0x64
 jbe .Lbudget_done
 add eax,-0x64
 mov DWORD PTR [esi+0x48],eax
.Lbudget_done:
 pop edi
 pop esi
 mov eax,0x64
 pop ebx
 ret
.Lreset:
 mov BYTE PTR [esi+0x15],0x0
 mov DWORD PTR [esi+0x4c],0x0
.Ldone:
 pop edi
 pop esi
 xor.s eax,eax
 pop ebx
 ret
.section .note.GNU-stack,"",@progbits
