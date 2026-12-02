# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x598ba0,0x598bf6); INT3 padding after the final ret is excluded.
# Closed function: one direct-call entry at 0x598ba0, all branches stay inside.
# Calls import slot 0x92d3a4 and original helper 0x5b57f0; object field meaning,
# ownership and the exact allocation implementation remain unresolved.
.intel_syntax noprefix
.code32
.text
.global original_vfs_record_storage_release
.equ helper_5b57f0,0x5b57f0
original_vfs_record_storage_release:
 push edi
 mov.s edi,ecx
 test edi,edi
 jne .Llive
 lea eax,[ecx-0x66]
 pop edi
 ret
.Llive:
 push esi
 mov esi,DWORD PTR [edi+0x58]
 test esi,esi
 jne .Lrelease
 lea eax,[esi-0x66]
 pop esi
 pop edi
 ret
.Lrelease:
 push DWORD PTR [esi]
 call DWORD PTR ds:0x92d3a4
 add esp,0x4
 mov DWORD PTR [esi],0x0
 cmp DWORD PTR [esi+0x48],0x0
 je .Lclear
 lea ecx,[esi+0x4]
 call helper_5b57f0
.Lclear:
 push esi
 mov DWORD PTR [esi+0x48],0x0
 call DWORD PTR ds:0x92d3a4
 add esp,0x4
 mov DWORD PTR [edi+0x58],0x0
 xor.s eax,eax
 pop esi
 pop edi
 ret
.section .note.GNU-stack,"",@progbits
