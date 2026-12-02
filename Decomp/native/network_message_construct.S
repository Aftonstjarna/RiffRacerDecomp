# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x56c910,0x56c972); network message object constructor.
.intel_syntax noprefix
.code32
.text
.global original_network_message_construct
original_network_message_construct:
 mov DWORD PTR [ecx+0x4],0x9f99d8
 mov.s eax,ecx
 mov BYTE PTR [ecx+0x8],0x1
 mov DWORD PTR [ecx+0xc],0x9ffe24
 mov DWORD PTR [ecx],0xa00eb4
 mov DWORD PTR [ecx+0x4],0xa00ec8
 mov DWORD PTR [ecx+0xc],0xa00ec0
 mov DWORD PTR [ecx+0x10],0x0
 mov DWORD PTR [ecx+0x14],0x0
 mov DWORD PTR [ecx+0x18],0x0
 mov DWORD PTR [ecx+0x1c],0x0
 mov DWORD PTR [ecx+0x20],0x0
 mov DWORD PTR [ecx+0x38],0xf
 mov DWORD PTR [ecx+0x34],0x0
 mov BYTE PTR [ecx+0x24],0x0
 mov BYTE PTR [ecx+0x3c],0x0
 ret
.section .note.GNU-stack,"",@progbits
