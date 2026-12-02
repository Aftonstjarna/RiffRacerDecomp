# Mechanically transcribed reference evidence, not high-level recovery.
# Source: /original/Game.exe, SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x486950,0x48699c); 76 bytes, followed by 4 int3 pad bytes.
# Limits: instruction transcription only; no source-level or semantic review.
# Compares the type-name pointers of two script operands (tag table 0x99a538) and
# raises "attempt to compare two %s values" (0x9fb6f8) when the names match, else
# "attempt to compare %s with %s" (0x9fb6b4), via the error bridge at 0x486ab0;
# both paths return 0. Callers: 0x4f2ce3 and 0x4f2db5.
.intel_syntax noprefix
.code32
.text
.global original_script_compare_error
original_script_compare_error:
 push ebp
 {load} mov ebp,esp
 {load} mov eax,DWORD PTR [edx+0x4]
 push esi
 {load} mov edx,DWORD PTR [eax*4+0x99a538]
 {load} mov eax,DWORD PTR [ebp+0x8]
 {load} mov eax,DWORD PTR [eax+0x4]
 {load} mov esi,DWORD PTR [eax*4+0x99a538]
 {load} mov al,BYTE PTR [edx+0x2]
 cmp al,BYTE PTR [esi+0x2]
 jne .Lnames_differ
 push edx
 push 0x9fb6f8
 push ecx
 call 0x486ab0
 add esp,0xc
 {load} xor eax,eax
 pop esi
 pop ebp
 ret
.Lnames_differ:
 push esi
 push edx
 push 0x9fb6b4
 push ecx
 call 0x486ab0
 add esp,0x10
 {load} xor eax,eax
 pop esi
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
