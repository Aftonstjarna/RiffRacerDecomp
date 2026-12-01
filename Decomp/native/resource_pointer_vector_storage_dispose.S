# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4178f0,0x417933); instruction-contiguous extent, INT3 padding excluded.
# Resource pointer-vector storage release: destroys each 8-byte element in [begin,end),
# frees the backing allocation, and zeroes begin/end/capacity.
# Direct callees, imported deallocator and caller-owned object state remain dependencies.
.intel_syntax noprefix
.code32
.text
.global original_resource_pointer_vector_storage_dispose
original_resource_pointer_vector_storage_dispose:
.L4178f0:
 push esi
.L4178f1:
 push edi
.L4178f2:
 {load} mov edi,ecx
.L4178f4:
 mov esi,DWORD PTR [edi]
.L4178f6:
 test esi,esi
.L4178f8:
 je .L417930
.L4178fa:
 push ebx
.L4178fb:
 mov ebx,DWORD PTR [edi+0x4]
.L4178fe:
 {load} cmp esi,ebx
.L417900:
 je .L417910
.L417902:
 {load} mov ecx,esi
.L417904:
 call 0x426be0
.L417909:
 add esi,0x8
.L41790c:
 {load} cmp esi,ebx
.L41790e:
 jne .L417902
.L417910:
 push DWORD PTR [edi]
.L417912:
 call DWORD PTR [0x92d4b0]
.L417918:
 add esp,0x4
.L41791b:
 mov DWORD PTR [edi],0x0
.L417921:
 mov DWORD PTR [edi+0x4],0x0
.L417928:
 mov DWORD PTR [edi+0x8],0x0
.L41792f:
 pop ebx
.L417930:
 pop edi
.L417931:
 pop esi
.L417932:
 ret
.section .note.GNU-stack,"",@progbits
