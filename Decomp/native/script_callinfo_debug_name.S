# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# Original VA [0x486810,0x4868b1); both returns and all local branches included.
# Function ends before the INT3 padding at 0x4868b1. External calls remain outside.
.intel_syntax noprefix
.code32
.text
.global original_script_callinfo_debug_name
.equ dep_486680,0x486680
original_script_callinfo_debug_name:
 push ebp
 mov.s ebp,esp
 mov eax,DWORD PTR [edx+0x4]
 push edi
 mov.s edi,ecx
 cmp DWORD PTR [eax+0x4],0x6
 jne .check_previous
 mov eax,DWORD PTR [eax]
 cmp BYTE PTR [eax+0x6],0x0
 jne .check_previous
 cmp DWORD PTR [edx+0x14],0x0
 jg .return_zero
.check_previous:
 mov eax,DWORD PTR [edx-0x14]
 cmp DWORD PTR [eax+0x4],0x6
 jne .return_zero
 mov eax,DWORD PTR [eax]
 cmp BYTE PTR [eax+0x6],0x0
 jne .return_zero
 sub.s edx,0x18
 push esi
 mov esi,DWORD PTR [edx+0x4]
 cmp DWORD PTR [esi+0x4],0x6
 jne .missing_index
 mov eax,DWORD PTR [esi]
 cmp BYTE PTR [eax+0x6],0x0
 jne .missing_index
 cmp edx,DWORD PTR [edi+0x14]
 jne .have_index
 mov eax,DWORD PTR [edi+0x18]
 mov DWORD PTR [edx+0xc],eax
.have_index:
 mov eax,DWORD PTR [esi]
 mov ecx,DWORD PTR [edx+0xc]
 mov eax,DWORD PTR [eax+0x10]
 sub ecx,DWORD PTR [eax+0xc]
 sar ecx,0x2
 dec ecx
 jmp .read_instruction
.missing_index:
 or ecx,0xffffffff
.read_instruction:
 mov eax,DWORD PTR [esi]
 pop esi
 mov eax,DWORD PTR [eax+0x10]
 mov eax,DWORD PTR [eax+0xc]
 mov ecx,DWORD PTR [eax+ecx*4]
 mov.s eax,ecx
 and eax,0x3f
 cmp eax,0x1c
 je .emit_name
 cmp eax,0x1d
 je .emit_name
 cmp eax,0x21
 jne .return_zero
.emit_name:
 push DWORD PTR [ebp+0x8]
 shr ecx,0x6
 and ecx,0xff
 push ecx
 mov.s ecx,edi
 call dep_486680
 add esp,0x8
 pop edi
 pop ebp
 ret
.return_zero:
 xor.s eax,eax
 pop edi
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
