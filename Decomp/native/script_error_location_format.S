# Mechanically transcribed reference evidence, not reviewed source.
# VA 0x486be0, size 0xa4 (164 bytes), .text of Game.exe
# SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Script error location reporter: queries a source location description at
# 0x485d20, formats it, and either emits a located diagnostic through 0x484900
# or pushes an empty string value. Boundaries: int3 padding at 0x486bda..0x486bdf
# before and 0x486c84..0x486c8f after. Unresolved: message objects at
# 0x9fb7a8/0x9fb778 and the empty string at 0x9998bc are original .rdata.
.intel_syntax noprefix
.code32
.text

.equ stack_cookie, 0xbaabc0
.equ security_check_cookie, 0x8f8958
.equ script_location_query, 0x485d20
.equ script_format_into, 0x486090
.equ script_output_format, 0x484900
.equ script_error_grow, 0x4f2330
.equ script_string_intern, 0x4f5e40
.equ format_location, 0x9fb7a8
.equ format_location_value, 0x9fb778
.equ empty_text, 0x9998bc

.global original_script_error_location_format
original_script_error_location_format:
    push ebp
    {load} mov ebp, esp
    sub esp, 0x70
    mov eax, DWORD PTR ds:stack_cookie
    {load} xor eax, ebp
    mov DWORD PTR [ebp-0x4], eax
    push esi
    push edi
    lea eax, [ebp-0x70]
    {load} mov edi, ecx
    push eax
    call script_location_query
    add esp, 0x4
    test eax, eax
    je .Lno_location
    lea eax, [ebp-0x70]
    mov edx, format_location
    push eax
    {load} mov ecx, edi
    call script_format_into
    mov eax, DWORD PTR [ebp-0x5c]
    add esp, 0x4
    test eax, eax
    jle .Lno_location
    push eax
    lea eax, [ebp-0x4c]
    push eax
    push format_location_value
    push edi
    call script_output_format
    add esp, 0x10
    pop edi
    pop esi
    mov ecx, DWORD PTR [ebp-0x4]
    {load} xor ecx, ebp
    call security_check_cookie
    {load} mov esp, ebp
    pop ebp
    ret
.Lno_location:
    mov ecx, DWORD PTR [edi+0x10]
    mov eax, DWORD PTR [ecx+0x44]
    cmp eax, DWORD PTR [ecx+0x40]
    jb .Lstack_ready
    {load} mov ecx, edi
    call script_error_grow
.Lstack_ready:
    mov esi, DWORD PTR [edi+0x8]
    mov edx, empty_text
    push 0x0
    {load} mov ecx, edi
    call script_string_intern
    mov ecx, DWORD PTR [ebp-0x4]
    add esp, 0x4
    mov DWORD PTR [esi], eax
    {load} xor ecx, ebp
    mov DWORD PTR [esi+0x4], 0x4
    add DWORD PTR [edi+0x8], 0x8
    pop edi
    pop esi
    call security_check_cookie
    {load} mov esp, ebp
    pop ebp
    ret
