# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x44bd30,0x44bdc2); instruction-contiguous extent, INT3 padding excluded.
# Limits: transcription only; control-flow meaning and the 20-byte record layout are not
# certified here. External growth callee 0x44bc30 and IAT slot 0x92d168 stay outside.
.intel_syntax noprefix
.code32
.text
.global original_ui_record20_growth_44bd30
.equ reserve_records,0x44bc30
original_ui_record20_growth_44bd30:
.L44bd30:
 push esi
.L44bd31:
 mov esi,DWORD PTR [ecx+0x4]
.L44bd34:
 mov eax,0x66666667
.L44bd39:
 push edi
.L44bd3a:
 mov edi,DWORD PTR [ecx+0x8]
.L44bd3d:
 mov.s edx,edi
.L44bd3f:
 sub.s edx,esi
.L44bd41:
 imul edx
.L44bd43:
 sar edx,0x3
.L44bd46:
 mov.s eax,edx
.L44bd48:
 shr eax,0x1f
.L44bd4b:
 add.s eax,edx
.L44bd4d:
 cmp eax,0x1
.L44bd50:
 jae .L44bdbd
.L44bd52:
 sub.s esi,DWORD PTR [ecx]
.L44bd54:
 mov eax,0x66666667
.L44bd59:
 imul esi
.L44bd5b:
 push ebx
.L44bd5c:
 sar edx,0x3
.L44bd5f:
 mov ebx,0xccccccc
.L44bd64:
 mov.s esi,edx
.L44bd66:
 mov.s eax,ebx
.L44bd68:
 shr esi,0x1f
.L44bd6b:
 add.s esi,edx
.L44bd6d:
 sub.s eax,esi
.L44bd6f:
 cmp eax,0x1
.L44bd72:
 jae .L44bd7f
.L44bd74:
 push 0x999938
.L44bd79:
 call DWORD PTR ds:0x92d168
.L44bd7f:
 sub.s edi,DWORD PTR [ecx]
.L44bd81:
 mov eax,0x66666667
.L44bd86:
 imul edi
.L44bd88:
 inc esi
.L44bd89:
 sar edx,0x3
.L44bd8c:
 mov.s eax,edx
.L44bd8e:
 shr eax,0x1f
.L44bd91:
 add.s eax,edx
.L44bd93:
 mov.s edx,eax
.L44bd95:
 shr edx,1
.L44bd97:
 sub.s ebx,edx
.L44bd99:
 cmp.s ebx,eax
.L44bd9b:
 pop ebx
.L44bd9c:
 jae .L44bdb0
.L44bd9e:
 xor.s eax,eax
.L44bda0:
 cmp.s eax,esi
.L44bda2:
 cmovb eax,esi
.L44bda5:
 push eax
.L44bda6:
 call reserve_records
.L44bdab:
 pop edi
.L44bdac:
 pop esi
.L44bdad:
 ret 0x4
.L44bdb0:
 add.s eax,edx
.L44bdb2:
 cmp.s eax,esi
.L44bdb4:
 cmovb eax,esi
.L44bdb7:
 push eax
.L44bdb8:
 call reserve_records
.L44bdbd:
 pop edi
.L44bdbe:
 pop esi
.L44bdbf:
 ret 0x4
.section .note.GNU-stack,"",@progbits
