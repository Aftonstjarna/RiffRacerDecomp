# Mechanically transcribed reference evidence; not high-level recovered source.
# Original: Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original span VA 0x48a350..0x48a37b (43 bytes), sha256 b5ff9919e4389c499a135bedf64de5e306dca8e4b996dcc7b3c2dca00ff442d5
# Complete instruction-contiguous extent; single return, INT3 padding at 0x48a37b excluded.
# Entries: 0x48a350 only. Called from the accepted archive-member-clone reference at
# 0x48a2a2 (its .equ target_48a350) and from 0x49ad89; no interior branch entries.
# Copy helper for an 8-byte-stride element range: copies two dwords per element from
# [esi] to [eax] while esi != edx, skipping the store when the destination is null.
# Restrictions: ecx = range begin, edx = range end, [ebp+8] = destination base.
# Limits: instruction transcription only. The two-dword element layout is inferred
# from the copied widths, not from a recovered type; behaviour untested.
.intel_syntax noprefix
.code32
.text
.global original_archive_member_copy_range_48a350
original_archive_member_copy_range_48a350:
 push ebp
 {load} mov ebp,esp
 mov eax,DWORD PTR [ebp+0x8]
 push esi
 {load} mov esi,ecx
 {load} cmp esi,edx
 je .Lcopy_done
 {disp8} lea ecx,[ecx+0x0]
.Lcopy_loop:
 test eax,eax
 je .Lskip_store
 mov ecx,DWORD PTR [esi]
 mov DWORD PTR [eax],ecx
 mov ecx,DWORD PTR [esi+0x4]
 mov DWORD PTR [eax+0x4],ecx
.Lskip_store:
 add esi,0x8
 add eax,0x8
 {load} cmp esi,edx
 jne .Lcopy_loop
.Lcopy_done:
 pop esi
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
