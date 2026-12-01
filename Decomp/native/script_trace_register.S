.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA 0x4861e0..0x4865e8; external dispatch tables and other dependencies remain outside this evidence.
.global original_script_trace_register
original_script_trace_register:
L_4861e0:
    push ebp
L_4861e1:
    mov.s ebp,esp
L_4861e3:
    sub esp,0x28
L_4861e6:
    push esi
L_4861e7:
    push edi
L_4861e8:
    mov.s edi,ecx
L_4861ea:
    mov.s esi,edx
L_4861ec:
    mov DWORD PTR [ebp-0x1c],esi
L_4861ef:
    mov DWORD PTR [ebp-0x8],edi
L_4861f2:
    cmp BYTE PTR [edi+0x4b],0xfa
L_4861f6:
    mov eax,DWORD PTR [edi+0x2c]
L_4861f9:
    lea edx,[eax-0x1]
L_4861fc:
    mov DWORD PTR [ebp-0xc],edx
L_4861ff:
    ja L_4865e1
L_486205:
    movzx ecx,BYTE PTR [edi+0x48]
L_486209:
    mov DWORD PTR [ebp-0x28],ecx
L_48620c:
    cmp DWORD PTR [edi+0x24],ecx
L_48620f:
    jg L_4865e1
L_486215:
    mov ecx,DWORD PTR [edi+0x30]
L_486218:
    cmp.s ecx,eax
L_48621a:
    je L_486224
L_48621c:
    test ecx,ecx
L_48621e:
    jne L_4865e1
L_486224:
    mov ecx,DWORD PTR [edi+0xc]
L_486227:
    mov DWORD PTR [ebp-0x18],ecx
L_48622a:
    mov eax,DWORD PTR [ecx+eax*4-0x4]
L_48622e:
    and eax,0x3f
L_486231:
    cmp al,0x1e
L_486233:
    jne L_4865e1
L_486239:
    push ebx
L_48623a:
    xor.s ebx,ebx
L_48623c:
    test esi,esi
L_48623e:
    jle L_4865d7
L_486244:
    mov ecx,DWORD PTR [ecx+ebx*4]
L_486247:
    xor.s esi,esi
L_486249:
    mov.s edx,ecx
L_48624b:
    mov DWORD PTR [ebp-0x10],esi
L_48624e:
    mov.s eax,ecx
L_486250:
    shr edx,0x6
L_486253:
    and eax,0x3f
L_486256:
    and edx,0xff
L_48625c:
    mov DWORD PTR [ebp-0x24],eax
L_48625f:
    mov DWORD PTR [ebp-0x20],edx
L_486262:
    cmp eax,0x26
L_486265:
    jge L_48631e
L_48626b:
    movzx edi,BYTE PTR [edi+0x4b]
L_48626f:
    mov DWORD PTR [ebp-0x14],edi
L_486272:
    cmp.s edx,edi
L_486274:
    jge L_48631e
L_48627a:
    mov al,BYTE PTR [eax+0x99a780]
L_486280:
    movzx edi,al
L_486283:
    mov BYTE PTR [ebp-0x1],al
L_486286:
    mov.s eax,edi
L_486288:
    and eax,0x3
L_48628b:
    sub.s eax,esi
L_48628d:
    je L_48633f
L_486293:
    dec eax
L_486294:
    je L_486327
L_48629a:
    dec eax
L_48629b:
    jne L_486391
L_4862a1:
    mov al,BYTE PTR [ebp-0x1]
L_4862a4:
    mov.s esi,ecx
L_4862a6:
    shr esi,0xe
L_4862a9:
    and al,0x30
L_4862ab:
    sub esi,0x1ffff
L_4862b1:
    cmp al,0x20
L_4862b3:
    jne L_4862e0
L_4862b5:
    lea eax,[ebx+0x1]
L_4862b8:
    add.s eax,esi
L_4862ba:
    js L_48631e
L_4862bc:
    mov ecx,DWORD PTR [ebp-0x8]
L_4862bf:
    cmp eax,DWORD PTR [ecx+0x2c]
L_4862c2:
    jge L_48631e
L_4862c4:
    test eax,eax
L_4862c6:
    jle L_4862e3
L_4862c8:
    mov ecx,DWORD PTR [ebp-0x18]
L_4862cb:
    mov ecx,DWORD PTR [ecx+eax*4-0x4]
L_4862cf:
    mov.s eax,ecx
L_4862d1:
    and eax,0x3f
L_4862d4:
    cmp al,0x22
L_4862d6:
    jne L_4862e0
