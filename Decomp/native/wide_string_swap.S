# Mechanically transcribed reference evidence -- assembly tier only, not source recovery.
# Original evidence: /original/Game.exe SHA-256
#   2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2 (8,635,392 bytes)
# Span: VA 0x562310 (RVA 0x162310), 120 bytes, ends with padding at 0x562388.
# Role: __thiscall swap of two small-string optimised wide-string objects; the caller
# passes the other object at [EBP+8] and the callee pops it ("ret 4"). It is called from
# 0x5621D9, inside the registered block "wide-entry-destroy-elements" (0x5620E0+373).
# Layout read here: +0x00 buffer pointer, +0x10 length, +0x14 capacity (>=8 means the
# buffer is heap-allocated; below 8 the characters live inline).
# Paths: heap/heap -> swap buffer pointers; this heap, other inline -> copy this buffer
# into the other object's buffer; this inline, other inline -> 0x562390 element swap;
# this inline, other heap -> copy this inline buffer into the other buffer.
# Limits: only this 120-byte body is transcribed. Callees 0x8F8D66 and 0x562390 are
# un-recovered dependencies. No behavioural claim is made; byte equality with the
# original span is the only verified claim.
.intel_syntax noprefix
.code32
.text
.global original_wide_string_swap
original_wide_string_swap:
    push ebp
    {load} mov ebp,esp
    push esi
    {load} mov esi,ecx
    push edi
    cmp DWORD PTR [esi+0x14],0x8
    jb .L_this_inline
    mov edi,DWORD PTR [ebp+0x8]
    cmp DWORD PTR [edi+0x14],0x8
    jb .L_this_heap_other_inline
    mov edx,DWORD PTR [esi]
    mov eax,DWORD PTR [edi]
    mov DWORD PTR [esi],eax
    mov DWORD PTR [edi],edx
    pop edi
    pop esi
    pop ebp
    ret 0x4
.L_this_heap_other_inline:
    mov eax,DWORD PTR [edi+0x10]
    push ebx
    mov ebx,DWORD PTR [esi]
    inc eax
    je .L_store_other_buffer
    {load} add eax,eax
    push eax
    push edi
    push esi
    call ext_copy
    add esp,0xc
.L_store_other_buffer:
    mov DWORD PTR [edi],ebx
    pop ebx
    pop edi
    pop esi
    pop ebp
    ret 0x4
.L_this_inline:
    mov ecx,DWORD PTR [ebp+0x8]
    cmp DWORD PTR [ecx+0x14],0x8
    jae .L_other_heap
    {load} mov edx,ecx
    {load} mov ecx,esi
    call ext_swap_elements
    pop edi
    pop esi
    pop ebp
    ret 0x4
.L_other_heap:
    mov eax,DWORD PTR [esi+0x10]
    mov edi,DWORD PTR [ecx]
    inc eax
    je .L_store_this_buffer
    {load} add eax,eax
    push eax
    push esi
    push ecx
    call ext_copy
    add esp,0xc
.L_store_this_buffer:
    mov DWORD PTR [esi],edi
    pop edi
    pop esi
    pop ebp
    ret 0x4

.equ ext_copy,0x8f8d66
.equ ext_swap_elements,0x562390
