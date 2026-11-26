# Reviewed symbolic assembly reference evidence; not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Complete VA [0x576e80,0x576edd); instruction-contiguous extent, INT3 padding excluded.
# HTTP request header append: measures the source string and appends it to the request buffer used by request construction.
# Derived from original instructions; reference-assembly evidence only, no matching-source credit.
# UNREVIEWED generated draft: inspect control flow and verify rebuilt bytes.
# Original VA range 0x576e80..0x576edd
.intel_syntax noprefix
.code32
.text
.global original_http_request_header_append
original_http_request_header_append:
.L576e80:
 push   ebp
.L576e81:
 {load} mov    ebp,esp
.L576e83:
 push   ecx
.L576e84:
 mov    eax,DWORD PTR [edx+0x14]
.L576e87:
 sub    eax,DWORD PTR [edx+0x10]
.L576e8a:
 push   esi
.L576e8b:
 {load} mov    esi,ecx
.L576e8d:
 mov    DWORD PTR [ebp-0x4],0x0
.L576e94:
 mov    ecx,DWORD PTR [ebp+0x8]
.L576e97:
 cmp    DWORD PTR [ecx+0x10],eax
.L576e9a:
 jbe .L576ec2
.L576e9c:
 mov    eax,DWORD PTR [ecx+0x14]
.L576e9f:
 sub    eax,DWORD PTR [ecx+0x10]
.L576ea2:
 cmp    eax,DWORD PTR [edx+0x10]
.L576ea5:
 jb .L576ec2
.L576ea7:
 push   0xffffffff
.L576ea9:
 push   0x0
.L576eab:
 push   edx
.L576eac:
 push   0x0
.L576eae:
 call target_47ac40
.L576eb3:
 push   eax
.L576eb4:
 {load} mov    ecx,esi
.L576eb6:
 call target_416af0
.L576ebb:
 {load} mov    eax,esi
.L576ebd:
 pop    esi
.L576ebe:
 {load} mov    esp,ebp
.L576ec0:
 pop    ebp
.L576ec1:
 ret
.L576ec2:
 push   0xffffffff
.L576ec4:
 push   0x0
.L576ec6:
 push   ecx
.L576ec7:
 {load} mov    ecx,edx
.L576ec9:
 call target_4420b0
.L576ece:
 push   eax
.L576ecf:
 {load} mov    ecx,esi
.L576ed1:
 call target_416af0
.L576ed6:
 {load} mov    eax,esi
.L576ed8:
 pop    esi
.L576ed9:
 {load} mov    esp,ebp
.L576edb:
 pop    ebp
.L576edc:
 ret
.equ target_416af0,0x416af0
.equ target_4420b0,0x4420b0
.equ target_47ac40,0x47ac40
