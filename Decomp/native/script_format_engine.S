.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA 0x4efb10..0x4efecc; external dispatch tables and other dependencies remain outside this evidence.
.global original_script_format_engine
original_script_format_engine:
L_4efb10:
    push ebp
L_4efb11:
    mov.s ebp,esp
L_4efb13:
    sub esp,0x40
L_4efb16:
    mov eax,DWORD PTR ds:0xbaabc0
L_4efb1b:
    xor.s eax,ebp
L_4efb1d:
    mov DWORD PTR [ebp-0x8],eax
L_4efb20:
    push ebx
L_4efb21:
    push esi
L_4efb22:
    mov esi,DWORD PTR [ebp+0x8]
L_4efb25:
    mov.s ebx,edx
L_4efb27:
    push edi
L_4efb28:
    mov edx,0x9998bc
L_4efb2d:
    mov DWORD PTR [ebp-0x3c],0x1
L_4efb34:
    mov.s edi,ecx
L_4efb36:
    call target_4efab0
L_4efb3b:
    push 0x25
L_4efb3d:
    push ebx
L_4efb3e:
    call DWORD PTR 0x92d394
L_4efb44:
    add esp,0x8
L_4efb47:
    mov DWORD PTR [ebp-0x38],eax
L_4efb4a:
    test eax,eax
L_4efb4c:
    je L_4efe85
L_4efb52:
    lea ecx,[esi-0x4]
L_4efb55:
    add esi,0xfffffff8
L_4efb58:
    mov DWORD PTR [ebp-0x24],ecx
L_4efb5b:
    mov DWORD PTR [ebp-0x28],esi
L_4efb5e:
    mov.s edi,edi
L_4efb60:
    mov esi,DWORD PTR [edi+0x8]
L_4efb63:
    sub.s eax,ebx
L_4efb65:
    push eax
L_4efb66:
    mov.s edx,ebx
L_4efb68:
    mov.s ecx,edi
L_4efb6a:
    call target_4f5e40
L_4efb6f:
    mov DWORD PTR [esi],eax
L_4efb71:
    add esp,0x4
L_4efb74:
    mov DWORD PTR [esi+0x4],0x4
L_4efb7b:
    mov eax,DWORD PTR [edi+0x1c]
L_4efb7e:
    sub eax,DWORD PTR [edi+0x8]
L_4efb81:
    cmp eax,0x8
L_4efb84:
    jg L_4efc2d
L_4efb8a:
    mov esi,DWORD PTR [edi+0x2c]
L_4efb8d:
    mov ecx,DWORD PTR [edi+0x20]
L_4efb90:
    mov DWORD PTR [ebp-0x2c],ecx
L_4efb93:
    cmp esi,0x1
L_4efb96:
    jl L_4efbe2
L_4efb98:
    lea ebx,[esi*2+0x6]
L_4efb9f:
    lea eax,[ebx+0x1]
L_4efba2:
    cmp eax,0x1fffffff
L_4efba7:
    ja L_4efbd0
L_4efba9:
    lea eax,[ebx*8+0x0]
L_4efbb0:
    mov.s edx,ecx
L_4efbb2:
    push eax
L_4efbb3:
    lea eax,[esi*8+0x0]
L_4efbba:
    mov.s ecx,edi
L_4efbbc:
    push eax
L_4efbbd:
    call target_4f7d10
L_4efbc2:
    lea ecx,[esi+esi*1]
L_4efbc5:
    mov DWORD PTR [edi+0x20],eax
L_4efbc8:
    add esp,0x8
L_4efbcb:
    lea eax,[eax+ecx*8]
L_4efbce:
    jmp L_4efc1d
L_4efbd0:
    mov.s ecx,edi
L_4efbd2:
    call target_4f7cf0
L_4efbd7:
    lea ecx,[esi+esi*1]
L_4efbda:
    mov DWORD PTR [edi+0x20],eax
L_4efbdd:
    lea eax,[eax+ecx*8]
L_4efbe0:
    jmp L_4efc1d
L_4efbe2:
    lea ebx,[esi+0x7]
L_4efbe5:
    lea eax,[ebx+0x1]
L_4efbe8:
    cmp eax,0x1fffffff
L_4efbed:
    ja L_4efc0d
L_4efbef:
    lea eax,[ebx*8+0x0]
L_4efbf6:
    mov.s edx,ecx
L_4efbf8:
    push eax
