# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x48d7d0,0x48d7f2), deleting-destructor vtable slot.
# Evidence: decode_worker_ctor.S records vtable 0x9fbdf0 slot 0.
# Limits: import slot 0x92d4b0 and callee 0x48d800 are external dependencies.
.intel_syntax noprefix
.code32
.text
.global original_decode_worker_deleting_destructor
.equ member_cleanup,0x48d800
.equ free_import,0x92d4b0
original_decode_worker_deleting_destructor:
 push ebp
 {load} mov ebp,esp
 push esi
 {load} mov esi,ecx
 call member_cleanup
 test BYTE PTR [ebp+0x8],0x1
 je .no_free
 push esi
 call DWORD PTR ds:free_import
 add esp,0x4
.no_free:
 {load} mov eax,esi
 pop esi
 pop ebp
 ret 0x4
.section .note.GNU-stack,"",@progbits
