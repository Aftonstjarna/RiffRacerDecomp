# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x41a600,0x41a78d); excludes padding and exception handlers.
.intel_syntax noprefix
.code32
.text
.global original_resource_name_find_worker
original_resource_name_find_worker:
.L41a600:
 push   ebp
.L41a601:
 {load} mov    ebp,esp
.L41a603:
 push   0xffffffff
.L41a605:
 push   0x8fd8a0
.L41a60a:
 mov    eax,fs:0x0
.L41a610:
 push   eax
.L41a611:
 sub    esp,0x14
.L41a614:
 push   ebx
.L41a615:
 push   esi
.L41a616:
 push   edi
.L41a617:
 mov    eax,ds:0xbaabc0
.L41a61c:
 {load} xor    eax,ebp
.L41a61e:
 push   eax
.L41a61f:
 lea    eax,[ebp-0xc]
.L41a622:
 mov    fs:0x0,eax
.L41a628:
 push   ecx
.L41a629:
 lea    ecx,[ebp-0x20]
.L41a62c:
 call target_426a30
.L41a631:
 mov    DWORD PTR [ebp-0x1c],0x0
.L41a638:
 mov    DWORD PTR [ebp-0x4],0x0
.L41a63f:
 mov    DWORD PTR [ebp-0x10],0xffffffff
.L41a646:
 call target_417420
.L41a64b:
 {load} xor    edi,edi
.L41a64d:
 movsx  eax,WORD PTR [eax+0x34]
.L41a651:
 mov    DWORD PTR [ebp-0x14],eax
.L41a654:
 test   eax,eax
.L41a656:
 je .L41a713
.L41a65c:
 mov    esi,DWORD PTR ds:0xc0d3e0
.L41a662:
 mov    ebx,DWORD PTR ds:0xbfcb38
.L41a668:
 test   esi,esi
.L41a66a:
 jne .L41a6b8
.L41a66c:
 push   0x58
.L41a66e:
 call   DWORD PTR ds:0x92d4b4
.L41a674:
 {load} mov    esi,eax
.L41a676:
 add    esp,0x4
.L41a679:
 mov    DWORD PTR [ebp-0x18],esi
.L41a67c:
 mov    BYTE PTR [ebp-0x4],0x1
.L41a680:
 test   esi,esi
.L41a682:
 je .L41a6a6
.L41a684:
 push   0xbaac9c
.L41a689:
 lea    ecx,[esi+0x4]
.L41a68c:
 mov    WORD PTR [esi],0x100
.L41a691:
 mov    BYTE PTR [esi+0x2],0x5c
.L41a695:
 call target_417810
.L41a69a:
 mov    WORD PTR [esi+0x54],0x100
.L41a6a0:
 mov    BYTE PTR [esi+0x56],0x5c
.L41a6a4:
 jmp .L41a6a8
.L41a6a6:
 {load} xor    esi,esi
.L41a6a8:
 mov    BYTE PTR [ebp-0x4],0x0
.L41a6ac:
 mov    ebx,DWORD PTR ds:0xbfcb38
.L41a6b2:
 mov    DWORD PTR ds:0xc0d3e0,esi
.L41a6b8:
 mov    eax,DWORD PTR [esi+0x2c]
.L41a6bb:
 mov    edx,DWORD PTR [esi+0x28]
.L41a6be:
 {load} sub    eax,edx
.L41a6c0:
 sar    eax,0x3
.L41a6c3:
 {load} cmp    eax,edi
.L41a6c5:
 jbe .L41a782
.L41a6cb:
 mov    ecx,DWORD PTR [ebp-0x20]
.L41a6ce:
 mov    eax,DWORD PTR [edx+edi*8]
.L41a6d1:
 add    ecx,0x4
.L41a6d4:
 add    eax,0x4
.L41a6d7:
 {load} add    ecx,ebx
.L41a6d9:
 {load} add    eax,ebx
.L41a6db:
 jmp .L41a6e0
.L41a6dd:
{disp8} lea ecx,[ecx+0x0]
.L41a6e0:
 mov    dl,BYTE PTR [eax]
.L41a6e2:
 cmp    dl,BYTE PTR [ecx]
.L41a6e4:
 jne .L41a700
.L41a6e6:
 test   dl,dl
.L41a6e8:
 je .L41a6fc
.L41a6ea:
 mov    dl,BYTE PTR [eax+0x1]
.L41a6ed:
 cmp    dl,BYTE PTR [ecx+0x1]
.L41a6f0:
 jne .L41a700
.L41a6f2:
 add    eax,0x2
.L41a6f5:
 add    ecx,0x2
.L41a6f8:
 test   dl,dl
.L41a6fa:
 jne .L41a6e0
.L41a6fc:
 {load} xor    eax,eax
.L41a6fe:
 jmp .L41a705
.L41a700:
 {load} sbb    eax,eax
.L41a702:
 or     eax,0x1
.L41a705:
 test   eax,eax
.L41a707:
 je .L41a730
.L41a709:
 inc    edi
.L41a70a:
 cmp    edi,DWORD PTR [ebp-0x14]
.L41a70d:
 jb .L41a668
.L41a713:
 lea    ecx,[ebp-0x20]
.L41a716:
 call target_426be0
.L41a71b:
 mov    eax,DWORD PTR [ebp-0x10]
.L41a71e:
 mov    ecx,DWORD PTR [ebp-0xc]
.L41a721:
 mov    DWORD PTR fs:0x0,ecx
.L41a728:
 pop    ecx
.L41a729:
 pop    edi
.L41a72a:
 pop    esi
.L41a72b:
 pop    ebx
.L41a72c:
 {load} mov    esp,ebp
.L41a72e:
 pop    ebp
.L41a72f:
 ret
.L41a730:
 test   esi,esi
.L41a732:
 jne .L41a776
.L41a734:
 push   0x58
.L41a736:
 call   DWORD PTR ds:0x92d4b4
.L41a73c:
 {load} mov    esi,eax
.L41a73e:
 add    esp,0x4
.L41a741:
 mov    DWORD PTR [ebp-0x18],esi
.L41a744:
 mov    BYTE PTR [ebp-0x4],0x2
.L41a748:
 test   esi,esi
.L41a74a:
 je .L41a76e
.L41a74c:
 push   0xbaac9c
.L41a751:
 lea    ecx,[esi+0x4]
.L41a754:
 mov    WORD PTR [esi],0x100
.L41a759:
 mov    BYTE PTR [esi+0x2],0x5c
.L41a75d:
 call target_417810
.L41a762:
 mov    WORD PTR [esi+0x54],0x100
.L41a768:
 mov    BYTE PTR [esi+0x56],0x5c
.L41a76c:
 jmp .L41a770
.L41a76e:
 {load} xor    esi,esi
.L41a770:
 mov    DWORD PTR ds:0xc0d3e0,esi
.L41a776:
 mov    eax,DWORD PTR [esi+0x10]
.L41a779:
 movsx  eax,WORD PTR [eax+edi*2]
.L41a77d:
 mov    DWORD PTR [ebp-0x10],eax
.L41a780:
 jmp .L41a713
.L41a782:
 push   0x999ec8
.L41a787:
 call   DWORD PTR ds:0x92d16c
.equ target_426a30,0x426a30
.equ target_417420,0x417420
.equ target_417810,0x417810
.equ target_426be0,0x426be0
.section .note.GNU-stack,"",@progbits
