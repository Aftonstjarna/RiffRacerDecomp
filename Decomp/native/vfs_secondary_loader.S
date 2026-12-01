# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2; VA 0x55ed80.
# Original bytes: 0x55ed80-0x55f3a6 (0x627 bytes), ending at plain ret; INT3 padding follows.
.intel_syntax noprefix
.code32
.text
.global original_vfs_secondary_loader
original_vfs_secondary_loader:
    push   ebp
    {load} mov    ebp,esp
    push 0xffffffff
    push 0x906f93
    mov    eax,fs:0x0
    push   eax
    sub    esp,0x9c
    mov    eax,ds:0xbaabc0
    {load} xor    eax,ebp
    mov    DWORD PTR [ebp-0x10],eax
    push   ebx
    push   esi
    push   edi
    push   eax
    lea    eax,[ebp-0xc]
    mov    fs:0x0,eax
    {load} mov    edi,ecx
    mov    DWORD PTR [ebp-0x74],edi
    mov    DWORD PTR [ebp-0x90],0x0
    mov    DWORD PTR [ebp-0x8c],0x0
    mov    DWORD PTR [ebp-0x88],0x0
    mov    DWORD PTR [ebp-0x4],0x0
    lea    edx,[ebp-0x90]
    mov    ecx,DWORD PTR ds:0xbfcd08
    lea    ecx,[ecx+0x14]
    call target_55e130
    mov    ecx,DWORD PTR [ebp-0x8c]
    mov    eax,0x92492493
    sub    ecx,DWORD PTR [ebp-0x90]
    imul   ecx
    {load} add    edx,ecx
    mov    ecx,DWORD PTR [edi+0x4c]
    sub    ecx,DWORD PTR [edi+0x48]
    sar    edx,0x4
    {load} mov    eax,edx
    shr    eax,0x1f
    {load} add    eax,edx
    mov    DWORD PTR [ebp-0x7c],eax
    mov    eax,0x66666667
    imul   ecx
    mov    ecx,DWORD PTR [edi+0x50]
    mov    eax,0x66666667
    sub    ecx,DWORD PTR [edi+0x48]
    sar    edx,0x3
    {load} mov    esi,edx
    shr    esi,0x1f
    {load} add    esi,edx
    add    esi,DWORD PTR [ebp-0x7c]
    imul   ecx
    sar    edx,0x3
    {load} mov    eax,edx
    shr    eax,0x1f
    {load} add    eax,edx
    {load} cmp    eax,esi
    jae L55ee5f
    cmp    esi,0xccccccc
    jbe L55ee56
    push 0x999938
    call   DWORD PTR ds:0x92d168
L55ee56:
    push   esi
    lea    ecx,[edi+0x48]
    call target_52c750
L55ee5f:
    cmp    DWORD PTR [ebp-0x7c],0x0
    mov    ebx,DWORD PTR ds:0x92d4b0
    jbe L55f33e
    mov    esi,DWORD PTR [ebp-0x90]
    add    esi,0x4
    mov    DWORD PTR [ebp-0x80],esi
    jmp L55ee80
    {disp8} lea    ecx,[ecx+0x0]
L55ee80:
    mov    eax,DWORD PTR [esi-0x4]
    lea    ecx,[ebp-0x58]
    push 0xa00908
    {load} mov    edx,esi
    mov    DWORD PTR [ebp-0x98],eax
    call target_561d40
    add    esp,0x4
    mov    BYTE PTR [ebp-0x4],0x1
    lea    edx,[ebp-0x58]
    cmp    DWORD PTR [ebp-0x44],0x8
    mov    DWORD PTR [ebp-0x2c],0x7
    cmovae edx,DWORD PTR [ebp-0x58]
    {load} xor    eax,eax
    mov    DWORD PTR [ebp-0x30],0x0
    mov    WORD PTR [ebp-0x40],ax
    cmp    WORD PTR [edx],ax
    je L55eee2
    {load} mov    eax,edx
    lea    esi,[eax+0x2]
    jmp L55eed0
    {disp32} lea    ebx,[ebx+0x0]
