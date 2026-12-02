# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x5b57f0,0x5b5835); INT3 padding excluded.
# Closed function: single entry at 0x5b57f0, all branches stay inside.
# Releases an optional callback/record pair held at +0x1c/+0x24/+0x28 and
# returns 0 on success or 0xfffffffe when the record/callback is absent.
# Callback target and allocation ownership remain unresolved.
.intel_syntax noprefix
.code32
.text
.global original_vfs_callback_release_5b57f0
original_vfs_callback_release_5b57f0:
 push esi
 mov.s esi,ecx
 test esi,esi
 je .Lnull
 mov.s eax,DWORD PTR [esi+0x1c]
 test eax,eax
 je .Lnull
 mov.s ecx,DWORD PTR [esi+0x24]
 test ecx,ecx
 je .Lnull
 mov.s eax,DWORD PTR [eax+0x34]
 test eax,eax
 je .Lskip_first
 push eax
 push DWORD PTR [esi+0x28]
 call ecx
 add esp,0x8
.Lskip_first:
 push DWORD PTR [esi+0x1c]
 mov.s eax,DWORD PTR [esi+0x24]
 push DWORD PTR [esi+0x28]
 call eax
 add esp,0x8
 mov DWORD PTR [esi+0x1c],0x0
 xor.s eax,eax
 pop esi
 ret
.Lnull:
 mov eax,0xfffffffe
 pop esi
 ret
.section .note.GNU-stack,"",@progbits
