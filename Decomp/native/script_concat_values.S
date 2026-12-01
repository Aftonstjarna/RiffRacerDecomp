# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4f2e90,0x4f319a); external calls and global data remain dependencies.
.intel_syntax noprefix
.code32
.text
.global original_script_concat_values
.equ target_4868c0,0x4868c0
.equ target_486ab0,0x486ab0
.equ target_4f25c0,0x4f25c0
.equ target_4f2700,0x4f2700
.equ target_4f5d00,0x4f5d00
.equ target_4f5e40,0x4f5e40
.equ target_4f7d10,0x4f7d10
.equ target_8f8958,0x8f8958
.equ target_8f8d66,0x8f8d66
original_script_concat_values:
L_4f2e90:
    push ebp
L_4f2e91:
    mov.s ebp,esp
L_4f2e93:
    and esp,0xffffffc0
L_4f2e96:
    sub esp,0x74
L_4f2e99:
    mov eax,[0xbaabc0]
L_4f2e9e:
    xor.s eax,esp
L_4f2ea0:
    mov DWORD PTR [esp+0x70],eax
L_4f2ea4:
    push ebx
L_4f2ea5:
    mov.s ebx,ecx
L_4f2ea7:
    mov DWORD PTR [esp+0x38],edx
L_4f2eab:
    mov ecx,DWORD PTR [ebp+0x8]
L_4f2eae:
    push esi
L_4f2eaf:
    push edi
L_4f2eb0:
    mov DWORD PTR [esp+0x44],ebx
L_4f2eb4:
    mov DWORD PTR [esp+0x48],ecx
L_4f2eb8:
    jmp L_4f2ec0
L_4f2eba:
    {disp32} lea ebx,[ebx+0x0]
L_4f2ec0:
    mov esi,DWORD PTR [ebx+0xc]
L_4f2ec3:
    mov edi,0x2
L_4f2ec8:
    add esi,0x8
L_4f2ecb:
    mov eax,DWORD PTR [esi+ecx*8-0xc]
L_4f2ecf:
    lea esi,[esi+ecx*8]
L_4f2ed2:
    mov DWORD PTR [esp+0x4c],esi
L_4f2ed6:
    cmp eax,0x4
L_4f2ed9:
    je L_4f2ee4
L_4f2edb:
    cmp eax,0x3
L_4f2ede:
    jne L_4f2f75
L_4f2ee4:
    cmp DWORD PTR [esi-0x4],0x4
L_4f2ee8:
    je L_4f2f4a
L_4f2eea:
    cmp DWORD PTR [esi-0x4],0x3
L_4f2eee:
    jne L_4f2f75
L_4f2ef4:
    movss xmm0,DWORD PTR [esi-0x8]
L_4f2ef9:
    lea eax,[esp+0x5c]
L_4f2efd:
    cvtps2pd xmm0,xmm0
L_4f2f00:
    sub esp,0x8
L_4f2f03:
    movsd QWORD PTR [esp],xmm0
L_4f2f08:
    push 0x9fd764
L_4f2f0d:
    push eax
L_4f2f0e:
    call DWORD PTR [0x92d374]
L_4f2f14:
    lea ecx,[esp+0x6c]
L_4f2f18:
    add esp,0x10
L_4f2f1b:
    lea edx,[ecx+0x1]
L_4f2f1e:
    mov.s edi,edi
L_4f2f20:
    mov al,BYTE PTR [ecx]
L_4f2f22:
    inc ecx
L_4f2f23:
    test al,al
L_4f2f25:
    jne L_4f2f20
L_4f2f27:
    sub.s ecx,edx
L_4f2f29:
    lea edx,[esp+0x5c]
L_4f2f2d:
    push ecx
L_4f2f2e:
    mov.s ecx,ebx
L_4f2f30:
    call target_4f5e40
L_4f2f35:
    mov edx,DWORD PTR [esp+0x44]
L_4f2f39:
    add esp,0x4
L_4f2f3c:
    mov ecx,DWORD PTR [esp+0x48]
L_4f2f40:
    mov DWORD PTR [esi-0x8],eax
L_4f2f43:
    mov DWORD PTR [esi-0x4],0x4
L_4f2f4a:
    mov eax,DWORD PTR [esi-0x8]
L_4f2f4d:
    mov ebx,DWORD PTR [eax+0xc]
L_4f2f50:
    test ebx,ebx
L_4f2f52:
    jne L_4f2fe7
L_4f2f58:
    cmp DWORD PTR [esi-0xc],0x4
L_4f2f5c:
    mov ebx,DWORD PTR [esp+0x44]
L_4f2f60:
    je L_4f3165
L_4f2f66:
    lea edx,[esi-0x10]
L_4f2f69:
    mov.s ecx,ebx
L_4f2f6b:
    call target_4f25c0
L_4f2f70:
    jmp L_4f315d
L_4f2f75:
    add esi,0xfffffff0
