# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA 0x4f8260; complete span through 0x4f8635.
.intel_syntax noprefix
.code32
.text
.equ security_check, 0x8f8958
.global original_controller_state_update
original_controller_state_update:
    push ebp
    {load} mov ebp,esp
    sub esp,0x1c
    mov eax,[0xbaabc0]
    {load} xor eax,ebp
    mov DWORD PTR [ebp-0x4],eax
    push ebx
    push esi
    {load} mov esi,ecx
    movss DWORD PTR [ebp-0x1c],xmm1
    xorps xmm0,xmm0
    push edi
    movdqu XMMWORD PTR [ebp-0x14],xmm0
    cmp DWORD PTR [esi+0x8],0x0
    mov eax,DWORD PTR [esi+0x18]
    mov DWORD PTR [esi+0x1c],eax
    mov eax,DWORD PTR [esi+0x20]
    mov DWORD PTR [esi+0x24],eax
    mov eax,0x48f
    jne L_4f82bc
    mov ebx,DWORD PTR [0x92d620]
    {load} xor edi,edi
L_4f82a1:
    lea eax,[ebp-0x14]
    push eax
    push DWORD PTR [esi+0x8]
    call ebx
    test eax,eax
    je L_4f82bc
    inc edi
    xorps xmm0,xmm0
    movdqu XMMWORD PTR [ebp-0x14],xmm0
    cmp edi,0x4
    jl L_4f82a1
L_4f82bc:
    cmp BYTE PTR [esi+0xd],0x0
    jne L_4f82cc
    test eax,eax
    jne L_4f82cc
    mov BYTE PTR [esi+0xe],0x1
    jmp L_4f8307
L_4f82cc:
    cmp BYTE PTR [esi+0xe],0x0
    je L_4f8303
    mov DWORD PTR [esi+0x18],0x0
    mov DWORD PTR [esi+0x28],0x0
    mov DWORD PTR [esi+0x2c],0x0
    mov DWORD PTR [esi+0x30],0x0
    mov DWORD PTR [esi+0x34],0x0
    mov DWORD PTR [esi+0x38],0x0
    mov DWORD PTR [esi+0x3c],0x0
L_4f8303:
    mov BYTE PTR [esi+0xe],0x0
L_4f8307:
    xorps xmm5,xmm5
    comiss xmm5,DWORD PTR [esi+0x44]
    jb L_4f8320
    {load} xor eax,eax
    mov BYTE PTR [esi+0x10],0x1
    mov DWORD PTR [esi+0x44],0x0
    mov DWORD PTR [esi+0x40],eax
L_4f8320:
    cmp BYTE PTR [esi+0xe],0x0
    je L_4f834c
    cmp BYTE PTR [esi+0x10],0x0
    je L_4f834c
    movzx eax,WORD PTR [esi+0x40]
    mov WORD PTR [ebp-0x18],ax
    movzx eax,WORD PTR [esi+0x42]
    mov WORD PTR [ebp-0x16],ax
    lea eax,[ebp-0x18]
    push eax
    push DWORD PTR [esi+0x8]
    call DWORD PTR [0x92d624]
    xorps xmm5,xmm5
L_4f834c:
    movss xmm0,DWORD PTR [esi+0x44]
    comiss xmm0,xmm5
    jbe L_4f8360
    subss xmm0,DWORD PTR [ebp-0x1c]
    movss DWORD PTR [esi+0x44],xmm0
L_4f8360:
    cmp BYTE PTR [esi+0xe],0x0
    mov BYTE PTR [esi+0x10],0x0
    je L_4f8582
    mov eax,DWORD PTR [esi+0x14]
    mov ecx,DWORD PTR [ebp-0x14]
    {load} cmp ecx,eax
    jne L_4f8380
    test eax,eax
    jne L_4f8582
L_4f8380:
    movzx eax,WORD PTR [ebp-0x10]
    movss xmm3,DWORD PTR [0xa06824]
    movss xmm4,DWORD PTR [0xa06834]
    movss xmm1,DWORD PTR [0xa06558]
    movss xmm2,DWORD PTR [0xa068ac]
    movss xmm6,DWORD PTR [0xa06908]
    mov DWORD PTR [esi+0x18],eax
    movsx eax,WORD PTR [ebp-0xc]
    mov DWORD PTR [esi+0x14],ecx
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    comiss xmm0,xmm3
    jbe L_4f83c8
    subss xmm0,xmm3
    jmp L_4f83d5
L_4f83c8:
    comiss xmm6,xmm0
    jbe L_4f83ed
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f83d5:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    jbe L_4f83e3
    movaps xmm0,xmm2
    jmp L_4f83f0
L_4f83e3:
    comiss xmm1,xmm0
    ja L_4f83f0
    movaps xmm0,xmm1
    jmp L_4f83f0
L_4f83ed:
    movaps xmm0,xmm5
L_4f83f0:
    movsx eax,WORD PTR [ebp-0xa]
    movss DWORD PTR [esi+0x28],xmm0
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    comiss xmm0,xmm3
    jbe L_4f840b
    subss xmm0,xmm3
    jmp L_4f8418
L_4f840b:
    comiss xmm6,xmm0
    jbe L_4f8430
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f8418:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    jbe L_4f8426
    movaps xmm0,xmm2
    jmp L_4f8433
L_4f8426:
    comiss xmm1,xmm0
    ja L_4f8433
    movaps xmm0,xmm1
    jmp L_4f8433
L_4f8430:
    movaps xmm0,xmm5
