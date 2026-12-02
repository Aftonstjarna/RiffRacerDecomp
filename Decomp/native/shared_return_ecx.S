# Mechanically transcribed reference evidence, NOT high-level recovery.
# Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA 0x4167e0..0x4167e3 exclusive (3 bytes), INT3 padding excluded.
# Span SHA-256: 58367ffa2a0179375018fa0f5c26da24391e42ebe0ed8fdda35a21fc7bdc396f
# Limits: thiscall-style identity that returns the incoming ECX in EAX.
# No stack arguments, no memory access; flags and all other registers are untouched.
# 86 direct rel32 call sites lie in .text.
.intel_syntax noprefix
.code32
.text
.global original_shared_return_ecx
original_shared_return_ecx:
 mov.s eax,ecx
 ret
.section .note.GNU-stack,"",@progbits
