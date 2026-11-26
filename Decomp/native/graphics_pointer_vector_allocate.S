# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x49c900,0x49ca1c); instruction-contiguous extent, INT3 padding excluded.
# Graphics pointer-vector allocation: operator new/delete and bad_alloc path used during graphics lock initialization.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x49c900..0x49ca1c
.intel_syntax noprefix
.code32
.text
.global original_graphics_pointer_vector_allocate
original_graphics_pointer_vector_allocate:
.L49c900:
 push   ebp
.L49c901:
 {load} mov    ebp,esp
.L49c903:
 push   ecx
.L49c904:
 push   ebx
.L49c905:
 push   esi
.L49c906:
 mov    esi,DWORD PTR [ebp+0x8]
.L49c909:
 {load} xor    ebx,ebx
.L49c90b:
 push   edi
.L49c90c:
 {load} mov    edi,ecx
.L49c90e:
 mov    DWORD PTR [ebp-0x4],edi
.L49c911:
 test   esi,esi
.L49c913:
 je .L49c938
.L49c915:
 cmp    esi,0xfffffff
.L49c91b:
 ja .L49c932
.L49c91d:
 {load} mov    eax,esi
.L49c91f:
 shl    eax,0x4
.L49c922:
 push   eax
.L49c923:
 call   DWORD PTR [0x92d4b4]
.L49c929:
 {load} mov    ebx,eax
.L49c92b:
 add    esp,0x4
.L49c92e:
 test   ebx,ebx
.L49c930:
 jne .L49c938
.L49c932:
 call   DWORD PTR [0x92d164]
.L49c938:
 push   DWORD PTR [ebp+0x8]
.L49c93b:
 mov    edx,DWORD PTR [edi+0x4]
.L49c93e:
 mov    ecx,DWORD PTR [edi]
.L49c940:
 sub    esp,0x8
.L49c943:
 push   ebx
.L49c944:
 call target_49f090
.L49c949:
 mov    eax,DWORD PTR [edi]
.L49c94b:
 add    esp,0x10
.L49c94e:
 mov    edi,DWORD PTR [edi+0x4]
.L49c951:
 {load} sub    edi,eax
.L49c953:
 test   eax,eax
.L49c955:
 je .L49c961
.L49c957:
 push   eax
.L49c958:
 call   DWORD PTR [0x92d4b0]
.L49c95e:
 add    esp,0x4
.L49c961:
 mov    eax,DWORD PTR [ebp-0x4]
.L49c964:
 and    edi,0xfffffff0
.L49c967:
 shl    esi,0x4
.L49c96a:
 {load} add    esi,ebx
.L49c96c:
 {load} add    edi,ebx
.L49c96e:
 mov    DWORD PTR [eax+0x4],edi
.L49c971:
 pop    edi
.L49c972:
 mov    DWORD PTR [eax+0x8],esi
.L49c975:
 pop    esi
.L49c976:
 mov    DWORD PTR [eax],ebx
.L49c978:
 pop    ebx
.L49c979:
 {load} mov    esp,ebp
.L49c97b:
 pop    ebp
.L49c97c:
 ret    0x4
.L49c97f:
 int3
.L49c980:
 push   ebp
.L49c981:
 {load} mov    ebp,esp
.L49c983:
 push   ebx
.L49c984:
 push   esi
.L49c985:
 mov    esi,DWORD PTR [ebp+0x8]
.L49c988:
 {load} mov    ebx,ecx
.L49c98a:
 push   edi
.L49c98b:
 {load} xor    edi,edi
.L49c98d:
 test   esi,esi
.L49c98f:
 je .L49c9b9
.L49c991:
 cmp    esi,0x3c3c3c3
.L49c997:
 ja .L49c9b3
.L49c999:
 {load} mov    eax,esi
.L49c99b:
 shl    eax,0x4
.L49c99e:
 {load} add    eax,esi
.L49c9a0:
 shl    eax,0x2
.L49c9a3:
 push   eax
.L49c9a4:
 call   DWORD PTR [0x92d4b4]
.L49c9aa:
 {load} mov    edi,eax
.L49c9ac:
 add    esp,0x4
.L49c9af:
 test   edi,edi
.L49c9b1:
 jne .L49c9b9
.L49c9b3:
 call   DWORD PTR [0x92d164]
.L49c9b9:
 push   DWORD PTR [ebp+0x8]
.L49c9bc:
 mov    edx,DWORD PTR [ebx+0x4]
.L49c9bf:
 mov    ecx,DWORD PTR [ebx]
.L49c9c1:
 sub    esp,0x8
.L49c9c4:
 push   edi
.L49c9c5:
 call target_49f0c0
.L49c9ca:
 mov    ecx,DWORD PTR [ebx+0x4]
.L49c9cd:
 mov    eax,0x78787879
.L49c9d2:
 sub    ecx,DWORD PTR [ebx]
.L49c9d4:
 add    esp,0x10
.L49c9d7:
 imul   ecx
.L49c9d9:
 mov    eax,DWORD PTR [ebx]
.L49c9db:
 sar    edx,0x5
.L49c9de:
 {load} mov    ecx,edx
.L49c9e0:
 shr    ecx,0x1f
.L49c9e3:
 {load} add    ecx,edx
.L49c9e5:
 mov    DWORD PTR [ebp+0x8],ecx
.L49c9e8:
 test   eax,eax
.L49c9ea:
 je .L49c9f9
.L49c9ec:
 push   eax
.L49c9ed:
 call   DWORD PTR [0x92d4b0]
.L49c9f3:
 mov    ecx,DWORD PTR [ebp+0x8]
.L49c9f6:
 add    esp,0x4
.L49c9f9:
 {load} mov    eax,esi
.L49c9fb:
 mov    DWORD PTR [ebx],edi
.L49c9fd:
 shl    eax,0x4
.L49ca00:
 {load} add    eax,esi
.L49ca02:
 lea    eax,[edi+eax*4]
.L49ca05:
 mov    DWORD PTR [ebx+0x8],eax
.L49ca08:
 {load} mov    eax,ecx
.L49ca0a:
 shl    eax,0x4
.L49ca0d:
 {load} add    eax,ecx
.L49ca0f:
 lea    eax,[edi+eax*4]
.L49ca12:
 pop    edi
.L49ca13:
 pop    esi
.L49ca14:
 mov    DWORD PTR [ebx+0x4],eax
.L49ca17:
 pop    ebx
.L49ca18:
 pop    ebp
.L49ca19:
 ret    0x4
.equ target_49f090,0x49f090
.equ target_49f0c0,0x49f0c0
