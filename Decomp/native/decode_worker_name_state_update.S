# Mechanically transcribed reference evidence, NOT high-level recovery.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x55c360,0x55c42c); all four returns included, INT3 padding excluded.
# Limits: this is instruction transcription only. It records the null-ECX failure
# return (-1), the capacity check against +0x6d00, the status codes 0xe/-0xb, the
# three external calls and the two optional out-parameters, but does not name the
# object, its fields, or the protocols of 0x55c040/0x55c280/0x55bca0.
.intel_syntax noprefix
.code32
.text
.global original_decode_worker_name_state_update
.equ external_55c040,0x55c040
.equ external_55c280,0x55c280
.equ external_55bca0,0x55bca0
original_decode_worker_name_state_update:
 push ebp
 mov.s ebp,esp
 push esi
 push edi
 mov edi,DWORD PTR [ebp+0xc]
 mov.s esi,ecx
 test edi,edi
 je L_55c374
 mov DWORD PTR [edi],0x0
L_55c374:
 test esi,esi
 jne L_55c37f
 pop edi
 or eax,0xffffffff
 pop esi
 pop ebp
 ret
L_55c37f:
 mov eax,DWORD PTR [esi+0x6ce4]
 cmp eax,DWORD PTR [esi+0x6d00]
 jae L_55c396
 pop edi
 mov eax,0xe
 pop esi
 pop ebp
 ret
L_55c396:
 cmp DWORD PTR [esi+0x6d04],0x0
 mov DWORD PTR [esi+0x6ce0],0x0
 mov DWORD PTR [esi+0x6f6c],0x0
 jne L_55c3c7
L_55c3b3:
 mov.s ecx,esi
 call external_55c040
 test eax,eax
 js L_55c428
 cmp DWORD PTR [esi+0x6d04],0x0
 je L_55c3b3
L_55c3c7:
 cmp DWORD PTR [esi+0x4],0x0
 je L_55c3dd
 pop edi
 mov DWORD PTR [esi+0x4],0x0
 mov eax,0xfffffff5
 pop esi
 pop ebp
 ret
L_55c3dd:
 mov.s ecx,esi
 call external_55c280
 mov eax,DWORD PTR [esi+0x6cd8]
 mov.s ecx,esi
 mov DWORD PTR [esi+0x6d08],0x0
 mov DWORD PTR [esi+0x6d04],0x0
 mov DWORD PTR [esi+0x6cdc],eax
 call external_55bca0
 mov ecx,DWORD PTR [ebp+0x8]
 test ecx,ecx
 je L_55c41a
 mov eax,DWORD PTR [esi+0x6cdc]
 mov DWORD PTR [ecx],eax
L_55c41a:
 test edi,edi
 je L_55c426
 mov eax,DWORD PTR [esi+0x6ce0]
 mov DWORD PTR [edi],eax
L_55c426:
 xor.s eax,eax
L_55c428:
 pop edi
 pop esi
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
