.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence; semantic behavior not validated.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x43fd90..0x44011f; external dependencies and exception metadata excluded.
.global original_worker_resource_initialize
original_worker_resource_initialize:
L_43fd90: push ebp
L_43fd91: mov.s ebp,esp
L_43fd93: and esp,0xfffffff8
L_43fd96: push 0xffffffff
L_43fd98: push 0x8ff020
L_43fd9d: mov eax,fs:0x0
L_43fda3: push eax
L_43fda4: sub esp,0x58
L_43fda7: mov eax,DWORD PTR [0xbaabc0]
L_43fdac: xor.s eax,esp
L_43fdae: mov DWORD PTR [esp+0x50],eax
L_43fdb2: push ebx
L_43fdb3: push esi
L_43fdb4: push edi
L_43fdb5: mov eax,DWORD PTR [0xbaabc0]
L_43fdba: xor.s eax,esp
L_43fdbc: push eax
L_43fdbd: lea eax,[esp+0x68]
L_43fdc1: mov fs:0x0,eax
L_43fdc7: mov.s esi,ecx
L_43fdc9: mov DWORD PTR [esp+0x14],esi
L_43fdcd: mov eax,DWORD PTR [ebp+0x8]
L_43fdd0: lea ecx,[esp+0x30]
L_43fdd4: push 0xffffffff
L_43fdd6: push 0x0
L_43fdd8: push eax
L_43fdd9: mov DWORD PTR [esp+0x50],0xf
L_43fde1: mov DWORD PTR [esp+0x4c],0x0
L_43fde9: mov BYTE PTR [esp+0x3c],0x0
L_43fdee: call target_415fe0
L_43fdf3: mov DWORD PTR [esp+0x70],0x0
L_43fdfb: mov DWORD PTR [esp+0x2c],0xf
L_43fe03: mov DWORD PTR [esp+0x28],0x0
L_43fe0b: mov BYTE PTR [esp+0x18],0x0
L_43fe10: mov BYTE PTR [esp+0x70],0x1
L_43fe15: mov edi,DWORD PTR [0x92d4b0]
L_43fe1b: jmp L_43fe20
L_43fe1d: {disp8} lea ecx,[ecx+0x0]
L_43fe20: push 0xa
L_43fe22: push 0x0
L_43fe24: push 0x9f9b64
L_43fe29: lea ecx,[esp+0x3c]
L_43fe2d: call target_440b90
L_43fe32: mov.s ebx,eax
L_43fe34: cmp ebx,0xffffffff
L_43fe37: je L_440083
L_43fe3d: mov ecx,DWORD PTR [esp+0x40]
L_43fe41: lea eax,[esp+0x48]
L_43fe45: add ebx,0xa
L_43fe48: sub.s ecx,ebx
L_43fe4a: push ecx
L_43fe4b: push ebx
L_43fe4c: push eax
L_43fe4d: lea ecx,[esp+0x3c]
L_43fe51: call target_440a90
L_43fe56: mov.s esi,eax
L_43fe58: lea eax,[esp+0x18]
L_43fe5c: cmp.s eax,esi
L_43fe5e: je L_43fece
L_43fe60: cmp DWORD PTR [esp+0x2c],0x10
L_43fe65: jb L_43fe70
L_43fe67: push DWORD PTR [esp+0x18]
L_43fe6b: call edi
L_43fe6d: add esp,0x4
L_43fe70: mov DWORD PTR [esp+0x2c],0xf
L_43fe78: mov DWORD PTR [esp+0x28],0x0
L_43fe80: mov BYTE PTR [esp+0x18],0x0
L_43fe85: cmp DWORD PTR [esi+0x14],0x10
L_43fe89: jae L_43fea3
L_43fe8b: mov eax,DWORD PTR [esi+0x10]
L_43fe8e: inc eax
L_43fe8f: je L_43feaf
L_43fe91: push eax
L_43fe92: lea eax,[esp+0x1c]
L_43fe96: push esi
L_43fe97: push eax
L_43fe98: call DWORD PTR [0x92d4a4]
L_43fe9e: add esp,0xc
L_43fea1: jmp L_43feaf
L_43fea3: mov eax,DWORD PTR [esi]
L_43fea5: mov DWORD PTR [esp+0x18],eax
L_43fea9: mov DWORD PTR [esi],0x0
L_43feaf: mov eax,DWORD PTR [esi+0x10]
L_43feb2: mov DWORD PTR [esp+0x28],eax
L_43feb6: mov eax,DWORD PTR [esi+0x14]
L_43feb9: mov DWORD PTR [esp+0x2c],eax
L_43febd: mov DWORD PTR [esi+0x14],0xf
L_43fec4: mov DWORD PTR [esi+0x10],0x0
L_43fecb: mov BYTE PTR [esi],0x0
L_43fece: cmp DWORD PTR [esp+0x5c],0x10
L_43fed3: jb L_43fede
L_43fed5: push DWORD PTR [esp+0x48]
L_43fed9: call edi
L_43fedb: add esp,0x4
L_43fede: push ebx
L_43fedf: push 0x0
L_43fee1: lea ecx,[esp+0x38]
L_43fee5: call target_416660
L_43feea: push 0x5
L_43feec: push 0x0
L_43feee: push 0x9f9b70
L_43fef3: lea ecx,[esp+0x24]
L_43fef7: call target_440b90
L_43fefc: cmp eax,0xffffffff
L_43feff: je L_43ff9e
L_43ff05: push eax
L_43ff06: push 0x0
L_43ff08: lea eax,[esp+0x50]
L_43ff0c: push eax
L_43ff0d: lea ecx,[esp+0x24]
L_43ff11: call target_440a90
L_43ff16: mov.s esi,eax
L_43ff18: lea eax,[esp+0x18]
L_43ff1c: cmp.s eax,esi
L_43ff1e: je L_43ff8e
L_43ff20: cmp DWORD PTR [esp+0x2c],0x10
L_43ff25: jb L_43ff30
L_43ff27: push DWORD PTR [esp+0x18]
L_43ff2b: call edi
L_43ff2d: add esp,0x4
L_43ff30: mov DWORD PTR [esp+0x2c],0xf
L_43ff38: mov DWORD PTR [esp+0x28],0x0
L_43ff40: mov BYTE PTR [esp+0x18],0x0
L_43ff45: cmp DWORD PTR [esi+0x14],0x10
L_43ff49: jae L_43ff63
L_43ff4b: mov eax,DWORD PTR [esi+0x10]
L_43ff4e: inc eax
L_43ff4f: je L_43ff6f
L_43ff51: push eax
L_43ff52: lea eax,[esp+0x1c]
L_43ff56: push esi
L_43ff57: push eax
L_43ff58: call DWORD PTR [0x92d4a4]
L_43ff5e: add esp,0xc
L_43ff61: jmp L_43ff6f
L_43ff63: mov eax,DWORD PTR [esi]
L_43ff65: mov DWORD PTR [esp+0x18],eax
L_43ff69: mov DWORD PTR [esi],0x0
L_43ff6f: mov eax,DWORD PTR [esi+0x10]
L_43ff72: mov DWORD PTR [esp+0x28],eax
L_43ff76: mov eax,DWORD PTR [esi+0x14]
L_43ff79: mov DWORD PTR [esp+0x2c],eax
L_43ff7d: mov DWORD PTR [esi+0x14],0xf
L_43ff84: mov DWORD PTR [esi+0x10],0x0
L_43ff8b: mov BYTE PTR [esi],0x0
L_43ff8e: cmp DWORD PTR [esp+0x5c],0x10
L_43ff93: jb L_43ff9e
L_43ff95: push DWORD PTR [esp+0x48]
L_43ff99: call edi
L_43ff9b: add esp,0x4
L_43ff9e: push 0x5
L_43ffa0: push 0x0
L_43ffa2: push 0x9f9b78
L_43ffa7: lea ecx,[esp+0x24]
L_43ffab: call target_440b90
L_43ffb0: cmp eax,0xffffffff
L_43ffb3: je L_44005e
L_43ffb9: push eax
L_43ffba: push 0x0
L_43ffbc: lea eax,[esp+0x50]
L_43ffc0: push eax
L_43ffc1: lea ecx,[esp+0x24]
L_43ffc5: call target_440a90
L_43ffca: mov.s esi,eax
L_43ffcc: lea eax,[esp+0x18]
L_43ffd0: cmp.s eax,esi
L_43ffd2: je L_440042
L_43ffd4: cmp DWORD PTR [esp+0x2c],0x10
L_43ffd9: jb L_43ffe4
L_43ffdb: push DWORD PTR [esp+0x18]
L_43ffdf: call edi
L_43ffe1: add esp,0x4
L_43ffe4: mov DWORD PTR [esp+0x2c],0xf
L_43ffec: mov DWORD PTR [esp+0x28],0x0
L_43fff4: mov BYTE PTR [esp+0x18],0x0
L_43fff9: cmp DWORD PTR [esi+0x14],0x10
L_43fffd: jae L_440017
L_43ffff: mov eax,DWORD PTR [esi+0x10]
L_440002: inc eax
L_440003: je L_440023
L_440005: push eax
L_440006: lea eax,[esp+0x1c]
L_44000a: push esi
L_44000b: push eax
L_44000c: call DWORD PTR [0x92d4a4]
L_440012: add esp,0xc
L_440015: jmp L_440023
L_440017: mov eax,DWORD PTR [esi]
L_440019: mov DWORD PTR [esp+0x18],eax
L_44001d: mov DWORD PTR [esi],0x0
L_440023: mov eax,DWORD PTR [esi+0x10]
L_440026: mov DWORD PTR [esp+0x28],eax
L_44002a: mov eax,DWORD PTR [esi+0x14]
L_44002d: mov DWORD PTR [esp+0x2c],eax
L_440031: mov DWORD PTR [esi+0x14],0xf
L_440038: mov DWORD PTR [esi+0x10],0x0
L_44003f: mov BYTE PTR [esi],0x0
L_440042: cmp DWORD PTR [esp+0x5c],0x10
L_440047: jb L_440052
L_440049: push DWORD PTR [esp+0x48]
L_44004d: call edi
L_44004f: add esp,0x4
L_440052: mov esi,DWORD PTR [esp+0x14]
L_440056: lea ecx,[esi+0xa0]
L_44005c: jmp L_440068
L_44005e: mov esi,DWORD PTR [esp+0x14]
L_440062: lea ecx,[esi+0x88]
L_440068: lea eax,[esp+0x18]
L_44006c: cmp.s ecx,eax
L_44006e: je L_43fe20
L_440074: push 0xffffffff
L_440076: push 0x0
L_440078: push eax
L_440079: call target_415fe0
L_44007e: jmp L_43fe20
L_440083: mov eax,DWORD PTR [esi+0x98]
L_440089: test eax,eax
L_44008b: jne L_4400a3
L_44008d: cmp DWORD PTR [esi+0xb0],eax
L_440093: jbe L_4400aa
L_440095: lea eax,[esi+0xa0]
L_44009b: lea ecx,[esi+0x88]
L_4400a1: jmp L_4400bc
L_4400a3: cmp DWORD PTR [esi+0xb0],0x0
L_4400aa: jne L_4400ca
L_4400ac: test eax,eax
L_4400ae: je L_4400ca
L_4400b0: lea eax,[esi+0x88]
L_4400b6: lea ecx,[esi+0xa0]
L_4400bc: cmp.s ecx,eax
L_4400be: je L_4400ca
L_4400c0: push 0xffffffff
L_4400c2: push 0x0
L_4400c4: push eax
L_4400c5: call target_415fe0
L_4400ca: cmp DWORD PTR [esp+0x2c],0x10
L_4400cf: jb L_4400da
L_4400d1: push DWORD PTR [esp+0x18]
L_4400d5: call edi
L_4400d7: add esp,0x4
L_4400da: cmp DWORD PTR [esp+0x44],0x10
L_4400df: mov DWORD PTR [esp+0x2c],0xf
L_4400e7: mov DWORD PTR [esp+0x28],0x0
L_4400ef: mov BYTE PTR [esp+0x18],0x0
L_4400f4: jb L_4400ff
L_4400f6: push DWORD PTR [esp+0x30]
L_4400fa: call edi
L_4400fc: add esp,0x4
L_4400ff: mov ecx,DWORD PTR [esp+0x68]
L_440103: mov DWORD PTR fs:0x0,ecx
L_44010a: pop ecx
L_44010b: pop edi
L_44010c: pop esi
L_44010d: pop ebx
L_44010e: mov ecx,DWORD PTR [esp+0x50]
L_440112: xor.s ecx,esp
L_440114: call target_8f8958
L_440119: mov.s esp,ebp
L_44011b: pop ebp
L_44011c: ret 0x4
.equ target_415fe0,0x415fe0
.equ target_440b90,0x440b90
.equ target_440a90,0x440a90
.equ target_416660,0x416660
.equ target_8f8958,0x8f8958
