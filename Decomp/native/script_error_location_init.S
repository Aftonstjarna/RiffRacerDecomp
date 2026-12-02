# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x485e20,0x485e6f); trailing INT3 padding excluded.
# Only entry is the direct call at 0x485f8a inside script-parse-spec.
.intel_syntax noprefix
.code32
.text
.global original_script_error_location_init
.equ script_source_name_format,0x4eff60
original_script_error_location_init:
 push esi
 mov.s esi,ecx
 mov edx,0x9fb624
 push 0x3c
 lea ecx,[esi+0x24]
 mov DWORD PTR [esi+0x8],0x9998bc
 mov DWORD PTR [esi+0x4],0x9998bc
 mov DWORD PTR [esi+0xc],0x9fb61c
 mov DWORD PTR [esi+0x14],0xffffffff
 mov DWORD PTR [esi+0x1c],0xffffffff
 mov DWORD PTR [esi+0x20],0xffffffff
 mov DWORD PTR [esi+0x10],0x9fb624
 call script_source_name_format
 add esp,0x4
 mov DWORD PTR [esi+0x18],0x0
 pop esi
 ret
