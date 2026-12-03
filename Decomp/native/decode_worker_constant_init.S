# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x58ea20,0x58eaad); next routine begins at 0x58eaad.
# Limits: instruction transcription only; referenced data and the two import
# calls remain external, and no C++ source or behavioral claim is made.
.intel_syntax noprefix
.code32
.text
.global original_decode_worker_constant_init
original_decode_worker_constant_init:
    {load} mov    edx,ecx
    mov    ecx,0x40
    push   esi
    push   edi
    mov    esi,0x9eea10
    lea    edi,[edx+0x4ba4]
    rep movs DWORD PTR es:[edi],DWORD PTR ds:[esi]
    mov    DWORD PTR [edx+0x4ca4],0x1
    mov    DWORD PTR [edx+0x4ca8],0x1
    mov    eax,DWORD PTR [edx+0x4ba4]
    pop    edi
    pop    esi
    cmp    eax,DWORD PTR ds:0x9eea10
    je     .L_58ea78
    mov    DWORD PTR [edx+0x4ba8],0x5ae540
    mov    DWORD PTR [edx+0x4c68],0x5ae660
    mov    DWORD PTR [edx+0x4c28],0x5ae750
.L_58ea78:
    test   BYTE PTR [edx+0x6dac],0x20
    jne    .L_58eaa7
    cmp    DWORD PTR [edx+0x6da8],0x0
    je     .L_58eaa7
    push   0x9ee9f8
    push   0xa03d38
    call   DWORD PTR ds:[0x92d390]
    add    eax,0x40
    push   eax
    call   DWORD PTR ds:[0x92d38c]
    add    esp,0xc
.L_58eaa7:
    mov    eax,0x1
    ret
