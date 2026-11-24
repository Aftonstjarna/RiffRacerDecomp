.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original span [0x44B530,0x44B88D): 861 bytes. Starts after 13 INT3 bytes and the
# previous entry's RET 4 at 0x44B520; ends with RET 4 at 0x44B88A, followed by
# 3 INT3 bytes and the next prologue at 0x44B890. Every branch target below is
# inside this span; no indirect branches occur.
# elUIItem.setAsMenuItem (MethodDef 0x060016AA), native thiscall plus one
# caller-cleaned stack byte: ECX=item, [EBP+8]=boolean. It rewrites item flag
# bits 1 and 2 at +0x174 from the argument's low bit (mask 0xFD then 0xFB,
# preserving other bits) and assigns three material handles selected from
# [0xBFBAA4]+0x60/+0x68/+0x70, with reference-count bookkeeping and an SEH
# prologue using cookie 0xBAABC0, handler 0x8FF746 and empty string 0x9998BC.
# External dependencies: 0x417390, 0x418130, 0x41C090, 0x41F7E0, 0x41F880,
# 0x41F920. This is instruction transcription validated only by reassembly and
# byte comparison; it is not behavior-validated source recovery.
.equ EXC_HANDLER,0x8ff746
.equ SECURITY_COOKIE,0xbaabc0
.equ MATERIAL_OWNER,0xbfbaa4
.equ EMPTY_STRING,0x9998bc
.equ RESOURCE_GET,0x417390
.equ RESOURCE_REMOVE,0x41c090
.equ HANDLE_INIT,0x418130
.equ MATERIAL_SET_A,0x41f7e0
.equ MATERIAL_SET_B,0x41f880
.equ MATERIAL_SET_C,0x41f920
.global original_ui_item_set_as_menu_item
original_ui_item_set_as_menu_item:
.L44b530:
 push   ebp
.L44b531:
 {load} mov    ebp,esp
.L44b533:
 and    esp,0xfffffff8
.L44b536:
 push   -1
.L44b538:
 push   EXC_HANDLER
.L44b53d:
 mov    eax,DWORD PTR fs:0x0
.L44b543:
 push   eax
.L44b544:
 sub    esp,0x20
.L44b547:
 push   ebx
.L44b548:
 push   esi
.L44b549:
 push   edi
.L44b54a:
 mov    eax,DWORD PTR ds:SECURITY_COOKIE
.L44b54f:
 {load} xor    eax,esp
.L44b551:
 push   eax
.L44b552:
 lea    eax,[esp+0x30]
.L44b556:
 mov    DWORD PTR fs:0x0,eax
.L44b55c:
 {load} mov    edi,ecx
.L44b55e:
 mov    DWORD PTR [esp+0x20],edi
.L44b562:
 mov    cl,BYTE PTR [ebp+0x8]
.L44b565:
 mov    DWORD PTR [esp+0x14],0x0
.L44b56d:
 {load} mov    bl,cl
.L44b56f:
 mov    al,BYTE PTR [edi+0x174]
.L44b575:
 and    bl,0x1
.L44b578:
 mov    esi,DWORD PTR ds:MATERIAL_OWNER
.L44b57e:
 {load} mov    dl,bl
.L44b580:
 {load} add    dl,dl
.L44b582:
 shl    bl,0x2
.L44b585:
 and    al,0xfd
.L44b587:
 mov    DWORD PTR [esp+0x24],esi
.L44b58b:
 {load} or     dl,al
.L44b58d:
 and    dl,0xfb
.L44b590:
 {load} or     dl,bl
.L44b592:
 mov    BYTE PTR [edi+0x174],dl
.L44b598:
 test   cl,cl
.L44b59a:
 je     .L44b5cd
.L44b59c:
 mov    esi,DWORD PTR [esi+0x60]
.L44b59f:
 mov    DWORD PTR [esp+0x1c],esi
.L44b5a3:
 test   esi,esi
.L44b5a5:
 js     .L44b5ba
.L44b5a7:
 call   RESOURCE_GET
.L44b5ac:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b5af:
 mov    eax,DWORD PTR [eax+0x28]
.L44b5b2:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b5b6:
 inc    DWORD PTR [eax+ecx*8+0x4]
.L44b5ba:
 lea    eax,[esp+0x1c]
.L44b5be:
 mov    DWORD PTR [esp+0x38],0x0
.L44b5c6:
 mov    ebx,0x1
.L44b5cb:
 jmp    .L44b5ec
.L44b5cd:
 push   EMPTY_STRING
.L44b5d2:
 lea    ecx,[esp+0x1c]
.L44b5d6:
 call   HANDLE_INIT
.L44b5db:
 mov    DWORD PTR [esp+0x38],0x1
.L44b5e3:
 mov    ebx,0x2
.L44b5e8:
 mov    esi,DWORD PTR [esp+0x1c]
.L44b5ec:
 push   eax
.L44b5ed:
 {load} mov    ecx,edi
.L44b5ef:
 mov    DWORD PTR [esp+0x18],ebx
.L44b5f3:
 call   MATERIAL_SET_A
.L44b5f8:
 mov    DWORD PTR [esp+0x38],0x0
