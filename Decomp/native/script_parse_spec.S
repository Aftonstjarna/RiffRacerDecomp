# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x485f70,0x48603f); both returns included; external jump table at 0x486040.
.intel_syntax noprefix
.code32
.text
.global original_script_parse_spec
.equ format_jump_table,0x486040
.equ format_char_map,0x486058
.equ empty_string,0x9998bc
.equ script_frame_current_line,0x485cd0
.equ script_format_flag_apply,0x485da0
.equ script_error_location_init,0x485e20
.equ script_callinfo_debug_name,0x486810
original_script_parse_spec:
 push ebp
 mov.s ebp,esp
 push ecx
 push ebx
 push esi
 mov.s esi,edx
 mov DWORD PTR [ebp-4],ecx
 mov edx,DWORD PTR [ebp+0xc]
 mov ebx,1
 test edx,edx
 jne .have_argument
 mov ecx,DWORD PTR [ebp+8]
 call script_error_location_init
 pop esi
 mov.s eax,ebx
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.have_argument:
 mov al,BYTE PTR [esi]
 test al,al
 je .finish
 mov ecx,DWORD PTR [ebp+0x10]
 push edi
 mov edi,DWORD PTR [ebp+8]
 jmp .dispatch
.align_pad:
 {disp32} lea ebx,[ebx+0x0]
.dispatch:
 movsx eax,al
 add eax,0xffffffb4
 cmp eax,0x29
 ja .unknown
 movzx eax,BYTE PTR [eax+format_char_map]
 jmp DWORD PTR [eax*4+format_jump_table]
.case_flag:
 mov.s ecx,edi
 call script_format_flag_apply
 jmp .next
.case_line:
 test ecx,ecx
 je .no_line
 mov.s edx,ecx
 mov ecx,DWORD PTR [ebp-4]
 call script_frame_current_line
 mov DWORD PTR [edi+0x14],eax
 jmp .next
.no_line:
 or eax,0xffffffff
 mov DWORD PTR [edi+0x14],eax
 jmp .next
.case_width:
 movzx eax,BYTE PTR [edx+0x7]
 mov DWORD PTR [edi+0x18],eax
 jmp .next
.case_name:
 test ecx,ecx
 je .no_name
 lea eax,[edi+4]
 mov.s edx,ecx
 mov ecx,DWORD PTR [ebp-4]
 push eax
 call script_callinfo_debug_name
 add esp,4
 jmp .name_result
.no_name:
 xor.s eax,eax
.name_result:
 mov DWORD PTR [edi+8],eax
 test eax,eax
 jne .next
 mov DWORD PTR [edi+8],empty_string
 mov DWORD PTR [edi+4],eax
 jmp .next
.unknown:
 xor.s ebx,ebx
.next:
 mov al,BYTE PTR [esi+1]
 inc esi
 mov ecx,DWORD PTR [ebp+0x10]
 mov edx,DWORD PTR [ebp+0xc]
 test al,al
 jne .dispatch
 pop edi
.finish:
 pop esi
 mov.s eax,ebx
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
