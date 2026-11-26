# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x41c3a0,0x41c46b); instruction-contiguous extent, INT3 padding excluded.
# Resource pointer-vector reallocation: vector<T> length guard and allocation/copy path used by resource-manager insertion. The noreturn tail and 0x41C470 boundary are preserved; the neighbouring function is not included.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x41c3a0..0x41c46b
.intel_syntax noprefix
.code32
.text
.global original_resource_pointer_vector_reallocate
original_resource_pointer_vector_reallocate:
.L41c3a0:
 push   ebp
.L41c3a1:
 {load} mov    ebp,esp
.L41c3a3:
 push   0xffffffff
.L41c3a5:
 push   0x8fd960
.L41c3aa:
 mov    eax,fs:0x0
.L41c3b0:
 push   eax
.L41c3b1:
 sub    esp,0x8
.L41c3b4:
 push   ebx
.L41c3b5:
 push   esi
.L41c3b6:
 push   edi
.L41c3b7:
 mov    eax,[0xbaabc0]
.L41c3bc:
 {load} xor    eax,ebp
.L41c3be:
 push   eax
.L41c3bf:
 lea    eax,[ebp-0xc]
.L41c3c2:
 mov    fs:0x0,eax
.L41c3c8:
 mov    DWORD PTR [ebp-0x10],esp
.L41c3cb:
 {load} mov    edi,ecx
.L41c3cd:
 mov    DWORD PTR [ebp-0x14],edi
.L41c3d0:
 mov    ebx,DWORD PTR [edi+0x4]
.L41c3d3:
 {load} mov    ecx,ebx
.L41c3d5:
 sub    ecx,DWORD PTR [edi]
.L41c3d7:
 mov    esi,DWORD PTR [ebp+0x8]
.L41c3da:
 sar    ecx,0x3
.L41c3dd:
 {load} cmp    ecx,esi
.L41c3df:
 jbe .L41c418
.L41c3e1:
 {load} sub    esi,ecx
.L41c3e3:
 lea    eax,[ebx+esi*8]
.L41c3e6:
 mov    DWORD PTR [ebp+0x8],eax
.L41c3e9:
 {load} mov    esi,eax
.L41c3eb:
 {load} cmp    eax,ebx
.L41c3ed:
 je .L41c401
.L41c3ef:
 nop
.L41c3f0:
 {load} mov    ecx,esi
.L41c3f2:
 call target_426be0
.L41c3f7:
 add    esi,0x8
.L41c3fa:
 {load} cmp    esi,ebx
.L41c3fc:
 jne .L41c3f0
.L41c3fe:
 mov    eax,DWORD PTR [ebp+0x8]
.L41c401:
 mov    DWORD PTR [edi+0x4],eax
.L41c404:
 mov    ecx,DWORD PTR [ebp-0xc]
.L41c407:
 mov    DWORD PTR fs:0x0,ecx
.L41c40e:
 pop    ecx
.L41c40f:
 pop    edi
.L41c410:
 pop    esi
.L41c411:
 pop    ebx
.L41c412:
 {load} mov    esp,ebp
.L41c414:
 pop    ebp
.L41c415:
 ret    0x4
.L41c418:
 jae .L41c404
.L41c41a:
 {load} mov    eax,esi
.L41c41c:
 {load} sub    eax,ecx
.L41c41e:
 {load} mov    ecx,edi
.L41c420:
 push   eax
.L41c421:
 call target_41c4e0
.L41c426:
 mov    DWORD PTR [ebp-0x4],0x0
.L41c42d:
 {load} mov    edx,esi
.L41c42f:
 mov    ecx,DWORD PTR [edi+0x4]
.L41c432:
 {load} mov    eax,ecx
.L41c434:
 push   DWORD PTR [ebp+0x8]
.L41c437:
 sub    eax,DWORD PTR [edi]
.L41c439:
 sar    eax,0x3
.L41c43c:
 sub    esp,0x8
.L41c43f:
 {load} sub    edx,eax
.L41c441:
 call target_41c6d0
.L41c446:
 mov    ecx,DWORD PTR [edi+0x4]
.L41c449:
 add    esp,0xc
.L41c44c:
 {load} mov    eax,ecx
.L41c44e:
 sub    eax,DWORD PTR [edi]
.L41c450:
 sar    eax,0x3
.L41c453:
 {load} sub    esi,eax
.L41c455:
 lea    eax,[ecx+esi*8]
.L41c458:
 jmp .L41c401
.L41c45a:
 mov    ecx,DWORD PTR [ebp-0x14]
.L41c45d:
 call target_4178f0
.L41c462:
 push   0x0
.L41c464:
 push   0x0
.L41c466:
 call target_8f8d5a
.equ target_4178f0,0x4178f0
.equ target_41c4e0,0x41c4e0
.equ target_41c6d0,0x41c6d0
.equ target_426be0,0x426be0
.equ target_8f8d5a,0x8f8d5a
