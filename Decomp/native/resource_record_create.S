# Mechanically transcribed reference evidence; not semantic recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x4427e0,0x442873); excludes padding and external exception handlers.
.intel_syntax noprefix
.code32
.text
.global original_resource_record_create
.equ allocate_record,0x442bd0
.equ initialize_record,0x442690
.equ append_record,0x442880
original_resource_record_create:
 push ebp
 mov.s ebp,esp
 push -1
 push 0x8ff289
 mov eax,fs:0
 push eax
 push ecx
 push esi
 push edi
 mov eax,DWORD PTR ds:0xbaabc0
 xor.s eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0,eax
 mov.s edi,ecx
 push 0x34
 mov DWORD PTR [ebp-4],0
 mov ecx,0xbbd25c
 push 0x34
 mov DWORD PTR [ebp-0x10],0
 call allocate_record
 test.s eax,eax
 je .null
 push ecx
 mov.s ecx,eax
 call initialize_record
 mov.s ecx,eax
 jmp .store
.null:
 xor.s ecx,ecx
.store:
 mov esi,DWORD PTR [ebp+8]
 mov DWORD PTR [esi],ecx
 test.s ecx,ecx
 je .append
 mov eax,DWORD PTR [ecx]
 mov eax,DWORD PTR [eax+4]
 inc DWORD PTR [eax+ecx+4]
.append:
 mov DWORD PTR [ebp-4],0
 lea ecx,[edi+8]
 push esi
 mov DWORD PTR [ebp-0x10],1
 call append_record
 mov.s eax,esi
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0,ecx
 pop ecx
 pop edi
 pop esi
 mov.s esp,ebp
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
