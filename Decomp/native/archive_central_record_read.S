# Mechanically transcribed reference evidence; Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# Original VA [0x5987c0,0x598a7c); external calls and behavior not independently validated.
.intel_syntax noprefix
.code32
.text
.global original_archive_central_record_read
.equ read_u32,0x5981c0
.equ buffered_read,0x597fc0
original_archive_central_record_read:
    push   ebp
    {load} mov ebp,esp
    sub    esp,0x28
    push   ebx
    push   esi
    push   edi
    {load} mov esi,ecx
    mov    DWORD PTR [ebp-0x10],edx
    {load} xor edi,edi
    test   esi,esi
    jne L_5987de
    lea    eax,[ecx-0x66]
    pop    edi
    pop    esi
    pop    ebx
    {load} mov esp,ebp
    pop    ebp
    ret
L_5987de:
    mov    edx,DWORD PTR [esi+0x20]
    add    edx,DWORD PTR [esi+0x10]
    mov    eax,DWORD PTR [esi]
    mov    ecx,DWORD PTR [esi+0x24]
    adc    ecx,DWORD PTR [esi+0x14]
    mov    DWORD PTR [eax+0x30],edx
    lea    edx,[ebp-0x8]
    mov    DWORD PTR [eax+0x34],ecx
    {load} mov ecx,esi
    call read_u32
    test   eax,eax
    je L_598805
    or     edi,0xffffffff
    jmp L_598814
L_598805:
    cmp    DWORD PTR [ebp-0x8],0x2014b50
    mov    eax,0xffffff99
    cmovne edi,eax
L_598814:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x2]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x2]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_59886b
    movzx  ebx,BYTE PTR [ebp-0x1]
    jmp L_59886d
L_59886b:
    {load} xor ebx,ebx
L_59886d:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x2]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_598888
    movzx  eax,BYTE PTR [ebp-0x2]
    jmp L_59888a
L_598888:
    {load} xor eax,eax
L_59888a:
    shl    eax,0x8
    lea    edx,[ebp-0x2]
    push   ecx
    {load} add eax,ebx
    {load} mov ecx,esi
    push   0x1
    mov    DWORD PTR [ebp-0x24],eax
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_5988ad
    movzx  ebx,BYTE PTR [ebp-0x2]
    jmp L_5988af
L_5988ad:
    {load} xor ebx,ebx
L_5988af:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_5988ca
    movzx  eax,BYTE PTR [ebp-0x1]
    jmp L_5988cc
L_5988ca:
    {load} xor eax,eax
L_5988cc:
    shl    eax,0x8
    lea    edx,[ebp-0xc]
    {load} add eax,ebx
    {load} mov ecx,esi
    mov    DWORD PTR [ebp-0x20],eax
    call read_u32
    or     ebx,0xffffffff
    lea    edx,[ebp-0xc]
    test   eax,eax
    {load} mov ecx,esi
    cmovne edi,ebx
    call read_u32
    lea    edx,[ebp-0x1c]
    {load} mov ecx,esi
    call read_u32
    test   eax,eax
    lea    edx,[ebp-0x18]
    {load} mov ecx,esi
    cmovne edi,ebx
    call read_u32
    push   ecx
    test   eax,eax
    lea    edx,[ebp-0x2]
    push   0x1
    {load} mov ecx,esi
    cmovne edi,ebx
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_598929
    movzx  ebx,BYTE PTR [ebp-0x2]
    jmp L_59892b
L_598929:
    {load} xor ebx,ebx
L_59892b:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_598946
    movzx  eax,BYTE PTR [ebp-0x1]
    jmp L_598948
L_598946:
    {load} xor eax,eax
L_598948:
    shl    eax,0x8
    lea    edx,[ebp-0x2]
    push   ecx
    {load} add eax,ebx
    {load} mov ecx,esi
    push   0x1
    mov    DWORD PTR [ebp-0xc],eax
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_59896e
    movzx  ebx,BYTE PTR [ebp-0x2]
    mov    DWORD PTR [ebp-0x8],ebx
    jmp L_598975
L_59896e:
    mov    DWORD PTR [ebp-0x8],0x0
L_598975:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_598990
    movzx  ebx,BYTE PTR [ebp-0x1]
    jmp L_598992
L_598990:
    {load} xor ebx,ebx
L_598992:
    push   ecx
    shl    ebx,0x8
    lea    edx,[ebp-0x2]
    add    ebx,DWORD PTR [ebp-0x8]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_5989b6
    movzx  eax,BYTE PTR [ebp-0x2]
    mov    DWORD PTR [ebp-0x8],eax
    jmp L_5989bd
L_5989b6:
    mov    DWORD PTR [ebp-0x8],0x0
L_5989bd:
    push   ecx
    push   0x1
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    call buffered_read
    add    esp,0x8
    cmp    eax,0x1
    jne L_5989d8
    movzx  eax,BYTE PTR [ebp-0x1]
    jmp L_5989da
L_5989d8:
    {load} xor eax,eax
L_5989da:
    shl    eax,0x8
    lea    edx,[ebp-0x2]
    add    eax,DWORD PTR [ebp-0x8]
    push   ecx
    {load} add ebx,eax
    {load} mov ecx,esi
    add    ebx,DWORD PTR [ebp-0xc]
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x2]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x4
    lea    edx,[ebp-0x1]
    {load} mov ecx,esi
    push   0x1
    call buffered_read
    add    esp,0x8
    lea    edx,[ebp-0xc]
    {load} mov ecx,esi
    call read_u32
    test   eax,eax
    lea    edx,[ebp-0xc]
    mov    eax,0xffffffff
    {load} mov ecx,esi
    cmovne edi,eax
    call read_u32
    test   eax,eax
    je L_598a50
    or     edi,0xffffffff
    {load} mov eax,edi
    pop    edi
    pop    esi
    pop    ebx
    {load} mov esp,ebp
    pop    ebp
    ret
L_598a50:
    test   edi,edi
    jne L_598a73
    mov    eax,DWORD PTR [ebp-0x10]
    test   eax,eax
    je L_598a67
    movdqu xmm0,XMMWORD PTR [ebp-0x24]
    movdqu XMMWORD PTR [eax],xmm0
    mov    DWORD PTR [eax+0x10],ebx
L_598a67:
    mov    eax,DWORD PTR [ebp+0x8]
    test   eax,eax
    je L_598a73
    mov    ecx,DWORD PTR [ebp-0xc]
    mov    DWORD PTR [eax],ecx
L_598a73:
    {load} mov eax,edi
    pop    edi
    pop    esi
    pop    ebx
    {load} mov esp,ebp
    pop    ebp
    ret
