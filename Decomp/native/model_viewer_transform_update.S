.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence: Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2, VA 0x43fc60.
# Byte evidence only; virtual calls, global state and behavior are not validated.
.global original_model_viewer_transform_update
original_model_viewer_transform_update:
 push esi
 {load} mov esi,ecx
 push edi
 push 0
 lea ecx,[esi+0xb8]
 mov eax,DWORD PTR [esi]
 movss xmm0,DWORD PTR [esi+0x6c]
 push 0
 push 1
 mov edi,DWORD PTR [eax+0x1ac]
 mov eax,DWORD PTR [ecx]
 push ecx
 movss DWORD PTR [esp],xmm0
 call DWORD PTR [eax+8]
 movdqu xmm0,XMMWORD PTR [esi+0xbc]
 movdqu XMMWORD PTR [edi+0x44],xmm0
 movdqu xmm0,XMMWORD PTR [esi+0xcc]
 movdqu XMMWORD PTR [edi+0x54],xmm0
 movdqu xmm0,XMMWORD PTR [esi+0xdc]
 movdqu XMMWORD PTR [edi+0x64],xmm0
 cmp BYTE PTR [esi+0x138],0
 jne .Ldone
 movss xmm0,DWORD PTR [edi+0x70]
 sub esp,0x18
 cvtps2pd xmm0,xmm0
 mov eax,DWORD PTR [0xc0d408]
 mov ecx,DWORD PTR [eax]
 movsd QWORD PTR [esp+0x10],xmm0
 movss xmm0,DWORD PTR [edi+0x6c]
 cvtps2pd xmm0,xmm0
 movsd QWORD PTR [esp+8],xmm0
 movss xmm0,DWORD PTR [edi+0x68]
 cvtps2pd xmm0,xmm0
 movsd QWORD PTR [esp],xmm0
 push 0x9f9b34
 push 10
 push 9
 push 2
 push eax
 call DWORD PTR [ecx+0xc0]
 movss xmm0,DWORD PTR [edi+0x64]
 add esp,0x14
 cvtps2pd xmm0,xmm0
 mov eax,DWORD PTR [0xc0d408]
 mov ecx,DWORD PTR [eax]
 movsd QWORD PTR [esp+0x10],xmm0
 movss xmm0,DWORD PTR [edi+0x60]
 cvtps2pd xmm0,xmm0
 movsd QWORD PTR [esp+8],xmm0
 movss xmm0,DWORD PTR [edi+0x5c]
 cvtps2pd xmm0,xmm0
 movsd QWORD PTR [esp],xmm0
 push 0x9f9b4c
 push 10
 push 10
 push 2
 push eax
 call DWORD PTR [ecx+0xc0]
 add esp,0x2c
.Ldone:
 pop edi
 pop esi
 ret
.section .note.GNU-stack,"",@progbits
