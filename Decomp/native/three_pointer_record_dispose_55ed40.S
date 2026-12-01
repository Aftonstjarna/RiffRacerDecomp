# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x55ed40,0x55ed7d); INT3 padding excluded.
# Record disposal for three owned buffers; ECX=record. The single stack argument is removed by RET 4; external free/delete slots are 0x92d4a0 and 0x92d4b0.
.intel_syntax noprefix
.code32
.text
.global original_three_pointer_record_dispose_55ed40
original_three_pointer_record_dispose_55ed40:
 push esi
 mov esi,DWORD PTR ds:0x92d4a0
 push edi
 {load} mov edi,ecx
 push DWORD PTR [edi+0x18]
 call esi
 mov DWORD PTR [edi+0x18],0x0
 push DWORD PTR [edi+0xc]
 call esi
 mov DWORD PTR [edi+0xc],0x0
 push DWORD PTR [edi]
 call esi
 push edi
 mov DWORD PTR [edi],0x0
 call DWORD PTR ds:0x92d4b0
 add esp,0x10
 {load} mov eax,edi
 pop edi
 pop esi
 ret 4
.section .note.GNU-stack,"",@progbits
