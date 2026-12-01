# Mechanically transcribed reference evidence; not semantic or source recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x597e30,0x597fbb); uses original OS imports, helpers, and external state.
.intel_syntax noprefix
.code32
.text
.global original_archive_buffer_refill
.equ copy_helper,0x8f8d66
.equ shift_helper,0x8fc380
original_archive_buffer_refill:
 push ebp
 mov.s ebp,esp
 sub esp,8
 push ebx
 mov ebx,DWORD PTR [ebp+8]
 push esi
 mov esi,DWORD PTR [ecx]
 push edi
 xor.s edi,edi
 mov DWORD PTR [ebp-4],edx
 cmp DWORD PTR [esi+0x64],edi
 je .no_pending
 push -1
 push DWORD PTR [esi+0x50]
 call DWORD PTR [0x92d124]
 push edi
 lea eax,[ebp-8]
 mov DWORD PTR [esi+0x64],edi
 push eax
 lea eax,[esi+0x40]
 push eax
 push DWORD PTR [esi+0x3c]
 call DWORD PTR [0x92d064]
 test eax,eax
 jne .pending_ok
.get_error:
 call DWORD PTR [0x92d108]
.error:
 pop edi
 pop esi
 mov DWORD PTR [0xc00554],eax
 or eax,-1
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.pending_ok:
 mov ecx,DWORD PTR [ebp+0xc]
 mov eax,DWORD PTR [ebp-8]
 mov edx,DWORD PTR [ebp+0x10]
 mov DWORD PTR [esi+0x60],eax
 cmp ecx,DWORD PTR [esi+0x58]
 jne .read_remaining
 cmp edx,DWORD PTR [esi+0x5c]
 jne .partial_check
 cmp.s ebx,eax
 jg .partial_check
 push ebx
 push DWORD PTR [esi+0x38]
 push DWORD PTR [ebp-4]
 call copy_helper
 add esp,0xc
 mov.s edi,ebx
 jmp .prefetch
.partial_check:
 cmp ecx,DWORD PTR [esi+0x58]
 jne .read_remaining
 cmp edx,DWORD PTR [esi+0x5c]
 jne .read_remaining
 push eax
 push DWORD PTR [esi+0x38]
 push DWORD PTR [ebp-4]
 call copy_helper
 mov edi,DWORD PTR [ebp-8]
 add esp,0xc
.no_pending:
 mov ecx,DWORD PTR [ebp+0xc]
.read_remaining:
 cmp.s edi,ebx
 jge .prefetch
 lea eax,[ecx+edi]
 mov DWORD PTR [ebp-8],0
 mov DWORD PTR [esi+0x48],eax
 mov.s eax,edi
 cdq
 add.s eax,ecx
 lea eax,[esi+0x40]
 adc edx,DWORD PTR [ebp+0x10]
 push eax
 push 0
 mov.s eax,ebx
 mov DWORD PTR [esi+0x4c],edx
 sub.s eax,edi
 push eax
 mov eax,DWORD PTR [ebp-4]
 add.s eax,edi
 push eax
 push DWORD PTR [esi]
 call DWORD PTR [0x92d098]
 test eax,eax
 jne .wait
 call DWORD PTR [0x92d108]
 cmp eax,0x3e5
 jne .error
.wait:
 push -1
 push DWORD PTR [esi+0x50]
 call DWORD PTR [0x92d124]
 push 0
 lea eax,[ebp-8]
 push eax
 lea eax,[esi+0x40]
 push eax
 push DWORD PTR [esi]
 call DWORD PTR [0x92d064]
 test eax,eax
 je .get_error
 add edi,DWORD PTR [ebp-8]
.prefetch:
 mov.s eax,ebx
 cdq
 add eax,DWORD PTR [ebp+0xc]
 adc edx,DWORD PTR [ebp+0x10]
 cmp edx,DWORD PTR [esi+0xc]
 ja .done
 jb .start_prefetch
 cmp eax,DWORD PTR [esi+8]
 jae .done
.start_prefetch:
 mov DWORD PTR [esi+0x58],eax
 mov ecx,0x20000
 mov eax,DWORD PTR [esi+0x68]
 cmp.s eax,ecx
 mov DWORD PTR [esi+0x5c],edx
 cmovg eax,ecx
 mov DWORD PTR [esi+0x64],1
 mov DWORD PTR [esi+0x60],eax
 mov cl,0x20
 mov eax,DWORD PTR [esi+0x58]
 mov DWORD PTR [esi+0x48],eax
 call shift_helper
 mov DWORD PTR [esi+0x4c],eax
 lea eax,[esi+0x40]
 push eax
 push 0
 push DWORD PTR [esi+0x60]
 push DWORD PTR [esi+0x38]
 push DWORD PTR [esi+0x3c]
 call DWORD PTR [0x92d098]
 test eax,eax
 jne .done
 call DWORD PTR [0x92d108]
 cmp eax,0x3e5
 jne .error
.done:
 mov.s eax,edi
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