L55eed0:
    mov    cx,WORD PTR [eax]
    add    eax,0x2
    test   cx,cx
    jne L55eed0
    {load} sub    eax,esi
    mov    esi,DWORD PTR [ebp-0x80]
    sar    eax,1
L55eee2:
    push   eax
    push   edx
    lea    ecx,[ebp-0x40]
    call target_44f9b0
    lea    eax,[ebp-0x40]
    mov    BYTE PTR [ebp-0x4],0x2
    push   eax
    lea    eax,[ebp-0xa4]
    {load} mov    ecx,edi
    push   eax
    call target_560780
    test   al,al
    mov    BYTE PTR [ebp-0x4],0x1
    sete   al
    cmp    DWORD PTR [ebp-0x2c],0x8
    mov    BYTE PTR [ebp-0x75],al
    jb L55ef1f
    push   DWORD PTR [ebp-0x40]
    call   ebx
    mov    al,BYTE PTR [ebp-0x75]
    add    esp,0x4
L55ef1f:
    test   al,al
    je L55ef6b
    lea    ebx,[edi+0x58]
    mov    edi,DWORD PTR [ebp-0x98]
    {load} mov    ecx,ebx
    lea    eax,[edi+0x1]
    push   eax
    call target_55ddd0
    {load} mov    edx,edi
    mov    esi,0x1
    shr    edx,0x5
    {load} mov    eax,edx
    shl    eax,0x5
    {load} sub    edi,eax
    mov    eax,DWORD PTR [ebx]
    {load} mov    ecx,edi
    shl    esi,cl
    lea    ecx,[eax+edx*4]
    {load} mov    eax,esi
    not    eax
    and    DWORD PTR [ecx],eax
    mov    eax,DWORD PTR [ebx]
    or     DWORD PTR [eax+edx*4],esi
    mov    BYTE PTR [ebp-0x4],0x0
    mov    ebx,DWORD PTR ds:0x92d4b0
    jmp L55f31b
L55ef6b:
    push 0xa0098c
    {load} mov    edx,esi
    lea    ecx,[ebp-0x28]
    call target_561d40
    add    esp,0x4
    mov    BYTE PTR [ebp-0x4],0x3
    lea    ecx,[ebp-0x28]
    cmp    DWORD PTR [ebp-0x14],0x8
    cmovae ecx,DWORD PTR [ebp-0x28]
    call target_598420
    cmp    DWORD PTR [ebp-0x14],0x8
    lea    ecx,[ebp-0x28]
    {load} mov    esi,eax
    cmovae ecx,DWORD PTR [ebp-0x28]
    mov    DWORD PTR [ebp-0xa4],esi
    call target_598420
    {load} mov    edi,eax
    mov    DWORD PTR [ebp-0xa0],edi
    test   esi,esi
    je L55f139
    test   edi,edi
    je L55f139
    lea    eax,[ebp-0xa4]
    push   eax
    call target_560cb0
    test   al,al
    jne L55f09c
    lea    eax,[ebp-0x58]
    mov    edx,0xa009fc
    push   eax
    lea    ecx,[ebp-0x70]
    call target_561e50
    add    esp,0x4
    push 0xa00a00
    {load} mov    edx,eax
    mov    BYTE PTR [ebp-0x4],0x5
    lea    ecx,[ebp-0x40]
    call target_561f40
    mov    esi,DWORD PTR [ebp-0x74]
    add    esp,0x4
    add    esi,0x30
    mov    DWORD PTR [ebp-0x84],eax
    {load} cmp    esi,eax
    je L55f03d
    cmp    DWORD PTR [esi+0x14],0x8
    jb L55f022
    push   DWORD PTR [esi]
    call   ebx
    mov    eax,DWORD PTR [ebp-0x84]
    add    esp,0x4
