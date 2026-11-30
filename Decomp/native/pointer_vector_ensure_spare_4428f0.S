.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence; Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA 0x4428f0, 0x65 bytes. Byte equality is not semantic validation.
# Calls original allocator 0x43ee60 and import slot 0x92d168.
.equ realloc_helper,0x43ee60
.equ length_error_import,0x92d168
.global original_pointer_vector_ensure_spare_4428f0
original_pointer_vector_ensure_spare_4428f0:
 mov edx, DWORD PTR [ecx+8]
 {load} mov eax, edx
 push esi
 mov esi, DWORD PTR [ecx+4]
 {load} sub eax, esi
 sar eax, 2
 cmp eax, 1
 jae done
 sub esi, DWORD PTR [ecx]
 push edi
 mov edi, 0x3fffffff
 sar esi, 2
 {load} mov eax, edi
 {load} sub eax, esi
 cmp eax, 1
 jae capacity
 push 0x999938
 call DWORD PTR [length_error_import]
capacity:
 sub edx, DWORD PTR [ecx]
 inc esi
 sar edx, 2
 {load} mov eax, edx
 shr eax, 1
 {load} sub edi, eax
 {load} cmp edi, edx
 pop edi
 jae grow
 {load} xor edx, edx
 {load} cmp edx, esi
 cmovb edx, esi
 push edx
 call realloc_helper
 pop esi
 ret 4
grow:
 {load} add edx, eax
 {load} cmp edx, esi
 cmovb edx, esi
 push edx
 call realloc_helper
done:
 pop esi
 ret 4
.section .note.GNU-stack,"",@progbits
