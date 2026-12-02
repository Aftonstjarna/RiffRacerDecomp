# Mechanically transcribed reference evidence; not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x424a30,0x424b00); constructor of the 0x86c-byte global allocated by 0x52844e.
# Limits: instruction-level reference only; no high-level source or behavioral claim.
# The formatting helper 0x452ca0 and referenced data literals remain external.
.intel_syntax noprefix
.code32
.text
.global original_worker_global_record_construct
.equ format_helper,0x452ca0
original_worker_global_record_construct:
 push esi
 {load} mov esi,ecx
 mov ecx,0x100
 lea edx,[esi+0x10]
 mov DWORD PTR [esi],0xffffffff
 lea eax,[esi+0x46c]
 mov DWORD PTR [esi+0x4],0x0
 mov DWORD PTR [esi+0x8],0xffffffff
 mov DWORD PTR [esi+0xc],0x0
 mov DWORD PTR [esi+0x30],0x0
 mov DWORD PTR [esi+0x34],0x0
 mov DWORD PTR [esi+0x38],0x0
 mov DWORD PTR [esi+0x3c],0x0
 mov DWORD PTR [esi+0x40],0x0
 mov DWORD PTR [esi+0x44],0x0
 mov DWORD PTR [esi+0x48],0x0
 mov DWORD PTR [esi+0x4c],0x0
 mov DWORD PTR [esi+0x50],0x0
 mov DWORD PTR [esi+0x54],0x0
 mov DWORD PTR [esi+0x58],0x0
 mov DWORD PTR [esi+0x5c],0x0
 mov DWORD PTR [esi+0x60],0x0
 mov DWORD PTR [esi+0x64],0x0
 mov DWORD PTR [esi+0x468],0x0
 mov BYTE PTR [edx],0x0
 jmp .L424ad0
.L424acd:
 {disp8} lea ecx,[ecx+0x0]
.L424ad0:
 mov DWORD PTR [eax-0x404],0x0
 lea eax,[eax+0x4]
 mov DWORD PTR [eax-0x4],0x0
 dec ecx
 jne .L424ad0
 push 0x999fb4
 push 0x999914
 push 0x20
 push edx
 call format_helper
 add esp,0x10
 {load} mov eax,esi
 pop esi
 ret
.section .note.GNU-stack,"",@progbits
