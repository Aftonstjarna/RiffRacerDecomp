.intel_syntax noprefix
.code32
.text
.global original_sprite_record_copy_range
# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x44be90.
# Byte evidence only; semantics and object lifetimes are not validated.
original_sprite_record_copy_range:
 push ebp
 {load} mov ebp,esp
 {load} cmp ecx,edx
 je .Lempty
 push esi
 mov esi,DWORD PTR [ebp+8]
 push edi
 lea edi,[ecx+4]
 nop
.Lloop:
 test esi,esi
 je .Lnext
 mov ecx,DWORD PTR [edi-4]
 mov DWORD PTR [esi],ecx
 test ecx,ecx
 je .Lfields
 mov eax,DWORD PTR [ecx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+ecx+4]
.Lfields:
 mov eax,DWORD PTR [edi]
 mov DWORD PTR [esi+4],eax
 mov eax,DWORD PTR [edi+4]
 mov DWORD PTR [esi+8],eax
 mov eax,DWORD PTR [edi+8]
 mov DWORD PTR [esi+12],eax
 mov al,BYTE PTR [edi+12]
 mov BYTE PTR [esi+16],al
.Lnext:
 add edi,0x14
 add esi,0x14
 lea ecx,[edi-4]
 {load} cmp ecx,edx
 jne .Lloop
 pop edi
 {load} mov eax,esi
 pop esi
 pop ebp
 ret
.Lempty:
 mov eax,DWORD PTR [ebp+8]
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
