.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence: Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2,
# VA 0x423b70 through 0x423cf0. Byte identity is not semantic review;
# external calls, exception handler, globals and virtual tables remain dependencies.
.equ base_construct,0x453430
.equ matrix_construct,0x422650
.global original_resource_object_construct
original_resource_object_construct:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x8fe0df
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
 mov [ebp-0x14],edi
 cmp DWORD PTR [ebp+8],0
 mov DWORD PTR [ebp-0x10],0
 je .Lbase_ready
 mov DWORD PTR [edi],0x999f48
 mov DWORD PTR [edi+0x8c],0xba20bc
 mov DWORD PTR [edi+0x90],0
 mov DWORD PTR [ebp-4],0
 mov DWORD PTR [ebp-0x10],1
.Lbase_ready:
 push ecx
 {load} mov ecx,edi
 call base_construct
 mov eax,[edi]
 lea ecx,[edi+0x28]
 mov eax,[eax+4]
 mov DWORD PTR [edi+eax],0x999f54
 mov DWORD PTR [edi+0x18],0
 mov DWORD PTR [edi+0x1c],0
 mov DWORD PTR [edi+0x20],0
 mov DWORD PTR [edi+0x24],-1
 call matrix_construct
 mov DWORD PTR [edi+0x60],0x3f800000
 mov DWORD PTR [edi+0x64],0x3f800000
 mov DWORD PTR [edi+0x68],0x3f800000
 mov DWORD PTR [edi+0x58],0
 mov DWORD PTR [edi+0x5c],0
 mov al,[edi+0x89]
 mov DWORD PTR [edi+0x6c],0
 and al,0xfd
 mov DWORD PTR [edi+0x70],0
 or al,0x3d
 mov [edi+0x89],al
 {load} mov eax,edi
 mov DWORD PTR [edi+0x74],0
 mov DWORD PTR [edi+0x78],0
 mov DWORD PTR [edi+0x7c],0x3f800000
 mov DWORD PTR [edi+0x80],-1
 mov DWORD PTR [edi+0x84],0
 mov BYTE PTR [edi+0x88],0xff
 mov DWORD PTR [edi+4],1
 mov DWORD PTR [edi+0x28],0x3f800000
 mov DWORD PTR [edi+0x2c],0
 mov DWORD PTR [edi+0x30],0
 mov DWORD PTR [edi+0x34],0
 mov DWORD PTR [edi+0x38],0x3f800000
 mov DWORD PTR [edi+0x3c],0
 mov DWORD PTR [edi+0x40],0
 mov DWORD PTR [edi+0x44],0
 mov DWORD PTR [edi+0x48],0x3f800000
 mov DWORD PTR [edi+0x4c],0
 mov DWORD PTR [edi+0x50],0
 mov DWORD PTR [edi+0x54],0
 mov DWORD PTR [edi+8],0x12
 mov ecx,[ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 {load} mov esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