.L44b600:
 test   bl,0x2
.L44b603:
 je     .L44b654
.L44b605:
 mov    eax,DWORD PTR [esp+0x18]
.L44b609:
 and    ebx,0xfffffffd
.L44b60c:
 mov    DWORD PTR [esp+0x14],ebx
.L44b610:
 mov    DWORD PTR [esp+0x28],eax
.L44b614:
 test   eax,eax
.L44b616:
 js     .L44b654
.L44b618:
 call   RESOURCE_GET
.L44b61d:
 mov    edx,DWORD PTR [esp+0x28]
.L44b621:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b624:
 mov    eax,DWORD PTR [eax+0x28]
.L44b627:
 movsx  ecx,WORD PTR [ecx+edx*2]
.L44b62b:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b62f:
 cmp    DWORD PTR [eax+ecx*8+0x4],0x0
.L44b634:
 jne    .L44b64c
.L44b636:
 mov    edi,DWORD PTR [esp+0x18]
.L44b63a:
 call   RESOURCE_GET
.L44b63f:
 push   edi
.L44b640:
 lea    ecx,[eax+0x4]
.L44b643:
 call   RESOURCE_REMOVE
.L44b648:
 mov    edi,DWORD PTR [esp+0x20]
.L44b64c:
 mov    DWORD PTR [esp+0x18],0xffffffff
.L44b654:
 mov    DWORD PTR [esp+0x38],0xffffffff
.L44b65c:
 test   bl,0x1
.L44b65f:
 je     .L44b694
.L44b661:
 and    ebx,0xfffffffe
.L44b664:
 mov    DWORD PTR [esp+0x14],ebx
.L44b668:
 test   esi,esi
.L44b66a:
 js     .L44b694
.L44b66c:
 call   RESOURCE_GET
.L44b671:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b674:
 mov    eax,DWORD PTR [eax+0x28]
.L44b677:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b67b:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b67f:
 cmp    DWORD PTR [eax+ecx*8+0x4],0x0
.L44b684:
 jne    .L44b694
.L44b686:
 call   RESOURCE_GET
.L44b68b:
 push   esi
.L44b68c:
 lea    ecx,[eax+0x4]
.L44b68f:
 call   RESOURCE_REMOVE
.L44b694:
 cmp    BYTE PTR [ebp+0x8],0x0
.L44b698:
 je     .L44b6cd
.L44b69a:
 mov    esi,DWORD PTR [esp+0x24]
.L44b69e:
 mov    esi,DWORD PTR [esi+0x68]
.L44b6a1:
 mov    DWORD PTR [esp+0x1c],esi
.L44b6a5:
 test   esi,esi
.L44b6a7:
 js     .L44b6bc
.L44b6a9:
 call   RESOURCE_GET
.L44b6ae:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b6b1:
 mov    eax,DWORD PTR [eax+0x28]
.L44b6b4:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b6b8:
 inc    DWORD PTR [eax+ecx*8+0x4]
.L44b6bc:
 lea    eax,[esp+0x1c]
.L44b6c0:
 mov    DWORD PTR [esp+0x38],0x2
.L44b6c8:
 or     ebx,0x4
.L44b6cb:
 jmp    .L44b6ea
.L44b6cd:
 push   EMPTY_STRING
.L44b6d2:
 lea    ecx,[esp+0x1c]
.L44b6d6:
 call   HANDLE_INIT
.L44b6db:
 mov    DWORD PTR [esp+0x38],0x3
.L44b6e3:
 or     ebx,0x8
.L44b6e6:
 mov    esi,DWORD PTR [esp+0x1c]
.L44b6ea:
 push   eax
.L44b6eb:
 {load} mov    ecx,edi
.L44b6ed:
 mov    DWORD PTR [esp+0x18],ebx
.L44b6f1:
 call   MATERIAL_SET_B
.L44b6f6:
 mov    DWORD PTR [esp+0x38],0x2
.L44b6fe:
 test   bl,0x8
.L44b701:
 je     .L44b752
.L44b703:
 mov    eax,DWORD PTR [esp+0x18]
.L44b707:
 and    ebx,0xfffffff7
.L44b70a:
 mov    DWORD PTR [esp+0x14],ebx
.L44b70e:
 mov    DWORD PTR [esp+0x28],eax
.L44b712:
 test   eax,eax
.L44b714:
 js     .L44b752
.L44b716:
 call   RESOURCE_GET
.L44b71b:
 mov    edx,DWORD PTR [esp+0x28]
.L44b71f:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b722:
 mov    eax,DWORD PTR [eax+0x28]
.L44b725:
 movsx  ecx,WORD PTR [ecx+edx*2]
.L44b729:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b72d:
 cmp    DWORD PTR [eax+ecx*8+0x4],0x0
.L44b732:
 jne    .L44b74a
.L44b734:
 mov    edi,DWORD PTR [esp+0x18]
.L44b738:
 call   RESOURCE_GET
.L44b73d:
 push   edi
.L44b73e:
 lea    ecx,[eax+0x4]
.L44b741:
 call   RESOURCE_REMOVE
.L44b746:
 mov    edi,DWORD PTR [esp+0x20]