L55f022:
    {load} xor    ecx,ecx
    mov    DWORD PTR [esi+0x14],0x7
    mov    DWORD PTR [esi+0x10],0x0
    mov    WORD PTR [esi],cx
    {load} mov    ecx,esi
    push   eax
    call target_44f890
L55f03d:
    cmp    DWORD PTR [ebp-0x2c],0x8
    jb L55f04b
    push   DWORD PTR [ebp-0x40]
    call   ebx
    add    esp,0x4
L55f04b:
    {load} xor    eax,eax
    mov    BYTE PTR [ebp-0x4],0x3
    cmp    DWORD PTR [ebp-0x5c],0x8
    mov    DWORD PTR [ebp-0x2c],0x7
    mov    DWORD PTR [ebp-0x30],0x0
    mov    WORD PTR [ebp-0x40],ax
    jb L55f071
    push   DWORD PTR [ebp-0x70]
    call   ebx
    add    esp,0x4
L55f071:
    {load} mov    ecx,edi
    call target_598770
    mov    ecx,DWORD PTR [ebp-0xa4]
    call target_598770
    mov    ecx,DWORD PTR [ebp-0x9c]
    test   ecx,ecx
    je L55f2b8
    push   ecx
    call target_55ed40
    jmp L55f2b8
L55f09c:
    mov    eax,DWORD PTR [ebp-0x74]
    {load} xor    esi,esi
    mov    ecx,DWORD PTR [eax+0x4c]
    sub    ecx,DWORD PTR [eax+0x48]
    mov    eax,0x66666667
    imul   ecx
    mov    eax,DWORD PTR [ebp-0x74]
    sar    edx,0x3
    {load} mov    edi,edx
    shr    edi,0x1f
    mov    ecx,DWORD PTR [eax+0x4c]
    {load} add    edi,edx
    sub    ecx,DWORD PTR [eax+0x48]
    mov    eax,0x66666667
    imul   ecx
    sar    edx,0x3
    {load} mov    eax,edx
    shr    eax,0x1f
    {load} add    eax,edx
    je L55f110
    mov    eax,DWORD PTR [ebp-0x74]
    mov    ecx,DWORD PTR [eax+0x4c]
    sub    ecx,DWORD PTR [eax+0x48]
    mov    eax,0x66666667
    imul   ecx
    mov    eax,DWORD PTR [ebp-0x74]
    sar    edx,0x3
    {load} mov    ecx,edx
    shr    ecx,0x1f
    mov    eax,DWORD PTR [eax+0x48]
    {load} add    ecx,edx
    mov    edx,DWORD PTR [ebp-0x98]
    add    eax,0xc
    {disp8} lea    ecx,[ecx+0x0]
L55f100:
    cmp    DWORD PTR [eax],edx
    jbe L55f10e
    inc    esi
    add    eax,0x14
    {load} cmp    esi,ecx
    jb L55f100
    jmp L55f110
L55f10e:
    {load} mov    edi,esi
L55f110:
    mov    edx,DWORD PTR [ebp-0x74]
    lea    ecx,[edi+edi*4]
    mov    eax,DWORD PTR [edx+0x48]
    lea    eax,[eax+ecx*4]
    lea    ecx,[ebp-0xa4]
    push   ecx
    push   ecx
    push   eax
    lea    eax,[ebp-0xa8]
    push   eax
    lea    ecx,[edx+0x48]
    call target_561960
    jmp L55f2fa
