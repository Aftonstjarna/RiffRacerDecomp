.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence: Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2,
# VA 0x453430 through 0x4534f6. Byte identity is not semantic review;
# the external call, exception handler, globals and vtable remain dependencies.
.equ register_object_chain,0x453580
.global original_resource_base_construct
original_resource_base_construct:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x8ffe6b
 mov eax,fs:0
 push eax
 sub esp,8
 push esi
 push edi
 mov eax,ds:0xbaabc0
 {load} xor eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 {load} mov edi,ecx
 mov [ebp-0x10],edi
 mov DWORD PTR [ebp-0x14],0
 mov eax,[edi]
 mov eax,[eax+4]
 mov DWORD PTR [edi+eax],0x9fa570
 mov DWORD PTR [edi+4],0
 mov DWORD PTR [edi+8],0
 mov DWORD PTR [edi+0xc],0
 mov DWORD PTR [edi+0x10],0
 mov DWORD PTR [ebp-4],1
 push edi
 mov BYTE PTR [edi+0x14],1
 call register_object_chain
 {load} mov eax,edi
 add esp,4
 sub eax,DWORD PTR ds:0xbfcc0c
 shr eax,5
 lea ecx,[eax*2+1]
 cmp ecx,DWORD PTR ds:0xc007b4
 jae .Ldone
 {load} mov edx,ecx
 mov esi,1
 shr edx,5
 {load} mov eax,edx
 shl eax,5
 {load} sub ecx,eax
 mov eax,ds:0xc007b0
 shl esi,cl
 lea ecx,[eax+edx*4]
 {load} mov eax,esi
 not eax
 and DWORD PTR [ecx],eax
 mov eax,ds:0xc007b0
 or DWORD PTR [eax+edx*4],esi
.Ldone:
 {load} mov eax,edi
 mov ecx,[ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
