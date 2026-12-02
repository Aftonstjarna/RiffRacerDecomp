# Mechanically transcribed reference evidence, not high-level recovery.
# Original: Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x55cff0,0x55d04c); 92 bytes; INT3 padding 0x55d04c..0x55d04f excluded.
# Fragment SHA-256 cc5dfb2a3306724c7cf2aa81420520a5b3785ad7acd7a1aa4276e23f9bcdf4e6.
# Closed function: single entry at 0x55cff0, all branches internal, three RET exits
# (0x55cff7, 0x55d03c, 0x55d04b). No calls or jumps into the interior were observed.
# Removes unresolved caller dependency target_55cff0 in the accepted
# decode-worker-name-free span. Exit path with a nonzero handle prints the literal
# "Note: Disabling all formats.\n" (0xa00700) to stderr (__iob_func+0x40) via
# fprintf, then zeroes 0xf0 bytes at [ecx+0x6da8]+0x20 with memset and returns 0.
# Limits: instruction transcription only. Import identities come from the PE import
# table; no C++ source, structure layout, or behavioral tests are claimed here.
.intel_syntax noprefix
.code32
.text
.global original_decode_format_state_reset_55cff0
original_decode_format_state_reset_55cff0:
 test ecx,ecx
 jne .Lentry
 or eax,0xffffffff
 ret
.Lentry:
 push esi
 lea esi,[ecx+0x6da8]
 test esi,esi
 je .Lnohandle
 test BYTE PTR [esi+0x4],0x20
 jne .Lclear
 cmp DWORD PTR [esi],0x3
 jl .Lclear
 push 0xa00700
 call DWORD PTR [iob_func_slot]
 add eax,0x40
 push eax
 call DWORD PTR [fprintf_slot]
 add esp,0x8
.Lclear:
 push 0xf0
 lea eax,[esi+0x20]
 push 0x0
 push eax
 call memset_thunk
 add esp,0xc
 {load} xor eax,eax
 pop esi
 ret
.Lnohandle:
 mov DWORD PTR [ecx+0x6ed8],0x19
 or eax,0xffffffff
 pop esi
 ret
.equ iob_func_slot,0x92d390
.equ fprintf_slot,0x92d38c
.equ memset_thunk,0x8f8d7e
.section .note.GNU-stack,"",@progbits
