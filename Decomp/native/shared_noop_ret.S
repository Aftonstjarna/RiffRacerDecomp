# Mechanically transcribed reference evidence, NOT high-level recovery.
# Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA 0x413f10..0x413f11 exclusive (1 byte), INT3 padding excluded.
# Span SHA-256: ae3f4619b0413d70d3004b9131c3752153074e45725be13b9a148978895e359e
# Limits: cdecl-compatible empty function. EAX, flags, stack and memory are untouched.
# 100 direct rel32 call sites lie in .text; table 0xbaf470 also stores this address
# as an empty callback identity (see accepted audio-backend-reset evidence).
.intel_syntax noprefix
.code32
.text
.global original_shared_noop_ret
original_shared_noop_ret:
 ret
.section .note.GNU-stack,"",@progbits
