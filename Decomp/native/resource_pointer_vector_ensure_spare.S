# Mechanically transcribed reference evidence, not source recovery or behavioral certification.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x43ef50,0x43efc3); external error import and tail calls retain original addresses.
.intel_syntax noprefix
.code32
.text
.equ reallocate,0x43ee60
.global original_resource_pointer_vector_ensure_spare
original_resource_pointer_vector_ensure_spare:
 push ebp
 {load} mov ebp,esp
 mov edx,[ecx+8]
 {load} mov eax,edx
 push esi
 mov esi,[ecx+4]
 {load} sub eax,esi
 push edi
 mov edi,[ebp+8]
 sar eax,2
 {load} cmp eax,edi
 jae .Ldone
 sub esi,[ecx]
 push ebx
 mov ebx,0x3fffffff
 sar esi,2
 {load} mov eax,ebx
 {load} sub eax,esi
 {load} cmp eax,edi
 jae .Lcapacity
 push 0x999938
 call DWORD PTR [0x92d168]
.Lcapacity:
 sub edx,[ecx]
 {load} add esi,edi
 sar edx,2
 {load} mov eax,edx
 shr eax,1
 {load} sub ebx,eax
 {load} cmp ebx,edx
 pop ebx
 jae .Lgrow
 {load} xor edx,edx
 {load} cmp edx,esi
 pop edi
 cmovb edx,esi
 pop esi
 mov [ebp+8],edx
 pop ebp
 jmp reallocate
.Lgrow:
 {load} add edx,eax
 {load} cmp edx,esi
 pop edi
 cmovb edx,esi
 pop esi
 mov [ebp+8],edx
 pop ebp
 jmp reallocate
.Ldone:
 pop edi
 pop esi
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
