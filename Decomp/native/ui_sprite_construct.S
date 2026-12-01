# Mechanically transcribed reference evidence; no semantic or source-recovery claim.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x4431f0,0x443615); calls and original global state remain external.
.intel_syntax noprefix
.code32
.text
.global original_ui_sprite_construct
.equ reserve_slots,0x44bc30
original_ui_sprite_construct:
L_4431f0:
    push ebp
L_4431f1:
    mov.s ebp,esp
L_4431f3:
    push 0xffffffff
L_4431f5:
    push 0x8ff384
L_4431fa:
    mov eax,fs:0x0
L_443200:
    push eax
L_443201:
    push ecx
L_443202:
    push esi
L_443203:
    push edi
L_443204:
    mov eax,DWORD PTR [0xbaabc0]
L_443209:
    xor.s eax,ebp
L_44320b:
    push eax
L_44320c:
    lea eax,[ebp-0xc]
L_44320f:
    mov fs:0x0,eax
L_443215:
    mov.s esi,ecx
L_443217:
    mov DWORD PTR [ebp-0x10],esi
L_44321a:
    mov DWORD PTR [esi+0x4],0x0
L_443221:
    mov eax,DWORD PTR [ebp+0x18]
L_443224:
    mov DWORD PTR [ebp-0x4],0x0
L_44322b:
    mov DWORD PTR [esi+0x8],eax
L_44322e:
    mov eax,DWORD PTR [ebp+0x1c]
L_443231:
    mov DWORD PTR [esi],0x9f9c44
L_443237:
    mov DWORD PTR [esi+0xc],eax
L_44323a:
    mov DWORD PTR [esi+0x10],0x0
L_443241:
    mov DWORD PTR [esi+0x14],0x0
L_443248:
    mov DWORD PTR [esi+0x18],0x0
L_44324f:
    mov DWORD PTR [esi+0x1c],0x0
L_443256:
    movss xmm0,DWORD PTR [ebp+0xc]
L_44325b:
    movss DWORD PTR [esi+0x24],xmm0
L_443260:
    movss xmm1,DWORD PTR [ebp+0x8]
L_443265:
    movss DWORD PTR [esi+0x20],xmm1
L_44326a:
    movss DWORD PTR [esi+0x2c],xmm0
L_44326f:
    movss DWORD PTR [esi+0x28],xmm1
L_443274:
    movss xmm0,DWORD PTR [ebp+0x10]
L_443279:
    movss DWORD PTR [esi+0x30],xmm0
L_44327e:
    movss xmm0,DWORD PTR [ebp+0x14]
L_443283:
    movss DWORD PTR [esi+0x34],xmm0
L_443288:
    mov DWORD PTR [esi+0x38],0x0
L_44328f:
    mov DWORD PTR [esi+0x3c],0x1
L_443296:
    mov DWORD PTR [esi+0x40],0x0
L_44329d:
    mov DWORD PTR [esi+0x44],0x0
L_4432a4:
    mov DWORD PTR [esi+0x48],0x1
L_4432ab:
    mov DWORD PTR [esi+0x4c],0xffffffff
L_4432b2:
    mov DWORD PTR [esi+0x50],0x0
L_4432b9:
    mov DWORD PTR [esi+0x54],0x3f800000
L_4432c0:
    mov DWORD PTR [esi+0x58],0x3f800000
L_4432c7:
    mov DWORD PTR [esi+0x5c],0x3f800000
L_4432ce:
    mov DWORD PTR [esi+0x60],0x3f800000
L_4432d5:
    mov DWORD PTR [esi+0x64],0x3f800000
L_4432dc:
    mov DWORD PTR [esi+0x68],0x3f800000
L_4432e3:
    mov DWORD PTR [esi+0x6c],0x3f800000
L_4432ea:
    mov DWORD PTR [esi+0x70],0x3f800000
L_4432f1:
    mov DWORD PTR [esi+0x74],0x3f800000
L_4432f8:
    mov DWORD PTR [esi+0x78],0x3f800000
L_4432ff:
    mov DWORD PTR [esi+0x7c],0x3f800000
L_443306:
    mov DWORD PTR [esi+0x80],0x3f800000
L_443310:
    mov DWORD PTR [esi+0x84],0x3f800000
L_44331a:
    mov DWORD PTR [esi+0x88],0x3f800000
L_443324:
    mov DWORD PTR [esi+0x8c],0x3f800000
L_44332e:
    mov DWORD PTR [esi+0x90],0x3f800000
L_443338:
    mov DWORD PTR [esi+0x94],0x0
L_443342:
    mov DWORD PTR [esi+0x98],0x0
L_44334c:
    mov DWORD PTR [esi+0xac],0x3f800000
L_443356:
    mov DWORD PTR [esi+0xb0],0x3f800000
L_443360:
    mov DWORD PTR [esi+0xb4],0x3f800000
L_44336a:
    mov DWORD PTR [esi+0xb8],0x3f800000
L_443374:
    mov DWORD PTR [esi+0xbc],0x0
L_44337e:
    mov DWORD PTR [esi+0xc0],0x0
L_443388:
    mov DWORD PTR [esi+0xc4],0x3f800000
L_443392:
    mov DWORD PTR [esi+0xc8],0x3f800000
L_44339c:
    mov DWORD PTR [esi+0xcc],0x0
L_4433a6:
    mov BYTE PTR [esi+0xd0],0x0
L_4433ad:
    mov DWORD PTR [esi+0xd4],0x0
L_4433b7:
    mov DWORD PTR [esi+0xd8],0x0