.L44b74a:
 mov    DWORD PTR [esp+0x18],0xffffffff
.L44b752:
 mov    DWORD PTR [esp+0x38],0xffffffff
.L44b75a:
 test   bl,0x4
.L44b75d:
 je     .L44b792
.L44b75f:
 and    ebx,0xfffffffb
.L44b762:
 mov    DWORD PTR [esp+0x14],ebx
.L44b766:
 test   esi,esi
.L44b768:
 js     .L44b792
.L44b76a:
 call   RESOURCE_GET
.L44b76f:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b772:
 mov    eax,DWORD PTR [eax+0x28]
.L44b775:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b779:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b77d:
 cmp    DWORD PTR [eax+ecx*8+0x4],0x0
.L44b782:
 jne    .L44b792
.L44b784:
 call   RESOURCE_GET
.L44b789:
 push   esi
.L44b78a:
 lea    ecx,[eax+0x4]
.L44b78d:
 call   RESOURCE_REMOVE
.L44b792:
 cmp    BYTE PTR [ebp+0x8],0x0
.L44b796:
 je     .L44b7cb
.L44b798:
 mov    eax,DWORD PTR [esp+0x24]
.L44b79c:
 mov    esi,DWORD PTR [eax+0x70]
.L44b79f:
 mov    DWORD PTR [esp+0x24],esi
.L44b7a3:
 test   esi,esi
.L44b7a5:
 js     .L44b7ba
.L44b7a7:
 call   RESOURCE_GET
.L44b7ac:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b7af:
 mov    eax,DWORD PTR [eax+0x28]
.L44b7b2:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b7b6:
 inc    DWORD PTR [eax+ecx*8+0x4]
.L44b7ba:
 lea    eax,[esp+0x24]
.L44b7be:
 mov    DWORD PTR [esp+0x38],0x4
.L44b7c6:
 or     ebx,0x10
.L44b7c9:
 jmp    .L44b7e8
.L44b7cb:
 push   EMPTY_STRING
.L44b7d0:
 lea    ecx,[esp+0x20]
.L44b7d4:
 call   HANDLE_INIT
.L44b7d9:
 mov    DWORD PTR [esp+0x38],0x5
.L44b7e1:
 or     ebx,0x20
.L44b7e4:
 mov    esi,DWORD PTR [esp+0x24]
.L44b7e8:
 push   eax
.L44b7e9:
 {load} mov    ecx,edi
.L44b7eb:
 mov    DWORD PTR [esp+0x18],ebx
.L44b7ef:
 call   MATERIAL_SET_C
.L44b7f4:
 mov    DWORD PTR [esp+0x38],0x4
.L44b7fc:
 test   bl,0x20
.L44b7ff:
 je     .L44b844
.L44b801:
 mov    edi,DWORD PTR [esp+0x1c]
.L44b805:
 and    ebx,0xffffffdf
.L44b808:
 mov    DWORD PTR [esp+0x14],ebx
.L44b80c:
 test   edi,edi
.L44b80e:
 js     .L44b844
.L44b810:
 call   RESOURCE_GET
.L44b815:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b818:
 mov    eax,DWORD PTR [eax+0x28]
.L44b81b:
 movsx  ecx,WORD PTR [ecx+edi*2]
.L44b81f:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b823:
 cmp    DWORD PTR [eax+ecx*8+0x4],0x0
.L44b828:
 jne    .L44b83c
.L44b82a:
 mov    edi,DWORD PTR [esp+0x1c]
.L44b82e:
 call   RESOURCE_GET
.L44b833:
 push   edi
.L44b834:
 lea    ecx,[eax+0x4]
.L44b837:
 call   RESOURCE_REMOVE
.L44b83c:
 mov    DWORD PTR [esp+0x1c],0xffffffff
.L44b844:
 mov    DWORD PTR [esp+0x38],0xffffffff
.L44b84c:
 test   bl,0x10
.L44b84f:
 je     .L44b878
.L44b851:
 test   esi,esi
.L44b853:
 js     .L44b878
.L44b855:
 call   RESOURCE_GET
.L44b85a:
 mov    ecx,DWORD PTR [eax+0x4]
.L44b85d:
 mov    eax,DWORD PTR [eax+0x28]
.L44b860:
 movsx  ecx,WORD PTR [ecx+esi*2]
.L44b864:
 dec    DWORD PTR [eax+ecx*8+0x4]
.L44b868:
 jne    .L44b878
.L44b86a:
 call   RESOURCE_GET
.L44b86f:
 push   esi
.L44b870:
 lea    ecx,[eax+0x4]
.L44b873:
 call   RESOURCE_REMOVE
.L44b878:
 mov    ecx,DWORD PTR [esp+0x30]
.L44b87c:
 mov    DWORD PTR fs:0x0,ecx
.L44b883:
 pop    ecx
.L44b884:
 pop    edi
.L44b885:
 pop    esi
.L44b886:
 pop    ebx
.L44b887:
 {load} mov    esp,ebp
.L44b889:
 pop    ebp
.L44b88a:
 ret    0x4
.section .note.GNU-stack,"",@progbits