L_4862d8:
    test ecx,0x7fc000
L_4862de:
    je L_48631e
L_4862e0:
    mov ecx,DWORD PTR [ebp-0x8]
L_4862e3:
    mov edi,DWORD PTR [ebp-0x10]
L_4862e6:
    mov al,BYTE PTR [ebp-0x1]
L_4862e9:
    test al,0x40
L_4862eb:
    je L_4862fc
L_4862ed:
    mov ecx,DWORD PTR [ebp-0xc]
L_4862f0:
    cmp edx,DWORD PTR [ebp+0x8]
L_4862f3:
    cmove ecx,ebx
L_4862f6:
    mov DWORD PTR [ebp-0xc],ecx
L_4862f9:
    mov ecx,DWORD PTR [ebp-0x8]
L_4862fc:
    test al,al
L_4862fe:
    jns 0x48639b
L_486304:
    lea eax,[ebx+0x2]
L_486307:
    cmp eax,DWORD PTR [ecx+0x2c]
L_48630a:
    jge L_48631e
L_48630c:
    mov ecx,DWORD PTR [ebp-0x18]
L_48630f:
    mov eax,DWORD PTR [ecx+ebx*4+0x4]
L_486313:
    and eax,0x3f
L_486316:
    cmp al,0x16
L_486318:
    je L_48639e
L_48631e:
    pop ebx
L_48631f:
    pop edi
L_486320:
    xor.s eax,eax
L_486322:
    pop esi
L_486323:
    mov.s esp,ebp
L_486325:
    pop ebp
L_486326:
    ret
L_486327:
    mov al,BYTE PTR [ebp-0x1]
L_48632a:
    mov.s esi,ecx
L_48632c:
    mov ecx,DWORD PTR [ebp-0x8]
L_48632f:
    and al,0x30
L_486331:
    shr esi,0xe
L_486334:
    cmp al,0x30
L_486336:
    jne L_4862e3
L_486338:
    cmp esi,DWORD PTR [ecx+0x28]
L_48633b:
    jge L_48631e
L_48633d:
    jmp L_4862e3
L_48633f:
    mov.s eax,ecx
L_486341:
    mov.s esi,ecx
L_486343:
    mov ecx,DWORD PTR [ebp-0x8]
L_486346:
    shr eax,0xe
L_486349:
    and eax,0x1ff
L_48634e:
    shr esi,0x17
L_486351:
    mov DWORD PTR [ebp-0x10],eax
L_486354:
    mov.s edx,esi
L_486356:
    mov.s eax,edi
L_486358:
    shr eax,0x4
L_48635b:
    and eax,0x3
L_48635e:
    push eax
L_48635f:
    call target_486180
L_486364:
    add esp,0x4
L_486367:
    test eax,eax
L_486369:
    je L_48631e
L_48636b:
    mov ecx,DWORD PTR [ebp-0x8]
L_48636e:
    shr edi,0x2
L_486371:
    and edi,0x3
L_486374:
    push edi
L_486375:
    mov edi,DWORD PTR [ebp-0x10]
L_486378:
    mov.s edx,edi
L_48637a:
    call target_486180
L_48637f:
    add esp,0x4
L_486382:
    test eax,eax
L_486384:
    je L_48631e
L_486386:
    mov edx,DWORD PTR [ebp-0x20]
L_486389:
    mov ecx,DWORD PTR [ebp-0x8]
L_48638c:
    jmp L_4862e6
L_486391:
    mov ecx,DWORD PTR [ebp-0x8]
L_486394:
    mov.s edi,esi
L_486396:
    jmp L_4862e6
L_48639b:
    mov ecx,DWORD PTR [ebp-0x18]
L_48639e:
    mov eax,DWORD PTR [ebp-0x24]
L_4863a1:
    add eax,0xfffffffe
L_4863a4:
    cmp eax,0x23
L_4863a7:
    ja L_4863ea
L_4863a9:
    movzx eax,BYTE PTR [eax+0x486628]
L_4863b0:
    jmp DWORD PTR [eax*4+0x4865ec]
L_4863b7:
    test edi,edi
L_4863b9:
    mov edi,DWORD PTR [ebp-0x8]
L_4863bc:
    je L_4863ed
L_4863be:
    lea eax,[ebx+0x2]
L_4863c1:
    cmp eax,DWORD PTR [edi+0x2c]
L_4863c4:
    jge L_48631e
L_4863ca:
    jmp L_4863ed
L_4863cc:
    mov eax,DWORD PTR [ebp+0x8]
L_4863cf:
    cmp.s edx,eax
