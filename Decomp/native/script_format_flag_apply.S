# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x485da0,0x485e1d); trailing INT3 padding excluded.
# Only entry is the direct call at 0x485fcb inside script-parse-spec.
.intel_syntax noprefix
.code32
.text
.global original_script_format_flag_apply
.equ script_source_name_format,0x4eff60
original_script_format_flag_apply:
 push esi
 mov.s esi,edx
 mov.s edx,ecx
 cmp BYTE PTR [esi+0x6],0x0
 je .from_arguments
 mov DWORD PTR [edx+0x10],0x9fb610
 lea ecx,[edx+0x24]
 mov DWORD PTR [edx+0x1c],0xffffffff
 mov DWORD PTR [edx+0x20],0xffffffff
 mov DWORD PTR [edx+0xc],0x9fb618
 mov edx,DWORD PTR [edx+0x10]
 push 0x3c
 call script_source_name_format
 add esp,0x4
 pop esi
 ret
.from_arguments:
 mov eax,DWORD PTR [esi+0x10]
 mov ecx,0x9fb63c
 push 0x3c
 mov eax,DWORD PTR [eax+0x20]
 add eax,0x10
 mov DWORD PTR [edx+0x10],eax
 mov eax,DWORD PTR [esi+0x10]
 mov eax,DWORD PTR [eax+0x3c]
 mov DWORD PTR [edx+0x1c],eax
 mov eax,DWORD PTR [esi+0x10]
 cmp DWORD PTR [edx+0x1c],0x0
 mov eax,DWORD PTR [eax+0x40]
 mov DWORD PTR [edx+0x20],eax
 mov eax,0x9fb634
 cmovne eax,ecx
 lea ecx,[edx+0x24]
 mov DWORD PTR [edx+0xc],eax
 mov edx,DWORD PTR [edx+0x10]
 call script_source_name_format
 add esp,0x4
 pop esi
 ret