L_4efbf9:
    lea eax,[esi*8+0x0]
L_4efc00:
    mov.s ecx,edi
L_4efc02:
    push eax
L_4efc03:
    call target_4f7d10
L_4efc08:
    add esp,0x8
L_4efc0b:
    jmp L_4efc14
L_4efc0d:
    mov.s ecx,edi
L_4efc0f:
    call target_4f7cf0
L_4efc14:
    mov DWORD PTR [edi+0x20],eax
L_4efc17:
    lea eax,[eax+esi*8]
L_4efc1a:
    add eax,0x8
L_4efc1d:
    mov edx,DWORD PTR [ebp-0x2c]
L_4efc20:
    mov.s ecx,edi
L_4efc22:
    mov DWORD PTR [edi+0x2c],ebx
L_4efc25:
    mov DWORD PTR [edi+0x1c],eax
L_4efc28:
    call target_4f4e60
L_4efc2d:
    mov ebx,DWORD PTR [ebp-0x38]
L_4efc30:
    add DWORD PTR [edi+0x8],0x8
L_4efc34:
    mov esi,DWORD PTR [edi+0x8]
L_4efc37:
    mov cl,BYTE PTR [ebx+0x1]
L_4efc3a:
    movsx eax,cl
L_4efc3d:
    add eax,0xffffffdb
L_4efc40:
    cmp eax,0x4e
L_4efc43:
    ja L_4efd76
L_4efc49:
    movzx eax,BYTE PTR [eax+0x4efeec]
L_4efc50:
    jmp DWORD PTR [eax*4+0x4efed0]
L_4efc57:
    mov eax,DWORD PTR [ebp-0x24]
L_4efc5a:
    mov edx,0x9fd6ec
L_4efc5f:
    add DWORD PTR [ebp-0x28],0x4
L_4efc63:
    add eax,0x4
L_4efc66:
    mov DWORD PTR [ebp-0x24],eax
L_4efc69:
    mov.s ecx,edi
L_4efc6b:
    mov eax,DWORD PTR [eax]
L_4efc6d:
    test eax,eax
L_4efc6f:
    cmovne edx,eax
L_4efc72:
    call target_4efab0
L_4efc77:
    jmp L_4efe60
L_4efc7c:
    mov eax,DWORD PTR [ebp-0x24]
L_4efc7f:
    lea edx,[ebp-0x34]
L_4efc82:
    add DWORD PTR [ebp-0x28],0x4
L_4efc86:
    add eax,0x4
L_4efc89:
    mov DWORD PTR [ebp-0x24],eax
L_4efc8c:
    mov.s ecx,edi
L_4efc8e:
    mov BYTE PTR [ebp-0x33],0x0
L_4efc92:
    mov al,BYTE PTR [eax]
L_4efc94:
    mov BYTE PTR [ebp-0x34],al
L_4efc97:
    call target_4efab0
L_4efc9c:
    jmp L_4efe60
L_4efca1:
    mov eax,DWORD PTR [ebp-0x24]
L_4efca4:
    add DWORD PTR [ebp-0x28],0x4
L_4efca8:
    add eax,0x4
L_4efcab:
    mov DWORD PTR [ebp-0x24],eax
L_4efcae:
    movd xmm0,DWORD PTR [eax]
L_4efcb2:
    cvtdq2ps xmm0,xmm0
L_4efcb5:
    mov DWORD PTR [esi+0x4],0x3
L_4efcbc:
    movss DWORD PTR [esi],xmm0
L_4efcc0:
    mov eax,DWORD PTR [edi+0x1c]
L_4efcc3:
    sub eax,DWORD PTR [edi+0x8]
L_4efcc6:
    cmp eax,0x8
L_4efcc9:
    jg L_4efe5c
L_4efccf:
    mov edx,DWORD PTR [edi+0x2c]
L_4efcd2:
    mov.s ecx,edi
L_4efcd4:
    cmp edx,0x1
L_4efcd7:
    jl L_4efce5
L_4efcd9:
    add.s edx,edx
L_4efcdb:
    call target_4f4ef0
L_4efce0:
    jmp L_4efe5c
L_4efce5:
    inc edx
L_4efce6:
    call target_4f4ef0
L_4efceb:
    jmp L_4efe5c
L_4efcf0:
    mov eax,DWORD PTR [ebp-0x28]
L_4efcf3:
    add DWORD PTR [ebp-0x24],0x8