L_4863d1:
    jg L_4863ea
L_4863d3:
    mov edi,DWORD PTR [ebp-0x8]
L_4863d6:
    cmp.s eax,esi
L_4863d8:
    jg L_4863ed
L_4863da:
    mov.s edx,ebx
L_4863dc:
    mov DWORD PTR [ebp-0xc],edx
L_4863df:
    jmp L_4863f0
L_4863e1:
    cmp esi,DWORD PTR [ebp-0x28]
L_4863e4:
    jge L_48631e
L_4863ea:
    mov edi,DWORD PTR [ebp-0x8]
L_4863ed:
    mov edx,DWORD PTR [ebp-0xc]
L_4863f0:
    inc ebx
L_4863f1:
    cmp ebx,DWORD PTR [ebp-0x1c]
L_4863f4:
    jge L_4865d4
L_4863fa:
    mov ecx,DWORD PTR [edi+0xc]
L_4863fd:
    jmp L_486244
L_486402:
    mov edi,DWORD PTR [ebp-0x8]
L_486405:
    mov eax,DWORD PTR [edi+0x8]
L_486408:
    cmp DWORD PTR [eax+esi*8+0x4],0x4
L_48640d:
    jne L_48631e
L_486413:
    jmp L_4863ed
L_486415:
    inc edx
L_486416:
    cmp edx,DWORD PTR [ebp-0x14]
L_486419:
    jge L_48631e
L_48641f:
    mov edi,DWORD PTR [ebp-0x8]
L_486422:
    cmp DWORD PTR [ebp+0x8],edx
L_486425:
    jne L_4863ed
L_486427:
    mov.s edx,ebx
L_486429:
    mov DWORD PTR [ebp-0xc],edx
L_48642c:
    jmp L_4863f0
L_48642e:
    cmp.s esi,edi
L_486430:
    jmp L_4863e4
L_486432:
    cmp edi,0x1
L_486435:
    jl L_48631e
L_48643b:
    lea eax,[edx+0x2]
L_48643e:
    add.s eax,edi
L_486440:
    cmp eax,DWORD PTR [ebp-0x14]
L_486443:
    jge L_48631e
L_486449:
    mov edi,DWORD PTR [ebp-0x8]
L_48644c:
    lea eax,[edx+0x2]
L_48644f:
    cmp DWORD PTR [ebp+0x8],eax
L_486452:
    jl L_4863ed
L_486454:
    mov.s edx,ebx
L_486456:
    mov DWORD PTR [ebp-0xc],edx
L_486459:
    jmp L_4863f0
L_48645b:
    lea eax,[edx+0x3]
L_48645e:
    cmp eax,DWORD PTR [ebp-0x14]
L_486461:
    jge L_48631e
L_486467:
    cmp DWORD PTR [ebp+0x8],0xff
L_48646e:
    lea ecx,[esi+ebx*1]
L_486471:
    lea eax,[ecx+0x1]
L_486474:
    je L_4863ea
L_48647a:
    cmp.s ebx,eax
L_48647c:
    jge L_4863ea
L_486482:
    mov edi,DWORD PTR [ebp-0x8]
L_486485:
    mov edx,DWORD PTR [ebp-0xc]
L_486488:
    cmp eax,DWORD PTR [ebp-0x1c]
L_48648b:
    jg L_4863f0
L_486491:
    mov.s ebx,ecx
L_486493:
    jmp L_4863f0
L_486498:
    mov ecx,DWORD PTR [ebp-0x14]
L_48649b:
    test esi,esi
L_48649d:
    je L_4864ac
L_48649f:
    lea eax,[edx-0x1]
L_4864a2:
    add.s eax,esi
L_4864a4:
    cmp.s eax,ecx
L_4864a6:
    jge L_48631e
L_4864ac:
    dec edi
L_4864ad:
    cmp edi,0xffffffff
L_4864b0:
    jne L_4864c8
L_4864b2:
    mov ecx,DWORD PTR [ebp-0x18]
L_4864b5:
    mov ecx,DWORD PTR [ecx+ebx*4+0x4]
L_4864b9:
    call target_486150
L_4864be:
    test eax,eax
L_4864c0:
    je L_48631e
L_4864c6:
    jmp L_4864d9
L_4864c8:
    test edi,edi
L_4864ca:
    je L_4864d9
L_4864cc:
    lea eax,[edx-0x1]
L_4864cf:
    add.s eax,edi
L_4864d1:
    cmp.s eax,ecx
L_4864d3:
    jge L_48631e
L_4864d9:
    mov edi,DWORD PTR [ebp-0x8]
