# Mechanically transcribed reference evidence -- assembly tier only, not source recovery.
# Original evidence: /original/Game.exe SHA-256
#   2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2 (8,635,392 bytes)
# Span: VA 0x55BE40 (RVA 0x15BE40), 95 bytes, ends with padding at 0x55BE9F.
# Role: __thiscall factory. It is called with ECX=context from 0x4F8815 (inside the
# registered block "decode-worker-name-free" 0x4F87E0+681) and from 0x55DC95. The single
# stack argument is never read and the epilogue is plain "ret", so the caller pops it.
# Behaviour: bail out (return 0) unless the global ready flag at 0xBFCD24 is set; allocate
# 0x6FC8 bytes, construct the object with the caller's context, then either mark success
# and return it or run cleanup + free and return 0.
# Limits: only this 95-byte body is transcribed. Callees 0x589EC0, 0x58EA20, 0x58A800 and
# imports 0x92D39C (allocate) / 0x92D3A4 (free) remain un-recovered dependencies. This file
# makes no behavioural claim; byte equality with the original span is the only verified claim.
.intel_syntax noprefix
.code32
.text
.global original_decode_worker_create
original_decode_worker_create:
    cmp DWORD PTR [g_decode_ready],0x0
    push edi
    {load} mov edi,ecx
    je .L_not_ready
    push esi
    push 0x6fc8
    call DWORD PTR [g_allocate]
    {load} mov esi,eax
    add esp,0x4
    test esi,esi
    je .L_alloc_failed
    {load} mov edx,edi
    {load} mov ecx,esi
    call ext_construct
    {load} mov ecx,esi
    call ext_validate
    cmp eax,0x1
    je .L_success
    {load} mov ecx,esi
    call ext_destroy
    push esi
    call DWORD PTR [g_release]
    add esp,0x4
    {load} xor eax,eax
.L_alloc_failed:
    pop esi
    pop edi
    ret
.L_success:
    mov DWORD PTR [esi+0x6edc],0x1
    {load} mov eax,esi
    pop esi
    pop edi
    ret
.L_not_ready:
    {load} xor eax,eax
    pop edi
    ret

.equ g_decode_ready,0xbfcd24
.equ g_allocate,0x92d39c
.equ g_release,0x92d3a4
.equ ext_construct,0x589ec0
.equ ext_validate,0x58ea20
.equ ext_destroy,0x58a800
