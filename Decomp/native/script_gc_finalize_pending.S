# Mechanically transcribed reference evidence, not high-level recovery.
# Source: /original/Game.exe, SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4f1ca0,0x4f1dc7); 295 bytes, followed by 9 int3 pad bytes.
# Limits: instruction transcription only; no source-level or semantic review.
# Detaches objects from the GC finalization list at [state+0x10]+0x30, re-links
# each object, refreshes its color bits from [obj+0x14], looks the metatable up in
# the cache at [[state+0x10]+0xa8], falls back to the sentinel 0x99a41c, and when
# finalizable appends a 16-byte record at [obj+0x8] before calling the registered
# depth-guarded finalizer 0x4f5830. Reached by the thunk-style tail jmp at
# 0x485547 (wrapper 0x485540 passes the GC state as a stack argument).
.intel_syntax noprefix
.code32
.text
.global original_script_gc_finalize_pending
original_script_gc_finalize_pending:
 push ebp
 {load} mov ebp,esp
 sub esp,0x8
 push edi
 {load} mov edi,ecx
 mov DWORD PTR [ebp-0x4],edi
 {load} mov eax,DWORD PTR [edi+0x10]
 cmp DWORD PTR [eax+0x30],0x0
 je .Ldone
 push ebx
 push esi
 jmp .Lloop
 {disp8} lea ecx,[ecx+0x0]
.Lloop:
 {load} mov edx,DWORD PTR [edi+0x10]
 mov DWORD PTR [ebp-0x8],edx
 {load} mov ecx,DWORD PTR [edx+0x30]
 {load} mov edi,DWORD PTR [ecx]
 {load} cmp edi,ecx
 jne .Lunlink_head
 mov DWORD PTR [edx+0x30],0x0
 jmp .Llinked
.Lunlink_head:
 {load} mov eax,DWORD PTR [edi]
 mov DWORD PTR [ecx],eax
.Llinked:
 {load} mov eax,DWORD PTR [edx+0x64]
 {load} mov eax,DWORD PTR [eax]
 mov DWORD PTR [edi],eax
 {load} mov eax,DWORD PTR [edx+0x64]
 mov DWORD PTR [eax],edi
 {load} mov cl,BYTE PTR [edx+0x14]
 {load} mov al,BYTE PTR [edi+0x5]
 and cl,0x3
 and al,0xf8
 {load} or cl,al
 mov BYTE PTR [edi+0x5],cl
 {load} mov esi,DWORD PTR [edi+0x8]
 test esi,esi
 je .Lnext
 test BYTE PTR [esi+0x6],0x4
 jne .Lno_meta
 {load} mov ecx,DWORD PTR [ebp-0x4]
 {load} mov eax,DWORD PTR [ecx+0x10]
 {load} mov cl,BYTE PTR [esi+0x7]
 {load} mov ebx,DWORD PTR [eax+0xa8]
 {load} mov eax,0x1
 shl eax,cl
 dec eax
 and eax,DWORD PTR [ebx+0x8]
 lea ecx,[eax+eax*4]
 {load} mov eax,DWORD PTR [esi+0x10]
 lea eax,[eax+ecx*4]
 {disp8} lea esp,[esp+0x0]
.Lmeta_scan:
 cmp DWORD PTR [eax+0xc],0x4
 jne .Lmeta_next
 cmp DWORD PTR [eax+0x8],ebx
 je .Lmeta_found
.Lmeta_next:
 {load} mov eax,DWORD PTR [eax+0x10]
 test eax,eax
 jne .Lmeta_scan
 {load} mov eax,0x99a41c
.Lmeta_found:
 cmp DWORD PTR [eax+0x4],0x0
 jne .Lmeta_ok
 or BYTE PTR [esi+0x6],0x4
.Lno_meta:
 {load} xor eax,eax
.Lmeta_ok:
 test eax,eax
 je .Lnext
 {load} mov esi,DWORD PTR [edx+0x40]
 {load} mov ecx,DWORD PTR [ebp-0x4]
 push 0x0
 {load} mov bl,BYTE PTR [ecx+0x39]
 mov BYTE PTR [ecx+0x39],0x0
 {load} mov ecx,DWORD PTR [edx+0x44]
 {load} add ecx,ecx
 mov DWORD PTR [edx+0x40],ecx
 {load} mov ecx,DWORD PTR [ebp-0x4]
 {load} mov edx,DWORD PTR [ecx+0x8]
 {load} mov ecx,DWORD PTR [eax]
 mov DWORD PTR [edx],ecx
 {load} mov eax,DWORD PTR [eax+0x4]
 mov DWORD PTR [edx+0x4],eax
 {load} mov eax,DWORD PTR [ebp-0x4]
 {load} mov eax,DWORD PTR [eax+0x8]
 mov DWORD PTR [eax+0x8],edi
 {load} mov edi,DWORD PTR [ebp-0x4]
 {load} mov ecx,edi
 mov DWORD PTR [eax+0xc],0x7
 add DWORD PTR [edi+0x8],0x10
 {load} mov edx,DWORD PTR [edi+0x8]
 add edx,-0x10
 call 0x4f5830
 {load} mov eax,DWORD PTR [ebp-0x8]
 add esp,0x4
 mov BYTE PTR [edi+0x39],bl
 mov DWORD PTR [eax+0x40],esi
 jmp .Lreloop
.Lnext:
 {load} mov edi,DWORD PTR [ebp-0x4]
.Lreloop:
 {load} mov eax,DWORD PTR [edi+0x10]
 cmp DWORD PTR [eax+0x30],0x0
 jne .Lloop
 pop esi
 pop ebx
.Ldone:
 pop edi
 {load} mov esp,ebp
 pop ebp
 ret
.section .note.GNU-stack,"",@progbits
