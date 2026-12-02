# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x486c90,0x486d04); script error formatting bridge.
.intel_syntax noprefix
.code32
.text
.global original_script_error_format_dispatch
.equ prepare,0x486be0
.equ gc_step,0x4f2330
.equ format_engine,0x4efb10
.equ concat_values,0x4f2e90
.equ error_dispatch,0x486a30
original_script_error_format_dispatch:
 push ebp
 mov.s ebp,esp
 push ecx
 push esi
 mov esi,DWORD PTR [ebp+0x8]
 mov edx,0x1
 mov.s ecx,esi
 call prepare
 mov ecx,DWORD PTR [esi+0x10]
 mov eax,DWORD PTR [ecx+0x44]
 cmp eax,DWORD PTR [ecx+0x40]
 jb .L_486cb6
 mov.s ecx,esi
 call gc_step
.L_486cb6:
 mov edx,DWORD PTR [ebp+0xc]
 lea eax,[ebp+0x10]
 push eax
 mov.s ecx,esi
 call format_engine
 mov ecx,DWORD PTR [esi+0x10]
 add esp,0x4
 mov eax,DWORD PTR [ecx+0x44]
 cmp eax,DWORD PTR [ecx+0x40]
 jb .L_486cd9
 mov.s ecx,esi
 call gc_step
.L_486cd9:
 mov eax,DWORD PTR [esi+0x8]
 mov edx,0x2
 sub eax,DWORD PTR [esi+0xc]
 mov.s ecx,esi
 sar eax,0x3
 dec eax
 push eax
 call concat_values
 add DWORD PTR [esi+0x8],0xfffffff8
 add esp,0x4
 mov.s ecx,esi
 call error_dispatch
 xor.s eax,eax
 pop esi
 pop ecx
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
