# Mechanically transcribed reference evidence, NOT high-level recovery.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x55c910,0x55c985); both returns included, INT3 padding excluded.
# Limits: this is instruction transcription only. It does not explain the object
# fields at +0x6ee8/+0x6d50/+0x6eec/+0x6f70, the meaning of the flag bits, or the
# behavior of the external routine at 0x58b720. The two out-parameters are
# written only when their pointers are non-null; a null ECX returns -1.
.intel_syntax noprefix
.code32
.text
.global original_decode_worker_name_buffers
.equ external_58b720,0x58b720
original_decode_worker_name_buffers:
 push ebp
 mov.s ebp,esp
 push ebx
 push esi
 mov.s ebx,edx
 mov.s esi,ecx
 push edi
 test ebx,ebx
 je L_55c924
 mov DWORD PTR [ebx],0x0
L_55c924:
 mov edi,DWORD PTR [ebp+0x8]
 test edi,edi
 je L_55c931
 mov DWORD PTR [edi],0x0
L_55c931:
 test esi,esi
 jne L_55c93d
 pop edi
 pop esi
 or eax,0xffffffff
 pop ebx
 pop ebp
 ret
L_55c93d:
 test BYTE PTR [esi+0x6ee8],0x3
 je L_55c97e
 call external_58b720
 test ebx,ebx
 je L_55c960
 test BYTE PTR [esi+0x6d50],0x2
 je L_55c960
 lea eax,[esi+0x6eec]
 mov DWORD PTR [ebx],eax
L_55c960:
 test edi,edi
 je L_55c96c
 lea eax,[esi+0x6f70]
 mov DWORD PTR [edi],eax
L_55c96c:
 mov eax,DWORD PTR [esi+0x6ee8]
 and eax,0xfffffffe
 or eax,0x2
 mov DWORD PTR [esi+0x6ee8],eax
L_55c97e:
 pop edi
 pop esi
 xor.s eax,eax
 pop ebx
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