L_4f2f78:
    mov.s ecx,ebx
L_4f2f7a:
    push 0xf
L_4f2f7c:
    mov.s edx,esi
L_4f2f7e:
    call target_4f5d00
L_4f2f83:
    add esp,0x4
L_4f2f86:
    cmp DWORD PTR [eax+0x4],0x0
L_4f2f8a:
    jne L_4f2fa5
L_4f2f8c:
    mov edx,DWORD PTR [esp+0x4c]
L_4f2f90:
    mov.s ecx,ebx
L_4f2f92:
    push 0xf
L_4f2f94:
    lea edx,[edx-0x8]
L_4f2f97:
    call target_4f5d00
L_4f2f9c:
    add esp,0x4
L_4f2f9f:
    cmp DWORD PTR [eax+0x4],0x0
L_4f2fa3:
    je L_4f2fc0
L_4f2fa5:
    mov ecx,DWORD PTR [esp+0x4c]
L_4f2fa9:
    mov.s edx,esi
L_4f2fab:
    add ecx,0xfffffff8
L_4f2fae:
    push ecx
L_4f2faf:
    push esi
L_4f2fb0:
    push eax
L_4f2fb1:
    mov.s ecx,ebx
L_4f2fb3:
    call target_4f2700
L_4f2fb8:
    add esp,0xc
L_4f2fbb:
    jmp L_4f315d
L_4f2fc0:
    mov eax,DWORD PTR [esi+0x4]
L_4f2fc3:
    cmp eax,0x4
L_4f2fc6:
    je L_4f2fcd
L_4f2fc8:
    cmp eax,0x3
L_4f2fcb:
    jne L_4f2fd4
L_4f2fcd:
    mov esi,DWORD PTR [esp+0x4c]
L_4f2fd1:
    add esi,0xfffffff8
L_4f2fd4:
    push 0x9fb67c
L_4f2fd9:
    mov.s edx,esi
L_4f2fdb:
    mov.s ecx,ebx
L_4f2fdd:
    call target_4868c0
L_4f2fe2:
    jmp L_4f315a
L_4f2fe7:
    mov edi,0x1
L_4f2fec:
    mov DWORD PTR [esp+0x50],edi
L_4f2ff0:
    cmp.s edx,edi
L_4f2ff2:
    jle L_4f30a2
L_4f2ff8:
    add esi,0xfffffff0
L_4f2ffb:
    jmp L_4f3000
L_4f2ffd:
    {disp8} lea ecx,[ecx+0x0]
L_4f3000:
    mov eax,DWORD PTR [esi+0x4]
L_4f3003:
    cmp eax,0x4
L_4f3006:
    je L_4f3067
L_4f3008:
    cmp eax,0x3
L_4f300b:
    jne L_4f30a2
L_4f3011:
    movss xmm0,DWORD PTR [esi]
L_4f3015:
    lea eax,[esp+0x5c]
L_4f3019:
    cvtps2pd xmm0,xmm0
L_4f301c:
    sub esp,0x8
L_4f301f:
    movsd QWORD PTR [esp],xmm0
L_4f3024:
    push 0x9fd764
L_4f3029:
    push eax
L_4f302a:
    call DWORD PTR [0x92d374]
L_4f3030:
    lea ecx,[esp+0x6c]
L_4f3034:
    add esp,0x10
L_4f3037:
    lea edx,[ecx+0x1]
L_4f303a:
    {disp32} lea ebx,[ebx+0x0]
L_4f3040:
    mov al,BYTE PTR [ecx]
L_4f3042:
    inc ecx
L_4f3043:
    test al,al
L_4f3045:
    jne L_4f3040
L_4f3047:
    sub.s ecx,edx
L_4f3049:
    lea edx,[esp+0x5c]
L_4f304d:
    push ecx
L_4f304e:
    mov ecx,DWORD PTR [esp+0x48]
L_4f3052:
    call target_4f5e40
L_4f3057:
    mov edx,DWORD PTR [esp+0x44]
L_4f305b:
    add esp,0x4
L_4f305e:
    mov DWORD PTR [esi],eax
L_4f3060:
    mov DWORD PTR [esi+0x4],0x4
L_4f3067:
    mov eax,DWORD PTR [esi]
L_4f3069:
    mov edi,DWORD PTR [eax+0xc]
L_4f306c:
    mov eax,0xfffffffd
L_4f3071:
    sub.s eax,ebx
L_4f3073:
    cmp.s edi,eax
L_4f3075:
    jb L_4f308c
L_4f3077:
    push 0x9fd800
L_4f307c:
    push DWORD PTR [esp+0x48]
L_4f3080:
    call target_486ab0
L_4f3085:
    mov edx,DWORD PTR [esp+0x48]
L_4f3089:
    add esp,0x8
L_4f308c:
    add.s ebx,edi
L_4f308e:
    sub esi,0x8
L_4f3091:
    mov edi,DWORD PTR [esp+0x50]