L_4efcf7:
    add eax,0x8
L_4efcfa:
    mov DWORD PTR [ebp-0x28],eax
L_4efcfd:
    movsd xmm0,QWORD PTR [eax]
L_4efd01:
    cvtpd2ps xmm0,xmm0
L_4efd05:
    mov DWORD PTR [esi+0x4],0x3
L_4efd0c:
    movss DWORD PTR [esi],xmm0
L_4efd10:
    mov eax,DWORD PTR [edi+0x1c]
L_4efd13:
    sub eax,DWORD PTR [edi+0x8]
L_4efd16:
    cmp eax,0x8
L_4efd19:
    jg L_4efe5c
L_4efd1f:
    mov edx,DWORD PTR [edi+0x2c]
L_4efd22:
    mov.s ecx,edi
L_4efd24:
    cmp edx,0x1
L_4efd27:
    jl L_4efce5
L_4efd29:
    add.s edx,edx
L_4efd2b:
    call target_4f4ef0
L_4efd30:
    jmp L_4efe5c
L_4efd35:
    mov eax,DWORD PTR [ebp-0x24]
L_4efd38:
    add DWORD PTR [ebp-0x28],0x4
L_4efd3c:
    add eax,0x4
L_4efd3f:
    mov DWORD PTR [ebp-0x24],eax
L_4efd42:
    push DWORD PTR [eax]
L_4efd44:
    lea eax,[ebp-0x20]
L_4efd47:
    push 0x9fd704
L_4efd4c:
    push eax
L_4efd4d:
    call DWORD PTR 0x92d374
L_4efd53:
    add esp,0xc
L_4efd56:
    lea edx,[ebp-0x20]
L_4efd59:
    mov.s ecx,edi
L_4efd5b:
    call target_4efab0
L_4efd60:
    jmp L_4efe60
L_4efd65:
    mov edx,0x9fd708
L_4efd6a:
    mov.s ecx,edi
L_4efd6c:
    call target_4efab0
L_4efd71:
    jmp L_4efe60
L_4efd76:
    mov BYTE PTR [ebp-0x2f],cl
L_4efd79:
    lea ecx,[ebp-0x30]
L_4efd7c:
    mov BYTE PTR [ebp-0x30],0x25
L_4efd80:
    lea edx,[ecx+0x1]
L_4efd83:
    mov BYTE PTR [ebp-0x2e],0x0
L_4efd87:
    mov al,BYTE PTR [ecx]
L_4efd89:
    inc ecx
L_4efd8a:
    test al,al
L_4efd8c:
    jne L_4efd87
L_4efd8e:
    sub.s ecx,edx
L_4efd90:
    lea edx,[ebp-0x30]
L_4efd93:
    push ecx
L_4efd94:
    mov.s ecx,edi
L_4efd96:
    call target_4f5e40
L_4efd9b:
    mov DWORD PTR [esi],eax
L_4efd9d:
    add esp,0x4
L_4efda0:
    mov DWORD PTR [esi+0x4],0x4
L_4efda7:
    mov eax,DWORD PTR [edi+0x1c]
L_4efdaa:
    sub eax,DWORD PTR [edi+0x8]
L_4efdad:
    cmp eax,0x8
L_4efdb0:
    jg L_4efe5c
L_4efdb6:
    mov esi,DWORD PTR [edi+0x2c]
L_4efdb9:
    mov ecx,DWORD PTR [edi+0x20]
L_4efdbc:
    mov DWORD PTR [ebp-0x2c],ecx
L_4efdbf:
    cmp esi,0x1
L_4efdc2:
    jl L_4efe0e
L_4efdc4:
    lea ebx,[esi*2+0x6]
L_4efdcb:
    lea eax,[ebx+0x1]
L_4efdce:
    cmp eax,0x1fffffff
L_4efdd3:
    ja L_4efdfc
L_4efdd5:
    lea eax,[ebx*8+0x0]
L_4efddc:
    mov.s edx,ecx
L_4efdde:
    push eax
L_4efddf:
    lea eax,[esi*8+0x0]
L_4efde6:
    mov.s ecx,edi
L_4efde8:
    push eax
L_4efde9:
    call target_4f7d10
L_4efdee:
    lea ecx,[esi+esi*1]
L_4efdf1:
    mov DWORD PTR [edi+0x20],eax
L_4efdf4:
    add esp,0x8
