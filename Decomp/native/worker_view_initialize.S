# Mechanically transcribed reference evidence; not a source or behavioral recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x421e50,0x421fa9); exception metadata, callees and globals remain external.
.intel_syntax noprefix
.code32
.text
.global original_worker_view_initialize
.equ release,0x421e00
.equ narrow_construct,0x418010
.equ construct_parent,0x4571f0
.equ construct_view,0x454790
.equ attach,0x457bb0
original_worker_view_initialize:
 push ebp
 mov.s ebp,esp
 push -1
 push 0x8fdf38
 mov eax,DWORD PTR fs:0
 push eax
 sub esp,8
 push ebx
 push esi
 push edi
 mov eax,DWORD PTR [0xbaabc0]
 xor.s eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov DWORD PTR fs:0,eax
 mov.s ebx,ecx
 call release
 mov edi,DWORD PTR [0x92d4b4]
 push 0x1d4
 call edi
 mov.s esi,eax
 add esp,4
 mov DWORD PTR [ebp-0x10],esi
 mov DWORD PTR [ebp-4],0
 test esi,esi
 je no_parent
 push 1
 push 0
 push 0
 push 4
 push 0x7fffffff
 push ecx
 mov.s ecx,esp
 push 0x999f28
 call narrow_construct
 mov.s ecx,esi
 call construct_parent
 mov.s esi,eax
 jmp parent_ready
no_parent:
 xor.s esi,esi
parent_ready:
 mov DWORD PTR [ebp-4],-1
 mov edx,DWORD PTR [ebx+0x14]
 cmp.s edx,esi
 je parent_set
 test edx,edx
 je parent_clear
 mov eax,DWORD PTR [edx]
 mov ecx,DWORD PTR [eax+4]
 add.s ecx,edx
 dec DWORD PTR [ecx+4]
 jne parent_clear
 mov eax,DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
parent_clear:
 mov DWORD PTR [ebx+0x14],esi
 test esi,esi
 je parent_set
 mov eax,DWORD PTR [esi]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+esi+4]
parent_set:
 push 0xfc
 call edi
 add esp,4
 mov DWORD PTR [ebp-0x14],eax
 mov DWORD PTR [ebp-4],1
 test eax,eax
 je no_view
 push 1
 mov.s ecx,eax
 call construct_view
 mov.s esi,eax
 jmp view_ready
no_view:
 xor.s esi,esi
view_ready:
 mov DWORD PTR [ebp-4],-1
 mov edi,DWORD PTR [ebx+0x14]
 mov edx,DWORD PTR [edi+0x1ac]
 cmp.s edx,esi
 je view_set
 test edx,edx
 je view_clear
 mov eax,DWORD PTR [edx]
 mov ecx,DWORD PTR [eax+4]
 add.s ecx,edx
 dec DWORD PTR [ecx+4]
 jne view_clear
 mov eax,DWORD PTR [ecx]
 push 1
 call DWORD PTR [eax]
view_clear:
 mov DWORD PTR [edi+0x1ac],esi
 test esi,esi
 je view_set
 mov eax,DWORD PTR [esi]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+esi+4]
view_set:
 mov eax,DWORD PTR [ebx+0x14]
 lea esi,[ebx+0x18]
 mov edi,4
 mov DWORD PTR [eax+0x180],4
 mov ecx,DWORD PTR [ebx+0x14]
 mov al,BYTE PTR [ebp+8]
 mov BYTE PTR [ecx+0x1c4],al
 nop
attach_loop:
 mov eax,DWORD PTR [esi]
 test eax,eax
 je attach_next
 mov ecx,DWORD PTR [ebx+0x14]
 push eax
 call attach
attach_next:
 add esi,4
 dec edi
 jne attach_loop
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 mov.s esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