L_4433c1:
    mov DWORD PTR [esi+0xdc],0x0
L_4433cb:
    mov DWORD PTR [esi+0xe0],0x0
L_4433d5:
    mov DWORD PTR [esi+0xe4],0x3f800000
L_4433df:
    mov DWORD PTR [esi+0xe8],0x3f800000
L_4433e9:
    mov DWORD PTR [esi+0xec],0x0
L_4433f3:
    mov DWORD PTR [esi+0xf0],0x0
L_4433fd:
    mov DWORD PTR [esi+0xf4],0x0
L_443407:
    mov DWORD PTR [esi+0xf8],0x0
L_443411:
    mov DWORD PTR [esi+0xfc],0x0
L_44341b:
    mov DWORD PTR [esi+0x100],0x0
L_443425:
    mov DWORD PTR [esi+0x104],0x0
L_44342f:
    mov DWORD PTR [esi+0x108],0x0
L_443439:
    mov DWORD PTR [esi+0x10c],0x0
L_443443:
    mov BYTE PTR [esi+0x110],0x0
L_44344a:
    mov DWORD PTR [esi+0x114],0x0
L_443454:
    mov DWORD PTR [esi+0x118],0x0
L_44345e:
    mov DWORD PTR [esi+0x11c],0x0
L_443468:
    mov DWORD PTR [esi+0x120],0x0
L_443472:
    mov DWORD PTR [esi+0x124],0x0
L_44347c:
    mov DWORD PTR [esi+0x128],0x0
L_443486:
    mov DWORD PTR [esi+0x12c],0x0
L_443490:
    mov DWORD PTR [esi+0x130],0x0
L_44349a:
    mov DWORD PTR [esi+0x134],0xffffffff
L_4434a4:
    mov DWORD PTR [esi+0x138],0xffffffff
L_4434ae:
    mov DWORD PTR [esi+0x13c],0xffffffff
L_4434b8:
    mov DWORD PTR [esi+0x140],0x0
L_4434c2:
    mov DWORD PTR [esi+0x144],0x0
L_4434cc:
    mov DWORD PTR [esi+0x148],0x0
L_4434d6:
    mov DWORD PTR [esi+0x14c],0x0
L_4434e0:
    mov DWORD PTR [esi+0x150],0x0
L_4434ea:
    mov DWORD PTR [esi+0x154],0x0
L_4434f4:
    mov al,BYTE PTR [esi+0x175]
L_4434fa:
    and al,0x82
L_4434fc:
    mov DWORD PTR [esi+0x158],0xbf800000
L_443506:
    mov DWORD PTR [esi+0x15c],0xbf800000
L_443510:
    or al,0x2
L_443512:
    mov DWORD PTR [esi+0x160],0x0
L_44351c:
    mov DWORD PTR [esi+0x164],0x0
L_443526:
    mov DWORD PTR [esi+0x168],0xffffffff
L_443530:
    mov DWORD PTR [esi+0x16c],0x0
L_44353a:
    mov DWORD PTR [esi+0x170],0x0
L_443544:
    mov BYTE PTR [esi+0x174],0x4f
L_44354b:
    mov BYTE PTR [esi+0x175],al
L_443551:
    mov DWORD PTR [esi+0x178],0x0
L_44355b:
    mov DWORD PTR [esi+0x17c],0x0
L_443565:
    mov DWORD PTR [esi+0x180],0x0
L_44356f:
    lea edi,[esi+0x184]
L_443575:
    mov DWORD PTR [edi],0x0
L_44357b:
    mov DWORD PTR [edi+0x4],0x0
L_443582:
    mov DWORD PTR [edi+0x8],0x0
L_443589:
    mov BYTE PTR [ebp-0x4],0x7
L_44358d:
    mov eax,0x66666667
L_443592:
    mov DWORD PTR [esi+0x190],0x0
L_44359c:
    mov DWORD PTR [esi+0x9c],0xffffffff
L_4435a6:
    mov DWORD PTR [esi+0xa0],0xffffffff
L_4435b0:
    mov DWORD PTR [esi+0xa4],0xffffffff
L_4435ba:
    mov DWORD PTR [esi+0xa8],0xffffffff
L_4435c4:
    mov ecx,DWORD PTR [edi+0x8]
L_4435c7:
    sub ecx,DWORD PTR [edi]
L_4435c9:
    imul ecx
L_4435cb:
    sar edx,0x3
L_4435ce:
    mov.s eax,edx
L_4435d0:
    shr eax,0x1f
L_4435d3:
    add.s eax,edx
L_4435d5:
    cmp eax,0x8
L_4435d8:
    jae L_4435e3
L_4435da:
    push 0x8
L_4435dc:
    mov.s ecx,edi
L_4435de:
    call reserve_slots
L_4435e3:
    and BYTE PTR [esi+0x174],0xbf
L_4435ea:
    mov eax,DWORD PTR [0xbbd004]
L_4435ef:
    mov DWORD PTR [esi+0xec],eax
L_4435f5:
    mov eax,DWORD PTR [0xbbd008]
L_4435fa:
    mov DWORD PTR [esi+0xf0],eax
L_443600:
    mov.s eax,esi
L_443602:
    mov ecx,DWORD PTR [ebp-0xc]
L_443605:
    mov DWORD PTR fs:0x0,ecx
L_44360c:
    pop ecx
L_44360d:
    pop edi
L_44360e:
    pop esi
L_44360f:
    mov.s esp,ebp
L_443611:
    pop ebp
L_443612:
    ret 0x18
.section .note.GNU-stack,"",@progbits