L55f139:
    lea    eax,[ebp-0x58]
    mov    edx,0xa009fc
    push   eax
    lea    ecx,[ebp-0x70]
    call target_561e50
    add    esp,0x4
    push 0xa00a00
    {load} mov    edx,eax
    mov    BYTE PTR [ebp-0x4],0x4
    lea    ecx,[ebp-0x40]
    call target_561f40
    mov    esi,DWORD PTR [ebp-0x74]
    add    esp,0x4
    add    esi,0x30
    mov    DWORD PTR [ebp-0x84],eax
    {load} cmp    esi,eax
    je L55f1a1
    cmp    DWORD PTR [esi+0x14],0x8
    jb L55f186
    push   DWORD PTR [esi]
    call   ebx
    mov    eax,DWORD PTR [ebp-0x84]
    add    esp,0x4
L55f186:
    {load} xor    ecx,ecx
    mov    DWORD PTR [esi+0x14],0x7
    mov    DWORD PTR [esi+0x10],0x0
    mov    WORD PTR [esi],cx
    {load} mov    ecx,esi
    push   eax
    call target_44f890
L55f1a1:
    cmp    DWORD PTR [ebp-0x2c],0x8
    jb L55f1af
    push   DWORD PTR [ebp-0x40]
    call   ebx
    add    esp,0x4
L55f1af:
    {load} xor    eax,eax
    mov    BYTE PTR [ebp-0x4],0x3
    cmp    DWORD PTR [ebp-0x5c],0x8
    mov    DWORD PTR [ebp-0x2c],0x7
    mov    DWORD PTR [ebp-0x30],0x0
    mov    WORD PTR [ebp-0x40],ax
    jb L55f1d5
    push   DWORD PTR [ebp-0x70]
    call   ebx
    add    esp,0x4
L55f1d5:
    test   edi,edi
    je L55f223
    cmp    DWORD PTR [edi+0x58],0x0
    je L55f1e6
    {load} mov    ecx,edi
    call target_598ba0
L55f1e6:
    mov    esi,DWORD PTR [edi]
    push   DWORD PTR [esi+0x3c]
    call   DWORD PTR ds:0x92d0d4
    push   DWORD PTR [esi]
    call   DWORD PTR ds:0x92d0d4
    push   DWORD PTR [esi+0x6c]
    call   DWORD PTR ds:0x92d3a4
    add    esp,0x4
    push   DWORD PTR [esi+0x70]
    call   DWORD PTR ds:0x92d3a4
    add    esp,0x4
    push   esi
    mov    esi,DWORD PTR ds:0x92d3a4
    call   esi
    add    esp,0x4
    push   edi
    call   esi
    add    esp,0x4
L55f223:
    mov    edi,DWORD PTR [ebp-0xa4]
    test   edi,edi
    je L55f277
    cmp    DWORD PTR [edi+0x58],0x0
    je L55f23a
    {load} mov    ecx,edi
    call target_598ba0
L55f23a:
    mov    esi,DWORD PTR [edi]
    push   DWORD PTR [esi+0x3c]
    call   DWORD PTR ds:0x92d0d4
    push   DWORD PTR [esi]
    call   DWORD PTR ds:0x92d0d4
    push   DWORD PTR [esi+0x6c]
    call   DWORD PTR ds:0x92d3a4
    add    esp,0x4
    push   DWORD PTR [esi+0x70]
    call   DWORD PTR ds:0x92d3a4
    add    esp,0x4
    push   esi
    mov    esi,DWORD PTR ds:0x92d3a4
    call   esi
    add    esp,0x4
    push   edi
    call   esi
    add    esp,0x4
L55f277:
    mov    esi,DWORD PTR [ebp-0x9c]
    test   esi,esi
    je L55f2b8
    push   DWORD PTR [esi+0x18]
    mov    edi,DWORD PTR ds:0x92d4a0
    call   edi
    add    esp,0x4
    mov    DWORD PTR [esi+0x18],0x0
    push   DWORD PTR [esi+0xc]
    call   edi
    add    esp,0x4
    mov    DWORD PTR [esi+0xc],0x0
    push   DWORD PTR [esi]
    call   edi
    add    esp,0x4
    mov    DWORD PTR [esi],0x0
    push   esi
    call   ebx
    add    esp,0x4
