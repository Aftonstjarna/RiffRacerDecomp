# Mechanically transcribed reference evidence; not high-level recovered source.
# Original: Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original span VA 0x484900..0x48492f (47 bytes), sha256 332d58aac10b5a3092adabcc5b96e3b8a354af48c89db0b55d5382d3882dd1e1
# Complete instruction-contiguous extent; single return, INT3 padding at 0x48492f excluded.
# Entries: 0x484900 only. 33 direct call sites, no branch enters the interior.
# Script output bridge: when the pending budget at [state+0x44] reaches [state+0x40] it
# first calls the GC step (0x4f2330), then forwards (ecx=state, edx=format,
# varargs pointer) to the format engine (0x4efb10).
# Limits: instruction transcription only. Callee semantics are inferred from call
# targets, not proven here; no behaviour has been executed or compared at runtime.
.intel_syntax noprefix
.code32
.text
.equ GC_STEP,0x4f2330
.equ FORMAT_ENGINE,0x4efb10
.global original_script_output_format_bridge_484900
original_script_output_format_bridge_484900:
 push ebp
 {load} mov ebp,esp
 push ecx
 push esi
 mov esi,DWORD PTR [ebp+0x8]
 mov ecx,DWORD PTR [esi+0x10]
 mov eax,DWORD PTR [ecx+0x44]
 cmp eax,DWORD PTR [ecx+0x40]
 jb .Lbudget_ok
 {load} mov ecx,esi
 call GC_STEP
.Lbudget_ok:
 mov edx,DWORD PTR [ebp+0xc]
 lea eax,[ebp+0x10]
 push eax
 {load} mov ecx,esi
 call FORMAT_ENGINE
 add esp,0x4
 pop esi
 pop ecx
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
