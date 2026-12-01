.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence; semantic behavior not validated.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x44e5d0..0x44ea6c; external dependencies and exception metadata excluded.
.global original_lifetime_construct
original_lifetime_construct:
L_44e5d0: push ebp
L_44e5d1: mov.s ebp,esp
L_44e5d3: push 0xffffffff
L_44e5d5: push 0x8ff958
L_44e5da: mov eax,fs:0x0
L_44e5e0: push eax
L_44e5e1: sub esp,0x218
L_44e5e7: mov eax,DWORD PTR [0xbaabc0]
L_44e5ec: xor.s eax,ebp
L_44e5ee: mov DWORD PTR [ebp-0x10],eax
L_44e5f1: push ebx
L_44e5f2: push esi
L_44e5f3: push edi
L_44e5f4: push eax
L_44e5f5: lea eax,[ebp-0xc]
L_44e5f8: mov fs:0x0,eax
L_44e5fe: mov.s ebx,ecx
L_44e600: mov DWORD PTR [ebp-0x220],ebx
L_44e606: mov DWORD PTR [0xc0d40c],ebx
L_44e60c: mov DWORD PTR [ebp-0x224],ebx
L_44e612: mov DWORD PTR [ebx+0x4],0x0
L_44e619: mov DWORD PTR [ebx+0x8],0x0
L_44e620: mov DWORD PTR [ebx+0xc],0x0
L_44e627: mov DWORD PTR [ebp-0x4],0x0
L_44e62e: mov DWORD PTR [ebx+0x10],0x9fa16c
L_44e635: mov DWORD PTR [ebx+0x14],0x9fbe20
L_44e63c: mov DWORD PTR [ebx+0x18],0x1
L_44e643: mov DWORD PTR [ebx+0x1c],0x0
L_44e64a: mov DWORD PTR [ebx+0x20],0x0
L_44e651: lea ecx,[ebx+0x130]
L_44e657: mov DWORD PTR [ebx],0x9fa118
L_44e65d: mov DWORD PTR [ebx+0x10],0x9fa1a8
L_44e664: mov DWORD PTR [ebx+0x14],0x9fa1e4
L_44e66b: mov DWORD PTR [ebx+0x24],0x15
L_44e672: mov DWORD PTR [ebx+0x28],0x0
L_44e679: mov DWORD PTR [ebx+0x2c],0x10000
L_44e680: call target_48d6e0
L_44e685: lea eax,[ebp-0x214]
L_44e68b: mov BYTE PTR [ebp-0x4],0x3
L_44e68f: mov esi,DWORD PTR [0x92d518]
L_44e695: lea edi,[ebp-0x210]
L_44e69b: push eax
L_44e69c: mov.s eax,edi
L_44e69e: mov DWORD PTR [ebx+0x384],0x0
L_44e6a8: push eax
L_44e6a9: mov DWORD PTR [ebx+0x388],0x0
L_44e6b3: push 0x3
L_44e6b5: mov BYTE PTR [ebx+0x38c],0x0
L_44e6bc: mov DWORD PTR [ebp-0x218],edi
L_44e6c2: mov DWORD PTR [ebp-0x214],0x100
L_44e6cc: call esi
L_44e6ce: test al,al
L_44e6d0: jne L_44e777
L_44e6d6: call DWORD PTR [0x92d108]
L_44e6dc: cmp eax,0xea
L_44e6e1: jne L_44e739
L_44e6e3: mov eax,DWORD PTR [ebp-0x214]
L_44e6e9: xor.s ecx,ecx
L_44e6eb: mov edx,0x2
L_44e6f0: mul edx
L_44e6f2: seto cl
L_44e6f5: neg ecx
L_44e6f7: or.s ecx,eax
L_44e6f9: push ecx
L_44e6fa: call target_8f87c8
L_44e6ff: add esp,0x4
L_44e702: mov.s edi,eax
L_44e704: lea eax,[ebp-0x214]
L_44e70a: mov DWORD PTR [ebp-0x218],edi
L_44e710: push eax
L_44e711: push edi
L_44e712: push 0x3
L_44e714: call esi
L_44e716: test al,al
L_44e718: jne L_44e777
L_44e71a: xor.s ecx,ecx
L_44e71c: {disp8} lea esp,[esp+0x0]
L_44e720: movzx eax,WORD PTR [ecx+0x9fa0b0]
L_44e727: lea ecx,[ecx+0x2]
L_44e72a: mov WORD PTR [ebp+ecx*1-0x212],ax
L_44e732: test ax,ax
L_44e735: jne L_44e720
L_44e737: jmp L_44e777
L_44e739: lea eax,[ebp-0x214]
L_44e73f: mov DWORD PTR [ebp-0x214],0x100
L_44e749: push eax
L_44e74a: lea eax,[ebp-0x210]
L_44e750: push eax
L_44e751: push 0x2
L_44e753: call esi
L_44e755: test al,al
L_44e757: jne L_44e777
L_44e759: xor.s ecx,ecx
L_44e75b: jmp L_44e760
L_44e75d: {disp8} lea ecx,[ecx+0x0]
L_44e760: movzx eax,WORD PTR [ecx+0x9fa0b0]
L_44e767: lea ecx,[ecx+0x2]
L_44e76a: mov WORD PTR [ebp+ecx*1-0x212],ax
L_44e772: test ax,ax
L_44e775: jne L_44e760
L_44e777: mov esi,DWORD PTR [ebp-0x214]
L_44e77d: mov DWORD PTR [ebp-0x21c],esi
L_44e783: cmp esi,0x40
L_44e786: jb L_44e7ab
L_44e788: mov eax,DWORD PTR [ebp-0x218]
L_44e78e: lea edi,[ebx+0x30]
L_44e791: mov ecx,0x20
L_44e796: mov.s esi,eax
L_44e798: rep movs DWORD PTR es:[edi],DWORD PTR ds:[esi]
L_44e79a: mov esi,DWORD PTR [ebp-0x21c]
L_44e7a0: xor.s ecx,ecx
L_44e7a2: mov WORD PTR [ebx+0xae],cx
L_44e7a9: jmp L_44e7cf
L_44e7ab: lea eax,[esi+esi*1]
L_44e7ae: push eax
L_44e7af: lea eax,[ebx+0x30]
L_44e7b2: push edi
L_44e7b3: push eax
L_44e7b4: call target_8f8d66
L_44e7b9: add esp,0xc
L_44e7bc: xor.s eax,eax
L_44e7be: mov WORD PTR [ebx+esi*2+0x30],ax
L_44e7c3: mov esi,DWORD PTR [ebp-0x214]
L_44e7c9: mov eax,DWORD PTR [ebp-0x218]
L_44e7cf: cmp esi,0x40
L_44e7d2: mov ecx,0x3f
L_44e7d7: cmovae esi,ecx
L_44e7da: xor.s edx,edx
L_44e7dc: test esi,esi
L_44e7de: je L_44e81d
L_44e7e0: lea ecx,[ebx+0xb0]
L_44e7e6: mov ebx,DWORD PTR [ebp-0x218]
L_44e7ec: {disp8} lea esp,[esp+0x0]
L_44e7f0: movzx edi,WORD PTR [ebx+edx*2]
L_44e7f4: cmp edi,0x10000
L_44e7fa: jl L_44e806
L_44e7fc: mov eax,0x3f
L_44e801: mov WORD PTR [ecx],ax
L_44e804: jmp L_44e809
L_44e806: mov WORD PTR [ecx],di
L_44e809: inc edx
L_44e80a: add ecx,0x2
L_44e80d: cmp.s edx,esi
L_44e80f: jb L_44e7f0
L_44e811: mov ebx,DWORD PTR [ebp-0x220]
L_44e817: mov eax,DWORD PTR [ebp-0x218]
L_44e81d: xor.s ecx,ecx
L_44e81f: mov WORD PTR [ebx+esi*2+0xb0],cx
L_44e827: lea ecx,[ebp-0x210]
L_44e82d: cmp.s eax,ecx
L_44e82f: je L_44e83b
L_44e831: push eax
L_44e832: call DWORD PTR [0x92d4a0]
L_44e838: add esp,0x4
L_44e83b: call DWORD PTR [0x92d118]
L_44e841: movzx ecx,ax
L_44e844: mov.s eax,ecx
L_44e846: and eax,0x3ff
L_44e84b: dec eax
L_44e84c: cmp eax,0x1e
L_44e84f: ja L_44e91a
L_44e855: movzx eax,BYTE PTR [eax+0x44eab8]
L_44e85c: jmp DWORD PTR [eax*4+0x44ea6c]
L_44e863: mov DWORD PTR [ebx+0x24],0x1
L_44e86a: jmp L_44e921
L_44e86f: mov DWORD PTR [ebx+0x24],0x2
L_44e876: jmp L_44e921
L_44e87b: mov DWORD PTR [ebx+0x24],0x3
L_44e882: jmp L_44e921
L_44e887: mov DWORD PTR [ebx+0x24],0x4
L_44e88e: jmp L_44e921
L_44e893: mov DWORD PTR [ebx+0x24],0x5
L_44e89a: jmp L_44e921
L_44e89f: mov DWORD PTR [ebx+0x24],0x6
L_44e8a6: jmp L_44e921
L_44e8a8: mov.s eax,ecx
L_44e8aa: and eax,0xfc00
L_44e8af: sub eax,0x400
L_44e8b4: neg eax
L_44e8b6: sbb.s eax,eax
L_44e8b8: add eax,0x8
L_44e8bb: mov DWORD PTR [ebx+0x24],eax
L_44e8be: jmp L_44e921
L_44e8c0: mov DWORD PTR [ebx+0x24],0x9
L_44e8c7: jmp L_44e921
L_44e8c9: mov DWORD PTR [ebx+0x24],0xa
L_44e8d0: jmp L_44e921
L_44e8d2: mov DWORD PTR [ebx+0x24],0xb
L_44e8d9: jmp L_44e921
L_44e8db: mov DWORD PTR [ebx+0x24],0xd
L_44e8e2: jmp L_44e921
L_44e8e4: mov DWORD PTR [ebx+0x24],0xe
L_44e8eb: jmp L_44e921
L_44e8ed: mov DWORD PTR [ebx+0x24],0x11
L_44e8f4: jmp L_44e921
L_44e8f6: mov DWORD PTR [ebx+0x24],0xf
L_44e8fd: jmp L_44e921
L_44e8ff: mov DWORD PTR [ebx+0x24],0x12
L_44e906: jmp L_44e921
L_44e908: mov DWORD PTR [ebx+0x24],0x10
L_44e90f: jmp L_44e921
L_44e911: mov DWORD PTR [ebx+0x24],0x13
L_44e918: jmp L_44e921
L_44e91a: mov DWORD PTR [ebx+0x24],0x0
L_44e921: mov.s edx,ecx
L_44e923: and edx,0x3ff
L_44e929: cmp dx,0x9
L_44e92d: jne L_44e952
L_44e92f: mov.s ax,cx
L_44e932: shr ax,0xa
L_44e936: cmp ax,0x2
L_44e93a: je L_44e94e
L_44e93c: cmp ax,0x6
L_44e940: je L_44e94e
L_44e942: cmp ax,0x3
L_44e946: je L_44e94e
L_44e948: cmp ax,0x5
L_44e94c: jne L_44e952
L_44e94e: mov BYTE PTR [ebx+0x28],0x1
L_44e952: cmp dx,0x16
L_44e956: je L_44e95e
L_44e958: cmp dx,0xa
L_44e95c: jne L_44e9d8
L_44e95e: shr cx,0xa
L_44e962: cmp cx,0x1
L_44e966: je L_44e9d4
L_44e968: cmp cx,0x2
L_44e96c: je L_44e9d4
L_44e96e: cmp cx,0x4
L_44e972: je L_44e9d4
L_44e974: cmp cx,0x5
L_44e978: je L_44e9d4
L_44e97a: cmp cx,0x6
L_44e97e: je L_44e9d4
L_44e980: cmp cx,0x7
L_44e984: je L_44e9d4
L_44e986: cmp cx,0x8
L_44e98a: je L_44e9d4
L_44e98c: cmp cx,0x9
L_44e990: je L_44e9d4
L_44e992: cmp cx,0xa
L_44e996: je L_44e9d4
L_44e998: cmp cx,0xb
L_44e99c: je L_44e9d4
L_44e99e: cmp cx,0xd
L_44e9a2: je L_44e9d4
L_44e9a4: cmp cx,0xc
L_44e9a8: je L_44e9d4
L_44e9aa: cmp cx,0xe
L_44e9ae: je L_44e9d4
L_44e9b0: cmp cx,0xf
L_44e9b4: je L_44e9d4
L_44e9b6: cmp cx,0x10
L_44e9ba: je L_44e9d4
L_44e9bc: cmp cx,0x13
L_44e9c0: je L_44e9d4
L_44e9c2: cmp cx,0x11
L_44e9c6: je L_44e9d4
L_44e9c8: cmp cx,0x12
L_44e9cc: je L_44e9d4
L_44e9ce: cmp cx,0x15
L_44e9d2: jne L_44e9d8
L_44e9d4: mov BYTE PTR [ebx+0x29],0x1
L_44e9d8: mov.s ecx,ebx
L_44e9da: call target_44e470
L_44e9df: mov esi,DWORD PTR [0x92d114]
L_44e9e5: push 0x0
L_44e9e7: push 0x0
L_44e9e9: push 0x0
L_44e9eb: push 0x0
L_44e9ed: call esi
L_44e9ef: push 0x0
L_44e9f1: push 0x1
L_44e9f3: push 0x1
L_44e9f5: push 0x0
L_44e9f7: mov DWORD PTR [ebx+0x37c],eax
L_44e9fd: call esi
L_44e9ff: lea esi,[ebx+0x14]
L_44ea02: mov DWORD PTR [ebx+0x380],eax
L_44ea08: lea eax,[esi+0xc]
L_44ea0b: push eax
L_44ea0c: push 0x0
L_44ea0e: push esi
L_44ea0f: push 0x48dc50
L_44ea14: push 0x0
L_44ea16: push 0x0
L_44ea18: call DWORD PTR [0x92d37c]
L_44ea1e: mov.s edx,eax
L_44ea20: add esp,0x18
L_44ea23: mov DWORD PTR [esi+0x8],edx
L_44ea26: cmp edx,0xffffffff
L_44ea29: je L_44ea4e
L_44ea2b: mov eax,DWORD PTR [esi+0x4]
L_44ea2e: xor.s ecx,ecx
L_44ea30: sub.s eax,ecx
L_44ea32: je L_44ea43
L_44ea34: dec eax
L_44ea35: je L_44ea3f
L_44ea37: dec eax
L_44ea38: jne L_44ea46
L_44ea3a: lea ecx,[eax+0x1]
L_44ea3d: jmp L_44ea46
L_44ea3f: xor.s ecx,ecx
L_44ea41: jmp L_44ea46
L_44ea43: or ecx,0xffffffff
L_44ea46: push ecx
L_44ea47: push edx
L_44ea48: call DWORD PTR [0x92d0d8]
L_44ea4e: mov.s eax,ebx
L_44ea50: mov ecx,DWORD PTR [ebp-0xc]
L_44ea53: mov DWORD PTR fs:0x0,ecx
L_44ea5a: pop ecx
L_44ea5b: pop edi
L_44ea5c: pop esi
L_44ea5d: pop ebx
L_44ea5e: mov ecx,DWORD PTR [ebp-0x10]
L_44ea61: xor.s ecx,ebp
L_44ea63: call target_8f8958
L_44ea68: mov.s esp,ebp
L_44ea6a: pop ebp
L_44ea6b: ret

.equ target_48d6e0,0x48d6e0
.equ target_8f87c8,0x8f87c8
.equ target_8f8d66,0x8f8d66
.equ target_44e470,0x44e470
.equ target_8f8958,0x8f8958