L55f2b8:
    mov    edi,DWORD PTR [ebp-0x98]
    mov    ebx,DWORD PTR [ebp-0x74]
    lea    eax,[edi+0x1]
    push   eax
    lea    ecx,[ebx+0x58]
    call target_55ddd0
    {load} mov    edx,edi
    mov    esi,0x1
    shr    edx,0x5
    {load} mov    eax,edx
    shl    eax,0x5
    {load} sub    edi,eax
    mov    eax,DWORD PTR [ebx+0x58]
    {load} mov    ecx,edi
    shl    esi,cl
    lea    ecx,[eax+edx*4]
    {load} mov    eax,esi
    not    eax
    and    DWORD PTR [ecx],eax
    mov    eax,DWORD PTR [ebx+0x58]
    mov    ebx,DWORD PTR ds:0x92d4b0
    or     DWORD PTR [eax+edx*4],esi
L55f2fa:
    cmp    DWORD PTR [ebp-0x14],0x8
    jb L55f308
    push   DWORD PTR [ebp-0x28]
    call   ebx
    add    esp,0x4
L55f308:
    {load} xor    eax,eax
    mov    BYTE PTR [ebp-0x4],al
    mov    WORD PTR [ebp-0x28],ax
    mov    DWORD PTR [ebp-0x18],eax
    mov    DWORD PTR [ebp-0x14],0x7
L55f31b:
    cmp    DWORD PTR [ebp-0x44],0x8
    jb L55f329
    push   DWORD PTR [ebp-0x58]
    call   ebx
    add    esp,0x4
L55f329:
    mov    esi,DWORD PTR [ebp-0x80]
    mov    edi,DWORD PTR [ebp-0x74]
    add    esi,0x1c
    dec    DWORD PTR [ebp-0x7c]
    mov    DWORD PTR [ebp-0x80],esi
    jne L55ee80
L55f33e:
    mov    eax,DWORD PTR [ebp-0x90]
    test   eax,eax
    je L55f38b
    mov    edi,DWORD PTR [ebp-0x8c]
    {load} cmp    eax,edi
    je L55f385
    lea    esi,[eax+0x18]
L55f355:
    cmp    DWORD PTR [esi],0x8
    jb L55f362
    push   DWORD PTR [esi-0x14]
    call   ebx
    add    esp,0x4
L55f362:
    {load} xor    eax,eax
    mov    DWORD PTR [esi],0x7
    mov    DWORD PTR [esi-0x4],0x0
    mov    WORD PTR [esi-0x14],ax
    add    esi,0x1c
    lea    eax,[esi-0x18]
    {load} cmp    eax,edi
    jne L55f355
    mov    eax,DWORD PTR [ebp-0x90]
L55f385:
    push   eax
    call   ebx
    add    esp,0x4
L55f38b:
    mov    ecx,DWORD PTR [ebp-0xc]
    mov    DWORD PTR fs:0x0,ecx
    pop    ecx
    pop    edi
    pop    esi
    pop    ebx
    mov    ecx,DWORD PTR [ebp-0x10]
    {load} xor    ecx,ebp
    call target_8f8958
    {load} mov    esp,ebp
    pop    ebp
    ret
.equ target_44f890,0x44f890
.equ target_44f9b0,0x44f9b0
.equ target_52c750,0x52c750
.equ target_55ddd0,0x55ddd0
.equ target_55e130,0x55e130
.equ target_55ed40,0x55ed40
.equ target_560780,0x560780
.equ target_560cb0,0x560cb0
.equ target_561960,0x561960
.equ target_561d40,0x561d40
.equ target_561e50,0x561e50
.equ target_561f40,0x561f40
.equ target_598420,0x598420
.equ target_598770,0x598770
.equ target_598ba0,0x598ba0
.equ target_8f8958,0x8f8958
.section .note.GNU-stack,"",@progbits