L_4efdf7:
    lea eax,[eax+ecx*8]
L_4efdfa:
    jmp L_4efe49
L_4efdfc:
    mov.s ecx,edi
L_4efdfe:
    call target_4f7cf0
L_4efe03:
    lea ecx,[esi+esi*1]
L_4efe06:
    mov DWORD PTR [edi+0x20],eax
L_4efe09:
    lea eax,[eax+ecx*8]
L_4efe0c:
    jmp L_4efe49
L_4efe0e:
    lea ebx,[esi+0x7]
L_4efe11:
    lea eax,[ebx+0x1]
L_4efe14:
    cmp eax,0x1fffffff
L_4efe19:
    ja L_4efe39
L_4efe1b:
    lea eax,[ebx*8+0x0]
L_4efe22:
    mov.s edx,ecx
L_4efe24:
    push eax
L_4efe25:
    lea eax,[esi*8+0x0]
L_4efe2c:
    mov.s ecx,edi
L_4efe2e:
    push eax
L_4efe2f:
    call target_4f7d10
L_4efe34:
    add esp,0x8
L_4efe37:
    jmp L_4efe40
L_4efe39:
    mov.s ecx,edi
L_4efe3b:
    call target_4f7cf0
L_4efe40:
    mov DWORD PTR [edi+0x20],eax
L_4efe43:
    lea eax,[eax+esi*8]
L_4efe46:
    add eax,0x8
L_4efe49:
    mov edx,DWORD PTR [ebp-0x2c]
L_4efe4c:
    mov.s ecx,edi
L_4efe4e:
    mov DWORD PTR [edi+0x2c],ebx
L_4efe51:
    mov DWORD PTR [edi+0x1c],eax
L_4efe54:
    call target_4f4e60
L_4efe59:
    mov ebx,DWORD PTR [ebp-0x38]
L_4efe5c:
    add DWORD PTR [edi+0x8],0x8
L_4efe60:
    mov esi,DWORD PTR [ebp-0x3c]
L_4efe63:
    add ebx,0x2
L_4efe66:
    push 0x25
L_4efe68:
    add esi,0x2
L_4efe6b:
    push ebx
L_4efe6c:
    mov DWORD PTR [ebp-0x3c],esi
L_4efe6f:
    call DWORD PTR 0x92d394
L_4efe75:
    add esp,0x8
L_4efe78:
    mov DWORD PTR [ebp-0x38],eax
L_4efe7b:
    test eax,eax
L_4efe7d:
    jne L_4efb60
L_4efe83:
    jmp L_4efe8a
L_4efe85:
    mov esi,0x1
L_4efe8a:
    mov.s edx,ebx
L_4efe8c:
    mov.s ecx,edi
L_4efe8e:
    call target_4efab0
L_4efe93:
    mov eax,DWORD PTR [edi+0x8]
L_4efe96:
    lea edx,[esi+0x1]
L_4efe99:
    sub eax,DWORD PTR [edi+0xc]
L_4efe9c:
    mov.s ecx,edi
L_4efe9e:
    sar eax,0x3
L_4efea1:
    dec eax
L_4efea2:
    push eax
L_4efea3:
    call target_4f2e90
L_4efea8:
    mov ecx,DWORD PTR [ebp-0x8]
L_4efeab:
    neg esi
L_4efead:
    add esp,0x4
L_4efeb0:
    shl esi,0x3
L_4efeb3:
    add DWORD PTR [edi+0x8],esi
L_4efeb6:
    xor.s ecx,ebp
L_4efeb8:
    mov eax,DWORD PTR [edi+0x8]
L_4efebb:
    pop edi
L_4efebc:
    pop esi
L_4efebd:
    mov eax,DWORD PTR [eax-0x8]
L_4efec0:
    add eax,0x10
L_4efec3:
    pop ebx
L_4efec4:
    call target_8f8958
L_4efec9:
    mov.s esp,ebp
L_4efecb:
    pop ebp
L_4efecc:
    ret
.equ target_4efab0,0x4efab0
.equ target_4f2e90,0x4f2e90
.equ target_4f4e60,0x4f4e60
.equ target_4f4ef0,0x4f4ef0
.equ target_4f5e40,0x4f5e40
.equ target_4f7cf0,0x4f7cf0
.equ target_4f7d10,0x4f7d10
.equ target_8f8958,0x8f8958
.section .note.GNU-stack,"",@progbits
