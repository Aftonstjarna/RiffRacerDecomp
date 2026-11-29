.intel_syntax noprefix
.code32
.text
# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2; VA 0x56ca20.
.equ local_device, 0xbfcd08
.equ active_device, 0xbfcb4c
.global original_cloud_device_select
original_cloud_device_select:
 push ebp
 {load} mov ebp,esp
 {load} xor eax,eax
 cmp BYTE PTR [ebp+0x8],al
 cmovne eax,ecx
 test eax,eax
 je .Llocal
 lea ecx,[eax+0x4]
 mov eax,DWORD PTR [local_device]
 test ecx,ecx
 cmovne eax,ecx
 mov DWORD PTR [active_device],eax
 pop ebp
 ret 0x4
.Llocal:
 mov eax,DWORD PTR [local_device]
 {load} xor ecx,ecx
 test ecx,ecx
 cmovne eax,ecx
 mov DWORD PTR [active_device],eax
 pop ebp
 ret 0x4
.section .note.GNU-stack,"",@progbits
