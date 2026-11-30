# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x442880,0x4428e8); excludes padding; external grow helper remains a dependency.
.intel_syntax noprefix
.code32
.text
.global original_resource_record_append
.equ grow_records,0x4428f0
original_resource_record_append:
 push ebp
 mov.s ebp,esp
 push esi
 mov.s esi,ecx
 push edi
 mov edi,DWORD PTR [ebp+8]
 mov eax,DWORD PTR [esi+4]
 cmp.s edi,eax
 jae .external
 mov ecx,DWORD PTR [esi]
 cmp.s ecx,edi
 ja .external
 sub.s edi,ecx
 sar edi,2
 cmp eax,DWORD PTR [esi+8]
 jne .internal_ready
 push ecx
 mov.s ecx,esi
 call grow_records
.internal_ready:
 mov edx,DWORD PTR [esi+4]
 test.s edx,edx
 je .finish
 mov eax,DWORD PTR [esi]
 mov ecx,DWORD PTR [eax+edi*4]
 mov DWORD PTR [edx],ecx
 jmp .retain
.external:
 cmp eax,DWORD PTR [esi+8]
 jne .external_ready
 push ecx
 mov.s ecx,esi
 call grow_records
.external_ready:
 mov eax,DWORD PTR [esi+4]
 test.s eax,eax
 je .finish
 mov ecx,DWORD PTR [edi]
 mov DWORD PTR [eax],ecx
.retain:
 test.s ecx,ecx
 je .finish
 mov eax,DWORD PTR [ecx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+ecx+4]
.finish:
 add DWORD PTR [esi+4],4
 pop edi
 pop esi
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