L_4f3095:
    inc edi
L_4f3096:
    mov DWORD PTR [esp+0x50],edi
L_4f309a:
    cmp.s edi,edx
L_4f309c:
    jl L_4f3000
L_4f30a2:
    mov ecx,DWORD PTR [esp+0x44]
L_4f30a6:
    mov esi,DWORD PTR [ecx+0x10]
L_4f30a9:
    mov edx,DWORD PTR [esi+0x3c]
L_4f30ac:
    cmp.s ebx,edx
L_4f30ae:
    jbe L_4f30e8
L_4f30b0:
    cmp ebx,0x20
L_4f30b3:
    mov eax,0x20
L_4f30b8:
    cmovb ebx,eax
L_4f30bb:
    lea eax,[ebx+0x1]
L_4f30be:
    cmp eax,0xfffffffd
L_4f30c1:
    ja L_4f30d2
L_4f30c3:
    push ebx
L_4f30c4:
    push edx
L_4f30c5:
    mov edx,DWORD PTR [esi+0x34]
L_4f30c8:
    call target_4f7d10
L_4f30cd:
    add esp,0x8
L_4f30d0:
    jmp L_4f30e2
L_4f30d2:
    push 0x9fdb34
L_4f30d7:
    push ecx
L_4f30d8:
    call target_486ab0
L_4f30dd:
    add esp,0x8
L_4f30e0:
    xor.s eax,eax
L_4f30e2:
    mov DWORD PTR [esi+0x34],eax
L_4f30e5:
    mov DWORD PTR [esi+0x3c],ebx
L_4f30e8:
    mov ecx,DWORD PTR [esi+0x34]
L_4f30eb:
    xor.s ebx,ebx
L_4f30ed:
    mov DWORD PTR [esp+0x58],ecx
L_4f30f1:
    mov DWORD PTR [esp+0x54],edi
L_4f30f5:
    test edi,edi
L_4f30f7:
    jle L_4f3136
L_4f30f9:
    {disp32} lea eax,[edi*8+0x0]
L_4f3100:
    mov edi,DWORD PTR [esp+0x4c]
L_4f3104:
    sub.s edi,eax
L_4f3106:
    mov eax,DWORD PTR [edi]
L_4f3108:
    mov esi,DWORD PTR [eax+0xc]
L_4f310b:
    add eax,0x10
L_4f310e:
    push esi
L_4f310f:
    push eax
L_4f3110:
    lea eax,[ecx+ebx*1]
L_4f3113:
    push eax
L_4f3114:
    call target_8f8d66
L_4f3119:
    mov eax,DWORD PTR [esp+0x60]
L_4f311d:
    lea edi,[edi+0x8]
L_4f3120:
    mov ecx,DWORD PTR [esp+0x64]
L_4f3124:
    dec eax
L_4f3125:
    add esp,0xc
L_4f3128:
    mov DWORD PTR [esp+0x54],eax
L_4f312c:
    add.s ebx,esi
L_4f312e:
    test eax,eax
L_4f3130:
    jg L_4f3106
L_4f3132:
    mov edi,DWORD PTR [esp+0x50]
L_4f3136:
    mov esi,DWORD PTR [esp+0x4c]
L_4f313a:
    {disp32} lea eax,[edi*8+0x0]
L_4f3141:
    push ebx
L_4f3142:
    mov ebx,DWORD PTR [esp+0x48]
L_4f3146:
    mov.s edx,ecx
L_4f3148:
    mov.s ecx,ebx
L_4f314a:
    sub.s esi,eax
L_4f314c:
    call target_4f5e40
L_4f3151:
    mov DWORD PTR [esi],eax
L_4f3153:
    mov DWORD PTR [esi+0x4],0x4
L_4f315a:
    add esp,0x4
L_4f315d:
    mov ecx,DWORD PTR [esp+0x48]
L_4f3161:
    mov edx,DWORD PTR [esp+0x40]
L_4f3165:
    mov eax,0x1
L_4f316a:
    sub.s eax,edi
L_4f316c:
    add.s edx,eax
L_4f316e:
    mov eax,0x1
L_4f3173:
    sub.s eax,edi
L_4f3175:
    mov DWORD PTR [esp+0x40],edx
L_4f3179:
    add.s ecx,eax
L_4f317b:
    mov DWORD PTR [esp+0x48],ecx
L_4f317f:
    cmp edx,0x1
L_4f3182:
    jg L_4f2ec0
L_4f3188:
    mov ecx,DWORD PTR [esp+0x7c]
L_4f318c:
    pop edi
L_4f318d:
    pop esi
L_4f318e:
    pop ebx
L_4f318f:
    xor.s ecx,esp
L_4f3191:
    call target_8f8958
L_4f3196:
    mov.s esp,ebp
L_4f3198:
    pop ebp
L_4f3199:
    ret 
.section .note.GNU-stack,"",@progbits
