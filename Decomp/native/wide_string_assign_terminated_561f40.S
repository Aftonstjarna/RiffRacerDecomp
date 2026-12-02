# Mechanically transcribed reference evidence, not high-level recovery.
# Original: Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x561f40,0x561f8d); 77 bytes; INT3 padding 0x561f8d..0x561f8f excluded.
# Fragment SHA-256 c3296dfdaf40cf0cf47b9cdd9bb33eddf049e36e7c290ccb0424576838d805bb
# Closed function: single entry at 0x561f40, all branches internal, one RET exit at
# 0x561f8c. No calls or jumps into the interior were observed.
# Removes unresolved caller dependency target_561f40 in the accepted
# vfs-secondary-loader span. Scans a NUL-terminated UTF-16 source for its terminator,
# then calls the already-registered wide-append-pointer (0x536160) and
# wide-move-construct (0x44f6f0) helpers; returns the destination object.
# Limits: instruction transcription only. The destination object layout and the EDX
# argument role are unverified; no C++ source or behavioral tests are claimed here.
.intel_syntax noprefix
.code32
.text
.global original_wide_string_assign_terminated_561f40
original_wide_string_assign_terminated_561f40:
 push ebp
 {load} mov ebp,esp
 push ecx
 push ebx
 push esi
 mov esi,DWORD PTR [ebp+0x8]
 {load} mov ebx,edx
 push edi
 {load} mov edi,ecx
 mov DWORD PTR [ebp-0x4],0x0
 cmp WORD PTR [esi],0x0
 jne .Lscan
 {load} xor eax,eax
 jmp .Lbuild
.Lscan:
 {load} mov eax,esi
 lea edx,[eax+0x2]
.Lloop:
 mov cx,WORD PTR [eax]
 add eax,0x2
 test cx,cx
 jne .Lloop
 {load} sub eax,edx
 sar eax,1
.Lbuild:
 push eax
 push esi
 {load} mov ecx,ebx
 call wide_append_pointer
 push eax
 {load} mov ecx,edi
 call wide_move_construct
 {load} mov eax,edi
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret
.equ wide_append_pointer,0x536160
.equ wide_move_construct,0x44f6f0
.section .note.GNU-stack,"",@progbits
