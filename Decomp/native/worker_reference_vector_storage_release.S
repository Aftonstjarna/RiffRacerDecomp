# Mechanically transcribed reference evidence for original Game.exe.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x43ed80,0x43edb3); conditional release path and both returns included.
# External callees and the IAT slot are addressed by VA and remain outside this evidence.
.intel_syntax noprefix
.code32
.text
.global original_worker_reference_vector_storage_release
.equ dep_43ee20,0x43ee20
.equ dep_iat_92d4b0,0x92d4b0
original_worker_reference_vector_storage_release:
    push esi
    mov.s esi,ecx
    mov eax,DWORD PTR [esi]
    test eax,eax
    je .Lrelease_done
    push DWORD PTR [esi+0x4]
    push eax
    call dep_43ee20
    push DWORD PTR [esi]
    call DWORD PTR [dep_iat_92d4b0]
    add esp,0x4
    mov DWORD PTR [esi],0
    mov DWORD PTR [esi+0x4],0
    mov DWORD PTR [esi+0x8],0
.Lrelease_done:
    pop esi
    ret
.section .note.GNU-stack,"",@progbits
