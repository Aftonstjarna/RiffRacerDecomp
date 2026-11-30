.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA 0x44b9a0..0x44ba64. Byte equality is not semantic validation;
# growth helper 0x44bd30 and pointed-to objects remain external dependencies.
.equ growth,0x44bd30
.global original_ui_owned_record_append
original_ui_owned_record_append:
 push ebp
 {load} mov ebp,esp
 push esi
 {load} mov esi,ecx
 push edi
 mov edi,DWORD PTR [ebp+8]
 mov ecx,DWORD PTR [esi+4]
 {load} cmp edi,ecx
 jae outside
 mov eax,DWORD PTR [esi]
 {load} cmp eax,edi
 ja outside
 {load} sub edi,eax
 mov eax,0x66666667
 imul edi
 sar edx,3
 {load} mov edi,edx
 shr edi,0x1f
 {load} add edi,edx
 cmp ecx,DWORD PTR [esi+8]
 jne inside_space
 push ecx
 {load} mov ecx,esi
 call growth
inside_space:
 mov edx,DWORD PTR [esi+4]
 lea edi,[edi+edi*4]
 push ebx
 mov ebx,DWORD PTR [esi]
 test edx,edx
 je inside_end
 mov ecx,DWORD PTR [ebx+edi*4]
 mov DWORD PTR [edx],ecx
 test ecx,ecx
 je inside_copy
 mov eax,DWORD PTR [ecx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+ecx+4]
inside_copy:
 mov eax,DWORD PTR [ebx+edi*4+4]
 mov DWORD PTR [edx+4],eax
 mov eax,DWORD PTR [ebx+edi*4+8]
 mov DWORD PTR [edx+8],eax
 mov eax,DWORD PTR [ebx+edi*4+0xc]
 mov DWORD PTR [edx+0xc],eax
 mov al,BYTE PTR [ebx+edi*4+0x10]
 mov BYTE PTR [edx+0x10],al
inside_end:
 add DWORD PTR [esi+4],0x14
 pop ebx
 pop edi
 pop esi
 pop ebp
 ret 4
outside:
 cmp ecx,DWORD PTR [esi+8]
 jne outside_space
 push ecx
 {load} mov ecx,esi
 call growth
outside_space:
 mov ecx,DWORD PTR [esi+4]
 test ecx,ecx
 je outside_end
 mov edx,DWORD PTR [edi]
 mov DWORD PTR [ecx],edx
 test edx,edx
 je outside_copy
 mov eax,DWORD PTR [edx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+edx+4]
outside_copy:
 mov eax,DWORD PTR [edi+4]
 mov DWORD PTR [ecx+4],eax
 mov eax,DWORD PTR [edi+8]
 mov DWORD PTR [ecx+8],eax
 mov eax,DWORD PTR [edi+0xc]
 mov DWORD PTR [ecx+0xc],eax
 mov al,BYTE PTR [edi+0x10]
 mov BYTE PTR [ecx+0x10],al
outside_end:
 add DWORD PTR [esi+4],0x14
 pop edi
 pop esi
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
