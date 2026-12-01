# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x453310,0x453335), 37 bytes; following INT3 padding excluded.
# ECX=secondary-base this pointer; the helper at 0x4533A0 is a separate dependency.
.intel_syntax noprefix
.code32
.text
.equ DESTRUCTOR,0x4533a0
.equ OPERATOR_DELETE,0x92d4b0
.global original_resource_instance_deleting_destructor_thunk
original_resource_instance_deleting_destructor_thunk:
    push ebp
    {load} mov ebp,esp
    push esi
    lea esi,[ecx-0x14]
    {load} mov ecx,esi
    call DESTRUCTOR
    test BYTE PTR [ebp+0x8],0x1
    je .Lno_delete
    push esi
    call DWORD PTR ds:OPERATOR_DELETE
    add esp,0x4
.Lno_delete:
    {load} mov eax,esi
    pop esi
    pop ebp
    ret 0x4
.section .note.GNU-stack,"",@progbits
