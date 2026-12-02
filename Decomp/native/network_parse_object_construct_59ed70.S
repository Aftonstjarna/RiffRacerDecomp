# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x59ed70,0x59ede7); INT3 padding excluded.
# Closed function: single entry at 0x59ed70, all branches stay inside, and the
# only direct callee is the already registered realloc helper at 0x426800.
# Constructs an SEH-framed object, installs vtable 0xa05a40, clears three
# pointers at +4..+0xc and reserves a 0x20-element inline buffer.
# Object semantics, the vtable contents and ownership remain unresolved.
.intel_syntax noprefix
.code32
.text
.global original_network_parse_object_construct_59ed70
original_network_parse_object_construct_59ed70:
 push ebp
 mov.s ebp,esp
 push 0xffffffff
 push 0x908923
 mov.s eax,DWORD PTR fs:0x0
 push eax
 push ecx
 push esi
 mov.s eax,DWORD PTR ds:0xbaabc0
 xor.s eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov DWORD PTR fs:0x0,eax
 mov.s esi,ecx
 mov DWORD PTR [ebp-0x10],esi
 mov DWORD PTR [ebp-0x4],0x0
 lea ecx,[esi+0x4]
 mov DWORD PTR [esi],0xa05a40
 mov DWORD PTR [ecx],0x0
 mov DWORD PTR [ecx+0x4],0x0
 mov DWORD PTR [ecx+0x8],0x0
 mov BYTE PTR [ebp-0x4],0x1
 mov.s eax,DWORD PTR [ecx+0x8]
 sub.s eax,DWORD PTR [ecx]
 sar eax,0x2
 cmp eax,0x20
 jae .Lcapacity_ok
 push 0x20
 call 0x426800
.Lcapacity_ok:
 mov.s eax,esi
 mov.s ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0x0,ecx
 pop ecx
 pop esi
 mov.s esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
