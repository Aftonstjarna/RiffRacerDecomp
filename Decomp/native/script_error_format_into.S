# Mechanically transcribed reference evidence, not reviewed high-level source.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x486090,0x486144), size 0xb4 (180 bytes), .text.
# Span SHA-256: a09d6601e6383ea4d753ae640943b576d1c06cc31ae5903074d5a94d6baf138e
# Dependency of accepted spans script_error_location_format (0x486be0) and
# script_error_report_position (0x486af0), which declare this address as the
# unresolved external script_format_into. Single entry and single RET at
# 0x486143; INT3 padding 0x486144..0x48614f excluded.
# Limits: transcribed instruction bytes only. Unresolved external callees
# 0x485f70, 0x485e70 remain unrecovered, and the 0x92d394 import slot is
# original .idata data; no claim about the format-spec grammar is made.
.intel_syntax noprefix
.code32
.text

.equ script_parse_spec, 0x485f70
.equ script_format_finish, 0x485e70
.equ script_stack_resize, 0x4f4ef0
.equ script_string_convert_import, 0x92d394

.global original_script_error_format_into
original_script_error_format_into:
    push ebp
    {load} mov ebp, esp
    push ecx
    push ebx
    {load} mov ebx, edx
    mov edx, DWORD PTR [ebp+0x8]
    push esi
    push edi
    {load} mov esi, ecx
    {load} xor edi, edi
    {load} xor ecx, ecx
    cmp BYTE PTR [ebx], 0x3e
    jne not_stack_spec
    mov eax, DWORD PTR [esi+0x8]
    inc ebx
    add eax, 0xfffffff8
    mov edi, DWORD PTR [eax]
    mov DWORD PTR [esi+0x8], eax
    jmp spec_ready
not_stack_spec:
    mov eax, DWORD PTR [edx+0x60]
    test eax, eax
    je spec_ready
    lea ecx, [eax+eax*2]
    mov eax, DWORD PTR [esi+0x28]
    lea ecx, [eax+ecx*8]
    mov eax, DWORD PTR [ecx+0x4]
    mov edi, DWORD PTR [eax]
spec_ready:
    push ecx
    push edi
    push edx
    {load} mov edx, ebx
    {load} mov ecx, esi
    call script_parse_spec
    push 0x66
    push ebx
    mov DWORD PTR [ebp-0x4], eax
    call DWORD PTR ds:script_string_convert_import
    add esp, 0x14
    test eax, eax
    je convert_failed
    mov eax, DWORD PTR [esi+0x8]
    test edi, edi
    jne store_string
    mov DWORD PTR [eax+0x4], edi
    jmp value_stored
store_string:
    mov DWORD PTR [eax], edi
    mov DWORD PTR [eax+0x4], 0x6
value_stored:
    mov eax, DWORD PTR [esi+0x1c]
    sub eax, DWORD PTR [esi+0x8]
    cmp eax, 0x8
    jg stack_ok
    mov edx, DWORD PTR [esi+0x2c]
    {load} mov ecx, esi
    cmp edx, 0x1
    jl grow_one
    {load} add edx, edx
    jmp grow
grow_one:
    inc edx
grow:
    call script_stack_resize
stack_ok:
    add DWORD PTR [esi+0x8], 0x8
convert_failed:
    push 0x4c
    push ebx
    call DWORD PTR ds:script_string_convert_import
    add esp, 0x8
    test eax, eax
    je done
    {load} mov edx, edi
    {load} mov ecx, esi
    call script_format_finish
done:
    mov eax, DWORD PTR [ebp-0x4]
    pop edi
    pop esi
    pop ebx
    {load} mov esp, ebp
    pop ebp
    ret
