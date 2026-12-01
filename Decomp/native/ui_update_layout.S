.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence; semantic behavior not validated.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x449130..0x449434; external dependencies and exception metadata excluded.
.global original_ui_update_layout
original_ui_update_layout:
L_449130: push ebp
L_449131: mov.s ebp,esp
L_449133: and esp,0xfffffff8
L_449136: push 0xffffffff
L_449138: push 0x8ff608
L_44913d: mov eax,fs:0x0
L_449143: push eax
L_449144: sub esp,0x24
L_449147: push esi
L_449148: push edi
L_449149: mov eax,DWORD PTR ds:[0xbaabc0]
L_44914e: xor.s eax,esp
L_449150: push eax
L_449151: lea eax,[esp+0x30]
L_449155: mov fs:0x0,eax
L_44915b: mov.s edi,ecx
L_44915d: test BYTE PTR [edi+0x175],0x4
L_449164: xorps xmm4,xmm4
L_449167: mov esi,DWORD PTR [edi+0x18]
L_44916a: movaps xmm5,xmm4
L_44916d: mov.s eax,esi
L_44916f: je L_44917c
L_449171: test eax,eax
L_449173: je L_44925d
L_449179: mov eax,DWORD PTR [eax+0x18]
L_44917c: test eax,eax
L_44917e: je L_44925d
L_449184: movss xmm0,DWORD PTR [eax+0xac]
L_44918c: mulss xmm0,DWORD PTR [edi+0x20]
L_449191: push ecx
L_449192: movss xmm1,DWORD PTR [eax+0xb0]
L_44919a: mulss xmm1,DWORD PTR [edi+0x24]
L_44919f: subss xmm0,DWORD PTR [edi+0x20]
L_4491a4: subss xmm1,DWORD PTR [edi+0x24]
L_4491a9: movss DWORD PTR [esp+0x18],xmm0
L_4491af: movss xmm0,DWORD PTR [eax+0xf4]
L_4491b7: xorps xmm0,XMMWORD PTR ds:0xa071e0
L_4491be: movss DWORD PTR [esp+0x20],xmm1
L_4491c4: movss DWORD PTR [esp+0x1c],xmm0
L_4491ca: movss DWORD PTR [esp],xmm0
L_4491cf: call target_41f4a0
L_4491d4: movss xmm0,DWORD PTR [esp+0x1c]
L_4491da: fstp DWORD PTR [esp+0x28]
L_4491de: movss DWORD PTR [esp],xmm0
L_4491e3: call target_41f4d0
L_4491e8: movss xmm5,DWORD PTR [edi+0x24]
L_4491ed: add esp,0x4
L_4491f0: addss xmm5,DWORD PTR [esp+0x1c]
L_4491f6: movss xmm3,DWORD PTR [edi+0x20]
L_4491fb: addss xmm3,DWORD PTR [esp+0x14]
L_449201: fstp DWORD PTR [esp+0x18]
L_449205: movaps xmm4,xmm5
L_449208: mulss xmm5,DWORD PTR [esp+0x24]
L_44920e: mulss xmm4,DWORD PTR [esp+0x18]
L_449214: movaps xmm0,xmm3
L_449217: mulss xmm0,DWORD PTR [esp+0x24]
L_44921d: mulss xmm3,DWORD PTR [esp+0x18]
L_449223: addss xmm4,xmm0
L_449227: subss xmm5,xmm3
L_44922b: subss xmm4,DWORD PTR [edi+0x20]
L_449230: subss xmm5,DWORD PTR [edi+0x24]
L_449235: movss DWORD PTR [esp+0x24],xmm4
L_44923b: mov eax,DWORD PTR [esp+0x24]
L_44923f: movss DWORD PTR [esp+0x28],xmm5
L_449245: mov DWORD PTR [esp+0x1c],eax
L_449249: mov eax,DWORD PTR [esp+0x28]
L_44924d: movss xmm4,DWORD PTR [esp+0x1c]
L_449253: mov DWORD PTR [esp+0x20],eax
L_449257: movss xmm5,DWORD PTR [esp+0x20]
L_44925d: lea eax,[esp+0x24]
L_449261: test esi,esi
L_449263: je L_4492b0
L_449265: push eax
L_449266: mov.s ecx,esi
L_449268: call target_449040
L_44926d: movss xmm2,DWORD PTR [esi+0x28]
L_449272: movss xmm3,DWORD PTR [esi+0x2c]
L_449277: movss xmm0,DWORD PTR [eax]
L_44927b: mulss xmm0,DWORD PTR [esi+0x30]
L_449280: movss xmm1,DWORD PTR [eax+0x4]
L_449285: lea eax,[esp+0x24]
L_449289: mulss xmm1,DWORD PTR [esi+0x34]
L_44928e: addss xmm2,xmm0
L_449292: movss xmm0,DWORD PTR [edi+0x24]
L_449297: addss xmm3,xmm1
L_44929b: movss xmm1,DWORD PTR [edi+0x20]
L_4492a0: addss xmm1,xmm2
L_4492a4: addss xmm0,xmm3
L_4492a8: movss DWORD PTR [esp+0x24],xmm1
L_4492ae: jmp L_4492c0
L_4492b0: movss xmm0,DWORD PTR [edi+0x20]
L_4492b5: movss DWORD PTR [esp+0x24],xmm0
L_4492bb: movss xmm0,DWORD PTR [edi+0x24]
L_4492c0: movss DWORD PTR [esp+0x28],xmm0
L_4492c6: mov.s ecx,edi
L_4492c8: movss xmm0,DWORD PTR [eax]
L_4492cc: movss xmm1,DWORD PTR [eax+0x4]
L_4492d1: lea eax,[esp+0x24]
L_4492d5: push eax
L_4492d6: call target_449040
L_4492db: mov esi,DWORD PTR [edi+0x184]
L_4492e1: movss xmm2,DWORD PTR [eax]
L_4492e5: movss xmm3,DWORD PTR [eax+0x4]
L_4492ea: mulss xmm2,DWORD PTR [edi+0x30]
L_4492ef: mulss xmm3,DWORD PTR [edi+0x34]
L_4492f4: subss xmm0,xmm2
L_4492f8: movss DWORD PTR [esp+0x14],xmm2
L_4492fe: subss xmm1,xmm3
L_449302: movss DWORD PTR [esp+0x18],xmm3
L_449308: addss xmm4,xmm0
L_44930c: addss xmm5,xmm1
L_449310: movss DWORD PTR [esp+0x24],xmm4
L_449316: mov eax,DWORD PTR [esp+0x24]
L_44931a: movss DWORD PTR [esp+0x28],xmm5
L_449320: mov DWORD PTR [edi+0x28],eax
L_449323: mov eax,DWORD PTR [esp+0x28]
L_449327: mov DWORD PTR [edi+0x2c],eax
L_44932a: cmp esi,DWORD PTR [edi+0x188]
L_449330: je L_449401
L_449336: mov ecx,DWORD PTR [esi]
L_449338: test ecx,ecx
L_44933a: je L_449345
L_44933c: mov eax,DWORD PTR [ecx]
L_44933e: mov eax,DWORD PTR [eax+0x4]
L_449341: inc DWORD PTR [eax+ecx*1+0x4]
L_449345: test ecx,ecx
L_449347: jne L_449356
L_449349: mov DWORD PTR [esp+0x38],0xffffffff
L_449351: jmp L_4493f2
L_449356: mov eax,DWORD PTR [edi+0x38]
L_449359: or DWORD PTR [ecx+0x170],0x2000
L_449363: mov DWORD PTR [ecx+0xb0],eax
L_449369: movss xmm0,DWORD PTR [edi+0x28]
L_44936e: movss xmm1,DWORD PTR [edi+0x2c]
L_449373: addss xmm0,xmm2
L_449377: movss xmm2,DWORD PTR [esi+0x8]
L_44937c: addss xmm1,xmm3
L_449380: movss xmm3,DWORD PTR [esi+0xc]
L_449385: addss xmm2,xmm0
L_449389: movss xmm0,DWORD PTR [ecx+0x68]
L_44938e: addss xmm3,xmm1
L_449392: ucomiss xmm0,xmm2
L_449395: movss DWORD PTR [esp+0x24],xmm2
L_44939b: movss DWORD PTR [esp+0x28],xmm3
L_4493a1: lahf
L_4493a2: test ah,0x44
L_4493a5: jp L_4493b5
L_4493a7: movss xmm0,DWORD PTR [ecx+0x6c]
L_4493ac: ucomiss xmm0,xmm3
L_4493af: lahf
L_4493b0: test ah,0x44
L_4493b3: jnp L_4493bc
L_4493b5: or DWORD PTR [ecx+0x170],0x1
L_4493bc: mov eax,DWORD PTR [esp+0x24]
L_4493c0: mov DWORD PTR [ecx+0x68],eax
L_4493c3: mov eax,DWORD PTR [esp+0x28]
L_4493c7: mov DWORD PTR [ecx+0x6c],eax
L_4493ca: mov DWORD PTR [esp+0x38],0xffffffff
L_4493d2: mov eax,DWORD PTR [ecx]
L_4493d4: mov edx,DWORD PTR [eax+0x4]
L_4493d7: add.s edx,ecx
L_4493d9: dec DWORD PTR [edx+0x4]
L_4493dc: jne L_4493e6
L_4493de: mov eax,DWORD PTR [edx]
L_4493e0: mov.s ecx,edx
L_4493e2: push 0x1
L_4493e4: call DWORD PTR [eax]
L_4493e6: movss xmm3,DWORD PTR [esp+0x18]
L_4493ec: movss xmm2,DWORD PTR [esp+0x14]
L_4493f2: add esi,0x14
L_4493f5: cmp esi,DWORD PTR [edi+0x188]
L_4493fb: jne L_449336
L_449401: mov esi,DWORD PTR [edi+0x178]
L_449407: cmp esi,DWORD PTR [edi+0x17c]
L_44940d: je L_449422
L_44940f: nop
L_449410: mov ecx,DWORD PTR [esi]
L_449412: mov eax,DWORD PTR [ecx]
L_449414: call DWORD PTR [eax+0x74]
L_449417: add esi,0x4
L_44941a: cmp esi,DWORD PTR [edi+0x17c]
L_449420: jne L_449410
L_449422: mov ecx,DWORD PTR [esp+0x30]
L_449426: mov DWORD PTR fs:0x0,ecx
L_44942d: pop ecx
L_44942e: pop edi
L_44942f: pop esi
L_449430: mov.s esp,ebp
L_449432: pop ebp
L_449433: ret
.equ target_41f4a0,0x41f4a0
.equ target_41f4d0,0x41f4d0
.equ target_449040,0x449040
