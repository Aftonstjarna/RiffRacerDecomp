# Mechanically transcribed reference evidence, not reviewed source.
# VA 0x486af0, size 0xea (234 bytes), .text of Game.exe
# SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Script error reporter: formats the current source position and forwards a
# three-argument diagnostic to 0x486c90. Boundaries: int3 padding at
# 0x486ae1..0x486aef before and 0x486bda..0x486bdf after; both ret paths end
# inside the same span. Unresolved: the formatted message objects at
# 0x9fb688/0x9fb71c/0x9fb73c/0x9fb75c/0x9fb774 are original .rdata.
.intel_syntax noprefix
.code32
.text

.equ stack_cookie, 0xbaabc0
.equ security_check_cookie, 0x8f8958
.equ script_format_into, 0x486090
.equ script_error_format_dispatch, 0x486c90
.equ format_position, 0x9fb774
.equ compare_text, 0x9fb688
.equ empty_text, 0x9f99d0
.equ format_no_source, 0x9fb71c
.equ format_with_source, 0x9fb73c
.equ format_source_short, 0x9fb75c

.global original_script_error_report_position
original_script_error_report_position:
    push ebp
    {load} mov ebp, esp
    sub esp, 0x70
    mov eax, DWORD PTR ds:stack_cookie
    {load} xor eax, ebp
    mov DWORD PTR [ebp-0x4], eax
    push ebx
    mov ebx, DWORD PTR [ebp+0x8]
    push esi
    {load} mov esi, ecx
    push edi
    {load} mov edi, edx
    mov ecx, DWORD PTR [esi+0x14]
    mov eax, DWORD PTR [esi+0x28]
    {load} cmp ecx, eax
    jbe .Lno_source
    {load} sub ecx, eax
    mov eax, 0x2aaaaaab
    imul ecx
    {load} mov ecx, esi
    sar edx, 0x2
    {load} mov eax, edx
    shr eax, 0x1f
    {load} add eax, edx
    mov edx, format_position
    mov DWORD PTR [ebp-0x10], eax
    lea eax, [ebp-0x70]
    push eax
    call script_format_into
    mov eax, DWORD PTR [ebp-0x68]
    add esp, 0x4
    mov ecx, compare_text
    {disp32} lea esp, [esp+0x0]
.Lcompare_loop:
    mov dl, BYTE PTR [eax]
    cmp dl, BYTE PTR [ecx]
    jne .Lcompare_differ
    test dl, dl
    je .Lcompare_equal
    mov dl, BYTE PTR [eax+0x1]
    cmp dl, BYTE PTR [ecx+0x1]
    jne .Lcompare_differ
    add eax, 0x2
    add ecx, 0x2
    test dl, dl
    jne .Lcompare_loop
.Lcompare_equal:
    {load} xor eax, eax
    jmp .Lcompare_done
.Lcompare_differ:
    {load} sbb eax, eax
    or eax, 0x1
.Lcompare_done:
    test eax, eax
    jne .Lwith_position
    dec edi
    jne .Lwith_position
    push ebx
    push DWORD PTR [ebp-0x6c]
    push format_no_source
    jmp .Lshort_report
.Lwith_position:
    mov eax, DWORD PTR [ebp-0x6c]
    mov ecx, empty_text
    test eax, eax
    push ebx
    cmovne ecx, eax
    push ecx
    push edi
    push format_with_source
    push esi
    mov DWORD PTR [ebp-0x6c], ecx
    call script_error_format_dispatch
    add esp, 0x14
    pop edi
    pop esi
    pop ebx
    mov ecx, DWORD PTR [ebp-0x4]
    {load} xor ecx, ebp
    call security_check_cookie
    {load} mov esp, ebp
    pop ebp
    ret
.Lno_source:
    push ebx
    push edi
    push format_source_short
.Lshort_report:
    push esi
    call script_error_format_dispatch
    mov ecx, DWORD PTR [ebp-0x4]
    add esp, 0x10
    {load} xor ecx, ebp
    pop edi
    pop esi
    pop ebx
    call security_check_cookie
    {load} mov esp, ebp
    pop ebp
    ret
