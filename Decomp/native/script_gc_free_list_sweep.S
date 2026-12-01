# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# Original VA [0x4f19f0,0x4f1b2e); both returns and all local branches included.
# The internal dispatch table at 0x4f1b30 and the 0x4f1b2e hotpatch bytes are excluded.
# External callees remain outside this evidence and are named as dependencies only.
.intel_syntax noprefix
.code32
.text
.global original_script_gc_free_list_sweep
.equ dep_4f4bb0,0x4f4bb0
.equ dep_4f0980,0x4f0980
.equ dep_4853a0,0x4853a0
.equ dep_4f7d10,0x4f7d10
.equ jump_table,0x4f1b30
original_script_gc_free_list_sweep:
 push ebp
 mov.s ebp,esp
 sub esp,0xc
 push esi
 push edi
 mov.s edi,edx
 mov DWORD PTR [ebp-0x8],ecx
 mov edx,DWORD PTR [ecx+0x10]
 mov DWORD PTR [ebp-0x4],edx
 mov esi,DWORD PTR [edi]
 movzx eax,BYTE PTR [edx+0x14]
 xor eax,0x3
 mov DWORD PTR [ebp-0xc],eax
 test esi,esi
 je .empty
 push ebx
 mov ebx,DWORD PTR [ebp+0x8]
 jmp .loop
 {disp8} lea ecx,[ecx+0x0]
.loop:
 mov.s eax,ebx
 dec ebx
 test eax,eax
 je .done
 cmp BYTE PTR [esi+0x4],0x8
 jne .skip_nested
 push 0xfffffffd
 lea edx,[esi+0x58]
 call original_script_gc_free_list_sweep
 add esp,0x4
.skip_nested:
 mov cl,BYTE PTR [esi+0x5]
 mov edx,DWORD PTR [ebp-0x4]
 movzx eax,cl
 xor eax,0x3
 test DWORD PTR [ebp-0xc],eax
 je .keep
 mov al,BYTE PTR [edx+0x14]
 and cl,0xf8
 and al,0x3
 mov.s edi,esi
 or.s cl,al
 mov BYTE PTR [esi+0x5],cl
 jmp .next
.keep:
 mov eax,DWORD PTR [esi]
 mov DWORD PTR [edi],eax
 cmp esi,DWORD PTR [edx+0x1c]
 jne .after_unlink
 mov eax,DWORD PTR [esi]
 mov DWORD PTR [edx+0x1c],eax
.after_unlink:
 movzx eax,BYTE PTR [esi+0x4]
 add eax,0xfffffffc
 cmp eax,0x6
 ja .next
 jmp DWORD PTR [eax*4+jump_table]
.case_a88:
 mov ecx,DWORD PTR [ebp-0x8]
 mov.s edx,esi
 call dep_4f4bb0
 jmp .next
.case_a94:
 cmp BYTE PTR [esi+0x6],0x0
 movzx eax,BYTE PTR [esi+0x7]
 je .case_a94_no_flag
 lea eax,[eax*8+0x14]
 jmp .push_free
.case_a94_no_flag:
 lea eax,[eax*4+0x14]
 jmp .push_free
.case_ab0:
 lea edx,[esi+0xc]
 cmp DWORD PTR [esi+0x8],edx
 je .case_ab0_inline
 mov ecx,DWORD PTR [esi+0x10]
 mov eax,DWORD PTR [edx]
 mov DWORD PTR [ecx+0xc],eax
 mov ecx,DWORD PTR [edx]
 mov eax,DWORD PTR [esi+0x10]
 mov DWORD PTR [ecx+0x10],eax
.case_ab0_inline:
 push 0x0
 push 0x14
 jmp .free_call
.case_ace:
 mov ecx,DWORD PTR [ebp-0x8]
 mov.s edx,esi
 call dep_4f0980
 jmp .next
.case_ada:
 mov ecx,DWORD PTR [ebp-0x8]
 mov.s edx,esi
 call dep_4853a0
 jmp .next
.case_ae6:
 mov ecx,DWORD PTR [ebp-0x8]
 push 0x0
 mov eax,DWORD PTR [ecx+0x10]
 dec DWORD PTR [eax+0x4]
 mov eax,DWORD PTR [esi+0xc]
 add eax,0x11
 push eax
 jmp .free_call_edx
.case_afa:
 mov eax,DWORD PTR [esi+0x10]
 add eax,0x18
.push_free:
 push 0x0
 push eax
.free_call:
 mov ecx,DWORD PTR [ebp-0x8]
.free_call_edx:
 mov.s edx,esi
 call dep_4f7d10
 add esp,0x8
.next:
 mov esi,DWORD PTR [edi]
 mov ecx,DWORD PTR [ebp-0x8]
 test esi,esi
 jne .loop
.done:
 pop ebx
 mov.s eax,edi
 pop edi
 pop esi
 mov.s esp,ebp
 pop ebp
 ret
.empty:
 mov.s eax,edi
 pop edi
 pop esi
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
