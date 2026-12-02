# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x52c9f0,0x52c9f6), non-deleting base destructor.
# Caller evidence: shader_fxaa_ctor.S and shader_glass_ctor.S record unwind
# funclets 0x9080f0/0x908120 tail-calling this routine.
# Limits: vtable address 0x9fe7e0 is referenced as an immediate constant.
.intel_syntax noprefix
.code32
.text
.global original_shader_base_destructor
original_shader_base_destructor:
 mov DWORD PTR [ecx],0x9fe7e0
 ret
.section .note.GNU-stack,"",@progbits
