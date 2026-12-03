# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x562390,0x5623cf); next routine begins at 0x5623cf.
# Limits: instruction transcription only; no C++ source or behavioral claim.
.intel_syntax noprefix
.code32
.text
.global original_swap_16_bytes_two_buffers
original_swap_16_bytes_two_buffers:
    push   ebx
    {load} mov    ebx,edx
    {load} cmp    ecx,ebx
    je     .L_swap_done
    push   esi
    push   edi
    lea    eax,[ecx+0x10]
    {load} xor    edx,edx
    {load} mov    edi,eax
    {load} xor    esi,esi
    {load} sub    edi,ecx
    inc    edi
    shr    edi,1
    {load} cmp    ecx,eax
    cmova  edi,edx
    test   edi,edi
    je     .L_swap_popped
    {load} sub    ebx,ecx
.L_swap_loop:
    mov    ax,WORD PTR [ebx+ecx*1]
    lea    ecx,[ecx+0x2]
    movzx  edx,WORD PTR [ecx-0x2]
    inc    esi
    mov    WORD PTR [ecx-0x2],ax
    mov    WORD PTR [ebx+ecx*1-0x2],dx
    {load} cmp    esi,edi
    jne    .L_swap_loop
.L_swap_popped:
    pop    edi
    pop    esi
.L_swap_done:
    pop    ebx
    ret
