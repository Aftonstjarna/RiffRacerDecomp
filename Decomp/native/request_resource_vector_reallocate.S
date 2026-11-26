# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x52c880,0x52c9a2); instruction-contiguous extent, INT3 padding excluded.
# Request resource pointer-vector reallocation: vector<T> length guard with operator new/delete and the original bad_alloc path.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x52c880..0x52c9a2
.intel_syntax noprefix
.code32
.text
.global original_request_resource_vector_reallocate
original_request_resource_vector_reallocate:
.L52c880:
 push   ebp
.L52c881:
 {load} mov    ebp,esp
.L52c883:
 push   ebx
.L52c884:
 push   esi
.L52c885:
 mov    esi,DWORD PTR [ebp+0x8]
.L52c888:
 {load} mov    ebx,ecx
.L52c88a:
 push   edi
.L52c88b:
 {load} xor    edi,edi
.L52c88d:
 test   esi,esi
.L52c88f:
 je .L52c8b5
.L52c891:
 cmp    esi,0x6666666
.L52c897:
 ja .L52c8af
.L52c899:
 lea    eax,[esi+esi*4]
.L52c89c:
 shl    eax,0x3
.L52c89f:
 push   eax
.L52c8a0:
 call   DWORD PTR [0x92d4b4]
.L52c8a6:
 {load} mov    edi,eax
.L52c8a8:
 add    esp,0x4
.L52c8ab:
 test   edi,edi
.L52c8ad:
 jne .L52c8b5
.L52c8af:
 call   DWORD PTR [0x92d164]
.L52c8b5:
 push   DWORD PTR [ebp+0x8]
.L52c8b8:
 mov    edx,DWORD PTR [ebx+0x4]
.L52c8bb:
 mov    ecx,DWORD PTR [ebx]
.L52c8bd:
 sub    esp,0x8
.L52c8c0:
 push   edi
.L52c8c1:
 call target_52c9b0
.L52c8c6:
 mov    ecx,DWORD PTR [ebx+0x4]
.L52c8c9:
 mov    eax,0x66666667
.L52c8ce:
 sub    ecx,DWORD PTR [ebx]
.L52c8d0:
 add    esp,0x10
.L52c8d3:
 imul   ecx
.L52c8d5:
 mov    eax,DWORD PTR [ebx]
.L52c8d7:
 sar    edx,0x4
.L52c8da:
 {load} mov    ecx,edx
.L52c8dc:
 shr    ecx,0x1f
.L52c8df:
 {load} add    ecx,edx
.L52c8e1:
 mov    DWORD PTR [ebp+0x8],ecx
.L52c8e4:
 test   eax,eax
.L52c8e6:
 je .L52c8f5
.L52c8e8:
 push   eax
.L52c8e9:
 call   DWORD PTR [0x92d4b0]
.L52c8ef:
 mov    ecx,DWORD PTR [ebp+0x8]
.L52c8f2:
 add    esp,0x4
.L52c8f5:
 lea    eax,[esi+esi*4]
.L52c8f8:
 mov    DWORD PTR [ebx],edi
.L52c8fa:
 lea    eax,[edi+eax*8]
.L52c8fd:
 mov    DWORD PTR [ebx+0x8],eax
.L52c900:
 lea    eax,[ecx+ecx*4]
.L52c903:
 lea    eax,[edi+eax*8]
.L52c906:
 pop    edi
.L52c907:
 pop    esi
.L52c908:
 mov    DWORD PTR [ebx+0x4],eax
.L52c90b:
 pop    ebx
.L52c90c:
 pop    ebp
.L52c90d:
 ret    0x4
.L52c910:
 push   esi
.L52c911:
 mov    esi,DWORD PTR [ecx+0x4]
.L52c914:
 mov    eax,0x66666667
.L52c919:
 push   edi
.L52c91a:
 mov    edi,DWORD PTR [ecx+0x8]
.L52c91d:
 {load} mov    edx,edi
.L52c91f:
 {load} sub    edx,esi
.L52c921:
 imul   edx
.L52c923:
 sar    edx,0x4
.L52c926:
 {load} mov    eax,edx
.L52c928:
 shr    eax,0x1f
.L52c92b:
 {load} add    eax,edx
.L52c92d:
 cmp    eax,0x1
.L52c930:
 jae .L52c99d
.L52c932:
 sub    esi,DWORD PTR [ecx]
.L52c934:
 mov    eax,0x66666667
.L52c939:
 imul   esi
.L52c93b:
 push   ebx
.L52c93c:
 sar    edx,0x4
.L52c93f:
 mov    ebx,0x6666666
.L52c944:
 {load} mov    esi,edx
.L52c946:
 {load} mov    eax,ebx
.L52c948:
 shr    esi,0x1f
.L52c94b:
 {load} add    esi,edx
.L52c94d:
 {load} sub    eax,esi
.L52c94f:
 cmp    eax,0x1
.L52c952:
 jae .L52c95f
.L52c954:
 push   0x999938
.L52c959:
 call   DWORD PTR [0x92d168]
.L52c95f:
 sub    edi,DWORD PTR [ecx]
.L52c961:
 mov    eax,0x66666667
.L52c966:
 imul   edi
.L52c968:
 inc    esi
.L52c969:
 sar    edx,0x4
.L52c96c:
 {load} mov    eax,edx
.L52c96e:
 shr    eax,0x1f
.L52c971:
 {load} add    eax,edx
.L52c973:
 {load} mov    edx,eax
.L52c975:
 shr    edx,1
.L52c977:
 {load} sub    ebx,edx
.L52c979:
 {load} cmp    ebx,eax
.L52c97b:
 pop    ebx
.L52c97c:
 jae .L52c990
.L52c97e:
 {load} xor    eax,eax
.L52c980:
 {load} cmp    eax,esi
.L52c982:
 cmovb  eax,esi
.L52c985:
 push   eax
.L52c986:
 call .L52c880
.L52c98b:
 pop    edi
.L52c98c:
 pop    esi
.L52c98d:
 ret    0x4
.L52c990:
 {load} add    eax,edx
.L52c992:
 {load} cmp    eax,esi
.L52c994:
 cmovb  eax,esi
.L52c997:
 push   eax
.L52c998:
 call .L52c880
.L52c99d:
 pop    edi
.L52c99e:
 pop    esi
.L52c99f:
 ret    0x4
.equ target_52c9b0,0x52c9b0
