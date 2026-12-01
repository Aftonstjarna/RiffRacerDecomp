# Mechanically transcribed reference evidence for original Game.exe.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4853a0,0x4853ec); both stack cleanup and the single return included.
# External callees are addressed by VA and remain outside this evidence.
.intel_syntax noprefix
.code32
.text
.global original_script_gc_free_list_object_dispose
.equ dep_4f49b0,0x4f49b0
.equ dep_4f7d10,0x4f7d10
original_script_gc_free_list_object_dispose:
    push esi
    mov.s esi,edx
    push edi
    mov.s edi,ecx
    mov.s ecx,esi
    mov edx,DWORD PTR [esi+0x20]
    call dep_4f49b0
    mov eax,DWORD PTR [esi+0x30]
    mov.s ecx,edi
    mov edx,DWORD PTR [esi+0x28]
    push 0
    lea eax,[eax+eax*2]
    shl eax,3
    push eax
    call dep_4f7d10
    mov eax,DWORD PTR [esi+0x2c]
    mov.s ecx,edi
    mov edx,DWORD PTR [esi+0x20]
    shl eax,3
    push 0
    push eax
    call dep_4f7d10
    push 0
    push 0x68
    mov.s edx,esi
    mov.s ecx,edi
    call dep_4f7d10
    add esp,0x18
    pop edi
    pop esi
    ret
.section .note.GNU-stack,"",@progbits
