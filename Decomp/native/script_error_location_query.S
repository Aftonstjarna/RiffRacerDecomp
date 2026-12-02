# Mechanically transcribed reference evidence, not reviewed high-level source.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x485d20,0x485d92), size 0x72 (114 bytes), .text.
# Span SHA-256: bcf9768af9aae0a9b216d3de7ce227b597772d5c8f6779ce600fac003d32e017
# Dependency of accepted span script_error_location_format (0x486be0), where
# this address is the unresolved external declared as script_location_query.
# All three RET instructions at 0x485d76, 0x485d8c and 0x485d91 are included
# (0x485d91 is shared by the fallthrough and the 0x485d8d branch); INT3 padding
# at 0x485d92..0x485d9f is excluded.
# Limits: transcribed instruction bytes only; no claim about caller semantics,
# the [ecx+0x14]/[ecx+0x28]/[ecx+0x60]/[esi+0x14] object fields, or the
# unsigned 0x2aaaaaab division sequence.
.intel_syntax noprefix
.code32
.text
.global original_script_error_location_query
original_script_error_location_query:
    push ebp
    {load} mov ebp, esp
    push esi
    mov esi, DWORD PTR [ecx+0x14]
    test edx, edx
    jle no_scan
    push edi
    mov edi, DWORD PTR [ecx+0x28]
    nop
scan_loop:
    {load} cmp esi, edi
    jbe scan_done
    mov eax, DWORD PTR [esi+0x4]
    dec edx
    mov eax, DWORD PTR [eax]
    cmp BYTE PTR [eax+0x6], 0x0
    jne skip_level
    sub edx, DWORD PTR [esi+0x14]
skip_level:
    sub esi, 0x18
    test edx, edx
    jg scan_loop
scan_done:
    pop edi
    test edx, edx
no_scan:
    jne negative
    mov eax, DWORD PTR [ecx+0x28]
    {load} cmp esi, eax
    jbe zero_result
    mov ecx, DWORD PTR [ebp+0x8]
    {load} sub esi, eax
    mov eax, 0x2aaaaaab
    imul esi
    mov eax, 0x1
    sar edx, 0x2
    {load} mov esi, edx
    shr esi, 0x1f
    {load} add esi, edx
    mov DWORD PTR [ecx+0x60], esi
    pop esi
    pop ebp
    ret
negative:
    test edx, edx
    jns zero_result
    mov ecx, DWORD PTR [ebp+0x8]
    mov eax, 0x1
    pop esi
    mov DWORD PTR [ecx+0x60], 0x0
    pop ebp
    ret
zero_result:
    {load} xor eax, eax
    pop esi
    pop ebp
    ret