L_4864dc:
    cmp DWORD PTR [ebp+0x8],edx
L_4864df:
    jl L_4863ed
L_4864e5:
    mov.s edx,ebx
L_4864e7:
    mov DWORD PTR [ebp-0xc],edx
L_4864ea:
    jmp L_4863f0
L_4864ef:
    dec esi
L_4864f0:
    test esi,esi
L_4864f2:
    jle L_4863ea
L_4864f8:
    lea eax,[edx-0x1]
L_4864fb:
    add.s eax,esi
L_4864fd:
    cmp eax,DWORD PTR [ebp-0x14]
L_486500:
    jmp L_4863e4
L_486505:
    test esi,esi
L_486507:
    jle L_486515
L_486509:
    lea eax,[esi+edx*1]
L_48650c:
    cmp eax,DWORD PTR [ebp-0x14]
L_48650f:
    jge L_48631e
L_486515:
    mov edx,DWORD PTR [ebp-0xc]
L_486518:
    test edi,edi
L_48651a:
    mov edi,DWORD PTR [ebp-0x8]
L_48651d:
    jne L_4863f0
L_486523:
    inc ebx
L_486524:
    jmp L_4863f0
L_486529:
    mov edi,DWORD PTR [ebp-0x8]
L_48652c:
    cmp esi,DWORD PTR [edi+0x34]
L_48652f:
    jge L_48631e
L_486535:
    mov eax,DWORD PTR [edi+0x10]
L_486538:
    mov eax,DWORD PTR [eax+esi*4]
L_48653b:
    movzx esi,BYTE PTR [eax+0x48]
L_48653f:
    lea eax,[esi+ebx*1]
L_486542:
    mov DWORD PTR [ebp-0x24],eax
L_486545:
    cmp eax,DWORD PTR [edi+0x2c]
L_486548:
    jge L_48631e
L_48654e:
    mov edx,0x1
L_486553:
    cmp.s esi,edx
L_486555:
    jl L_48657d
L_486557:
    lea ecx,[ecx+ebx*4]
L_48655a:
    add ecx,0x4
L_48655d:
    {disp8} lea ecx,[ecx+0x0]
L_486560:
    mov eax,DWORD PTR [ecx]
L_486562:
    and eax,0x3f
L_486565:
    cmp eax,0x4
L_486568:
    je L_486572
L_48656a:
    test eax,eax
L_48656c:
    jne L_48631e
L_486572:
    inc edx
L_486573:
    add ecx,0x4
L_486576:
    cmp.s edx,esi
L_486578:
    jle L_486560
L_48657a:
    mov eax,DWORD PTR [ebp-0x24]
L_48657d:
    cmp DWORD PTR [ebp+0x8],0xff
L_486584:
    mov edx,DWORD PTR [ebp-0xc]
L_486587:
    je L_4863f0
L_48658d:
    mov.s ebx,eax
L_48658f:
    jmp L_4863f0
L_486594:
    mov edi,DWORD PTR [ebp-0x8]
L_486597:
    mov al,BYTE PTR [edi+0x4a]
L_48659a:
    test al,0x2
L_48659c:
    je L_48631e
L_4865a2:
    test al,0x4
L_4865a4:
    jne L_48631e
L_4865aa:
    dec esi
L_4865ab:
    cmp esi,0xffffffff
L_4865ae:
    jne L_4865c1
L_4865b0:
    mov ecx,DWORD PTR [ecx+ebx*4+0x4]
L_4865b4:
    call target_486150
L_4865b9:
    test eax,eax
L_4865bb:
    je L_48631e
L_4865c1:
    lea eax,[edx-0x1]
L_4865c4:
    add.s eax,esi
L_4865c6:
    cmp eax,DWORD PTR [ebp-0x14]
L_4865c9:
    jge L_48631e
L_4865cf:
    jmp L_4863ed
L_4865d4:
    mov ecx,DWORD PTR [ebp-0x18]
L_4865d7:
    mov eax,DWORD PTR [ecx+edx*4]
L_4865da:
    pop ebx
L_4865db:
    pop edi
L_4865dc:
    pop esi
L_4865dd:
    mov.s esp,ebp
L_4865df:
    pop ebp
L_4865e0:
    ret
L_4865e1:
    pop edi
L_4865e2:
    xor.s eax,eax
L_4865e4:
    pop esi
L_4865e5:
    mov.s esp,ebp
L_4865e7:
    pop ebp
L_4865e8:
    ret
.equ target_486150,0x486150
.equ target_486180,0x486180
.section .note.GNU-stack,"",@progbits
