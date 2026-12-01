# Mechanically transcribed reference evidence; not semantic or source recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x597fc0,0x59814c); calls original copy and refill helpers; external state remains required.
.intel_syntax noprefix
.code32
.text
.global original_archive_buffered_read
.equ copy_helper,0x8f8d66
.equ refill_helper,0x597e30
original_archive_buffered_read:
 push ebp
 mov.s ebp,esp
 sub esp,0x1c
 push ebx
 push esi
 mov.s eax,ecx
 mov DWORD PTR [ebp-0xc],edx
 push edi
 mov edi,DWORD PTR [ebp+8]
 mov DWORD PTR [ebp-0x10],eax
.loop:
 mov esi,DWORD PTR [eax]
 xor.s ebx,ebx
 mov eax,DWORD PTR [esi+0x68]
 cdq
 mov.s ecx,eax
 mov eax,DWORD PTR [esi+0x28]
 sub eax,DWORD PTR [esi+0x20]
 mov DWORD PTR [ebp+8],eax
 mov eax,DWORD PTR [esi+0x2c]
 sbb eax,DWORD PTR [esi+0x24]
 cmp.s eax,edx
 jb .window
 ja .cap
 cmp DWORD PTR [ebp+8],ecx
 jbe .window
.cap:
 add ecx,DWORD PTR [esi+0x20]
 mov DWORD PTR [esi+0x28],ecx
 adc edx,DWORD PTR [esi+0x24]
 mov DWORD PTR [esi+0x2c],edx
.window:
 mov ecx,DWORD PTR [esi+0x34]
 mov eax,DWORD PTR [esi+0x30]
 cmp ecx,DWORD PTR [esi+0x24]
 jb .remaining
 ja .upper
 cmp eax,DWORD PTR [esi+0x20]
 jb .remaining
.upper:
 cmp ecx,DWORD PTR [esi+0x2c]
 ja .remaining
 jb .copy
 cmp eax,DWORD PTR [esi+0x28]
 jae .remaining
.copy:
 mov ecx,DWORD PTR [esi+0x28]
 mov.s edx,eax
 sub edx,DWORD PTR [esi+0x20]
 sub.s ecx,eax
 mov.s ebx,edi
 cmp.s edi,ecx
 jle .copy_now
 cmp.s ecx,edi
 mov.s ebx,ecx
 cmovg ebx,edi
.copy_now:
 mov eax,DWORD PTR [esi+0x18]
 push ebx
 add.s eax,edx
 push eax
 push DWORD PTR [ebp-0xc]
 call copy_helper
 mov.s eax,ebx
 add esp,0xc
 cdq
 sub.s edi,ebx
 add DWORD PTR [esi+0x30],eax
 adc DWORD PTR [esi+0x34],edx
.remaining:
 test edi,edi
 jle .done
 mov eax,DWORD PTR [esi+0x34]
 mov ecx,DWORD PTR [esi+0x30]
 mov DWORD PTR [ebp-4],eax
 mov DWORD PTR [esi+0x14],eax
 mov eax,DWORD PTR [esi+8]
 mov DWORD PTR [ebp+8],eax
 mov eax,DWORD PTR [esi+0xc]
 mov DWORD PTR [ebp-8],eax
 mov eax,DWORD PTR [esi+0x68]
 cdq
 add.s eax,ecx
 mov DWORD PTR [ebp-0x14],ecx
 mov DWORD PTR [ebp-0x18],eax
 mov eax,DWORD PTR [ebp-4]
 adc.s edx,eax
 mov DWORD PTR [esi+0x10],ecx
 cmp edx,DWORD PTR [ebp-8]
 jb .normal_refill
 ja .end_refill
 mov edx,DWORD PTR [ebp-0x18]
 cmp edx,DWORD PTR [ebp+8]
 jbe .normal_refill
.end_refill:
 mov ecx,DWORD PTR [esi+8]
 sub ecx,DWORD PTR [esi+0x30]
 mov.s eax,ecx
 cdq
 sub DWORD PTR [ebp+8],eax
 mov eax,DWORD PTR [ebp-8]
 sbb.s eax,edx
 mov edx,DWORD PTR [esi+0x18]
 push eax
 push DWORD PTR [ebp+8]
 mov DWORD PTR [ebp-8],eax
 push ecx
 mov ecx,DWORD PTR [ebp-0x10]
 call refill_helper
 mov ecx,DWORD PTR [ebp+8]
 mov DWORD PTR [esi+0x20],ecx
 mov ecx,DWORD PTR [ebp-8]
 jmp .refilled
.normal_refill:
 mov.s edx,ecx
 sub edx,DWORD PTR [esi+0x58]
 mov DWORD PTR [ebp-0x18],edx
 mov.s edx,eax
 sbb edx,DWORD PTR [esi+0x5c]
 cmp DWORD PTR [esi+0x64],0
 mov DWORD PTR [ebp+8],edx
 je .refill
 mov eax,DWORD PTR [esi+0x60]
 cdq
 cmp DWORD PTR [ebp+8],edx
 ja .restore_high
 jb .cached
 cmp DWORD PTR [ebp-0x18],eax
 jae .restore_high
.cached:
 mov ecx,DWORD PTR [esi+0x58]
 mov eax,DWORD PTR [esi+0x5c]
 mov DWORD PTR [ebp-0x14],ecx
 mov DWORD PTR [ebp-4],eax
 jmp .refill
.restore_high:
 mov eax,DWORD PTR [ebp-4]
.refill:
 mov edx,DWORD PTR [esi+0x18]
 push eax
 push ecx
 push DWORD PTR [esi+0x68]
 mov ecx,DWORD PTR [ebp-0x10]
 call refill_helper
 mov ecx,DWORD PTR [ebp-0x14]
 mov DWORD PTR [esi+0x20],ecx
 mov ecx,DWORD PTR [ebp-4]
.refilled:
 add esp,0xc
 mov DWORD PTR [esi+0x24],ecx
 test eax,eax
 js .error
 cdq
 add eax,DWORD PTR [esi+0x20]
 mov DWORD PTR [esi+0x28],eax
 mov eax,DWORD PTR [ebp-0x10]
 adc.s edx,ecx
 add DWORD PTR [ebp-0xc],ebx
 mov DWORD PTR [esi+0x2c],edx
 jmp .loop
.error:
 or eax,-1
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.done:
 pop edi
 pop esi
 mov.s eax,ebx
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