L_4f8433:
    movsx eax,WORD PTR [ebp-0x8]
    movss xmm3,DWORD PTR [0xa06828]
    movss xmm4,DWORD PTR [0xa06830]
    movss xmm6,DWORD PTR [0xa0690c]
    movss DWORD PTR [esi+0x2c],xmm0
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    comiss xmm0,xmm3
    jbe L_4f8466
    subss xmm0,xmm3
    jmp L_4f8473
L_4f8466:
    comiss xmm6,xmm0
    jbe L_4f848b
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f8473:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    jbe L_4f8481
    movaps xmm0,xmm2
    jmp L_4f848e
L_4f8481:
    comiss xmm1,xmm0
    ja L_4f848e
    movaps xmm0,xmm1
    jmp L_4f848e
L_4f848b:
    movaps xmm0,xmm5
L_4f848e:
    movsx eax,WORD PTR [ebp-0x6]
    movss DWORD PTR [esi+0x30],xmm0
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    comiss xmm0,xmm3
    jbe L_4f84a9
    subss xmm0,xmm3
    jmp L_4f84b6
L_4f84a9:
    comiss xmm6,xmm0
    jbe L_4f84ce
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f84b6:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    jbe L_4f84c4
    movaps xmm0,xmm2
    jmp L_4f84d1
L_4f84c4:
    comiss xmm1,xmm0
    ja L_4f84d1
    movaps xmm0,xmm1
    jmp L_4f84d1
L_4f84ce:
    movaps xmm0,xmm5
L_4f84d1:
    movzx eax,BYTE PTR [ebp-0xe]
    movss xmm7,DWORD PTR [0xa067e0]
    movss xmm3,DWORD PTR [0xa06794]
    movss xmm4,DWORD PTR [0xa0683c]
    movss xmm6,DWORD PTR [0xa068fc]
    movss DWORD PTR [esi+0x34],xmm0
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    mulss xmm0,xmm7
    comiss xmm0,xmm3
    jbe L_4f8510
    subss xmm0,xmm3
    jmp L_4f851d
L_4f8510:
    comiss xmm6,xmm0
    jbe L_4f8535
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f851d:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    jbe L_4f852b
    movaps xmm0,xmm2
    jmp L_4f8538
L_4f852b:
    comiss xmm1,xmm0
    ja L_4f8538
    movaps xmm0,xmm1
    jmp L_4f8538
L_4f8535:
    movaps xmm0,xmm5
L_4f8538:
    movzx eax,BYTE PTR [ebp-0xd]
    movss DWORD PTR [esi+0x38],xmm0
    movd xmm0,eax
    cvtdq2ps xmm0,xmm0
    mulss xmm0,xmm7
    comiss xmm0,xmm3
    jbe L_4f8557
    subss xmm0,xmm3
    jmp L_4f8564
L_4f8557:
    comiss xmm6,xmm0
    jbe L_4f8577
    addss xmm0,xmm3
    addss xmm0,xmm1
L_4f8564:
    divss xmm0,xmm4
    comiss xmm2,xmm0
    ja L_4f857d
    comiss xmm1,xmm0
    ja L_4f857a
    movaps xmm2,xmm1
    jmp L_4f857d
L_4f8577:
    movaps xmm0,xmm5
L_4f857a:
    movaps xmm2,xmm0
L_4f857d:
    movss DWORD PTR [esi+0x3c],xmm2
L_4f8582:
    mov eax,DWORD PTR [esi+0x18]
    {load} xor ecx,ecx
    test eax,0x1000
    mov edx,0x1
    cmovne ecx,edx
    test eax,0x2000
    je L_4f859e
    or ecx,0x2
L_4f859e:
    test eax,0x4000
    je L_4f85a8
    or ecx,0x4
L_4f85a8:
    test eax,0x8000
    je L_4f85b2
    or ecx,0x8
L_4f85b2:
    test al,0x10
    je L_4f85b9
    or ecx,0x10
L_4f85b9:
    test al,0x20
    je L_4f85c0
    or ecx,0x20
L_4f85c0:
    test al,0x1
    je L_4f85c7
    or ecx,0x40
L_4f85c7:
    test al,0x2
    je L_4f85d1
    or ecx,0x80
L_4f85d1:
    test al,0x4
    je L_4f85db
    or ecx,0x100
L_4f85db:
    test al,0x8
    je L_4f85e5
    or ecx,0x200
L_4f85e5:
    test al,al
    jns L_4f85ef
    or ecx,0x400
L_4f85ef:
    mov eax,DWORD PTR [esi+0x4]
    pop edi
    mov DWORD PTR [eax+0x8],ecx
    mov ecx,DWORD PTR [esi+0x4]
    mov eax,DWORD PTR [esi+0x28]
    mov DWORD PTR [ecx+0x18],eax
    mov eax,DWORD PTR [esi+0x2c]
    mov DWORD PTR [ecx+0x1c],eax
    mov ecx,DWORD PTR [esi+0x4]
    mov eax,DWORD PTR [esi+0x30]
    mov DWORD PTR [ecx+0x20],eax
    mov eax,DWORD PTR [esi+0x34]
    mov DWORD PTR [ecx+0x24],eax
    mov ecx,DWORD PTR [esi+0x4]
    mov eax,DWORD PTR [esi+0x38]
    mov DWORD PTR [ecx+0x28],eax
    mov ecx,DWORD PTR [esi+0x4]
    mov eax,DWORD PTR [esi+0x3c]
    pop esi
    pop ebx
    mov DWORD PTR [ecx+0x2c],eax
    mov ecx,DWORD PTR [ebp-0x4]
    {load} xor ecx,ebp
    call security_check
    {load} mov esp,ebp
    pop ebp
    ret
.section .note.GNU-stack,"",@progbits
