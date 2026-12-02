# Mechanically transcribed reference evidence, NOT high-level recovery.
# Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4f2700,0x4f279d); INT3 padding and next function excluded.
# Closed function: entered only at 0x4f2700 by seven direct calls; every
# internal branch stays in range. Calls two already-registered helpers at
# 0x4f4ef0 and 0x4f5830. This is instruction transcription only; the C++
# meaning, argument names and object layout are not established here.
.intel_syntax noprefix
.code32
.text
.global original_script_concat_append_block
original_script_concat_append_block:
 push ebp
 mov.s ebp,esp
 and esp,0xfffffff8
 push ecx
 push ebx
 mov.s ebx,ecx
 mov.s eax,edx
 mov ecx,DWORD PTR [ebp+0xc]
 push esi
 mov esi,DWORD PTR [ebp+0x8]
 sub eax,DWORD PTR [ebx+0x20]
 mov DWORD PTR [esp+0x8],eax
 push edi
 mov edi,DWORD PTR [ebx+0x8]
 mov eax,DWORD PTR [esi]
 mov DWORD PTR [edi],eax
 mov eax,DWORD PTR [esi+0x4]
 mov DWORD PTR [edi+0x4],eax
 mov edx,DWORD PTR [ebx+0x8]
 mov eax,DWORD PTR [ecx]
 mov DWORD PTR [edx+0x8],eax
 mov eax,DWORD PTR [ecx+0x4]
 mov ecx,DWORD PTR [ebp+0x10]
 mov DWORD PTR [edx+0xc],eax
 mov edx,DWORD PTR [ebx+0x8]
 mov eax,DWORD PTR [ecx]
 mov DWORD PTR [edx+0x10],eax
 mov eax,DWORD PTR [ecx+0x4]
 mov DWORD PTR [edx+0x14],eax
 mov eax,DWORD PTR [ebx+0x1c]
 sub eax,DWORD PTR [ebx+0x8]
 cmp eax,0x18
 jg .Lstore
 mov edx,DWORD PTR [ebx+0x2c]
 mov.s ecx,ebx
 cmp edx,0x3
 jl .Lsmall
 add.s edx,edx
 jmp .Lgrow
.Lsmall:
 add edx,0x3
.Lgrow:
 call 0x4f4ef0
.Lstore:
 add DWORD PTR [ebx+0x8],0x18
 mov.s ecx,ebx
 mov edx,DWORD PTR [ebx+0x8]
 push 0x1
 add edx,0xffffffe8
 call 0x4f5830
 add DWORD PTR [ebx+0x8],0xfffffff8
 add esp,0x4
 mov edx,DWORD PTR [ebx+0x8]
 mov ecx,DWORD PTR [ebx+0x20]
 add ecx,DWORD PTR [esp+0xc]
 pop edi
 mov eax,DWORD PTR [edx]
 pop esi
 mov DWORD PTR [ecx],eax
 mov eax,DWORD PTR [edx+0x4]
 mov DWORD PTR [ecx+0x4],eax
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
