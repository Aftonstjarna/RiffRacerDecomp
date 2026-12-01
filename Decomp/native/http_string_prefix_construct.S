# Mechanically transcribed reference evidence, not recovered source.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# VA [0x4b2e60,0x4b2f44); calls and exception metadata require original dependencies.
# Callers include 0x5c1819 and 0x5c1a9e; semantic and behavioral validation remains open.
.intel_syntax noprefix
.code32
.text
.global original_http_string_prefix_construct
.equ string_reserve,0x416730
.equ append_range,0x442170
.equ append_substring,0x4420b0
original_http_string_prefix_construct:
 push ebp
 {load} mov ebp,esp
 push -1
 push 0x902e89
 mov eax,fs:0x0
 push eax
 push ecx
 push ebx
 push esi
 push edi
 mov eax,DWORD PTR ds:0xbaabc0
 {load} xor eax,ebp
 push eax
 lea eax,[ebp-0xc]
 mov fs:0x0,eax
 mov DWORD PTR [ebp-0x10],0
 mov esi,DWORD PTR [ebp+0x8]
 mov DWORD PTR [esi+0x14],0xf
 mov DWORD PTR [esi+0x10],0
 mov BYTE PTR [esi],0
 mov edi,DWORD PTR [ebp+0xc]
 mov DWORD PTR [ebp-0x4],0
 mov DWORD PTR [ebp-0x10],1
 cmp BYTE PTR [edi],0
 jne .Lfirst_nonempty
 {load} xor ecx,ecx
 jmp .Lfirst_done
.Lfirst_nonempty:
 {load} mov ecx,edi
 lea edx,[ecx+1]
.Lfirst_loop:
 mov al,BYTE PTR [ecx]
 inc ecx
 test al,al
 jne .Lfirst_loop
 {load} sub ecx,edx
.Lfirst_done:
 mov eax,DWORD PTR [ebp+0x10]
 mov ebx,DWORD PTR [esi+0x10]
 mov eax,DWORD PTR [eax+0x10]
 {load} add eax,ecx
 {load} cmp ebx,eax
 ja .Lreserve_done
 cmp DWORD PTR [esi+0x14],eax
 je .Lreserve_done
 push 1
 push eax
 {load} mov ecx,esi
 call string_reserve
 test al,al
 je .Lreserve_done
 cmp DWORD PTR [esi+0x14],0x10
 mov DWORD PTR [esi+0x10],ebx
 jb .Linline
 mov eax,DWORD PTR [esi]
 jmp .Lterminate
.Linline:
 {load} mov eax,esi
.Lterminate:
 mov BYTE PTR [eax+ebx],0
.Lreserve_done:
 cmp BYTE PTR [edi],0
 jne .Lsecond_nonempty
 {load} xor ecx,ecx
 jmp .Lsecond_done
.Lsecond_nonempty:
 {load} mov ecx,edi
 lea edx,[ecx+1]
 {disp8} lea esp,[esp+0]
.Lsecond_loop:
 mov al,BYTE PTR [ecx]
 inc ecx
 test al,al
 jne .Lsecond_loop
 {load} sub ecx,edx
.Lsecond_done:
 push ecx
 push edi
 {load} mov ecx,esi
 call append_range
 push -1
 push 0
 push DWORD PTR [ebp+0x10]
 {load} mov ecx,esi
 call append_substring
 {load} mov eax,esi
 mov ecx,DWORD PTR [ebp-0xc]
 mov DWORD PTR fs:0x0,ecx
 pop ecx
 pop edi
 pop esi
 pop ebx
 {load} mov esp,ebp
 pop ebp
 ret
