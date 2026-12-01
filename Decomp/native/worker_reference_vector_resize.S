# Mechanically transcribed reference evidence; no source or behavioral certification.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x457fd0,0x458091); external callees, SEH handler and data remain external.
.intel_syntax noprefix
.code32
.text
.global original_worker_reference_vector_resize
original_worker_reference_vector_resize:
.L457fd0:
 push   ebp
.L457fd1:
 {load} mov    ebp,esp
.L457fd3:
 push   0xffffffff
.L457fd5:
 push   0x900300
.L457fda:
 mov    eax,fs:0x0
.L457fe0:
 push   eax
.L457fe1:
 sub    esp,0x8
.L457fe4:
 push   ebx
.L457fe5:
 push   esi
.L457fe6:
 push   edi
.L457fe7:
 mov    eax,[0xbaabc0]
.L457fec:
 {load} xor    eax,ebp
.L457fee:
 push   eax
.L457fef:
 lea    eax,[ebp-0xc]
.L457ff2:
 mov    fs:0x0,eax
.L457ff8:
 mov    DWORD PTR [ebp-0x10],esp
.L457ffb:
 {load} mov    esi,ecx
.L457ffd:
 mov    DWORD PTR [ebp-0x14],esi
.L458000:
 mov    edx,DWORD PTR [esi+0x4]
.L458003:
 sub    edx,DWORD PTR [esi]
.L458005:
 mov    edi,DWORD PTR [ebp+0x8]
.L458008:
 sar    edx,0x2
.L45800b:
 {load} cmp    edx,edi
.L45800d:
 jbe .L45802b
.L45800f:
 {load} sub    edx,edi
.L458011:
 push   edx
.L458012:
 call target_4580a0
.L458017:
 mov    ecx,DWORD PTR [ebp-0xc]
.L45801a:
 mov    DWORD PTR fs:0x0,ecx
.L458021:
 pop    ecx
.L458022:
 pop    edi
.L458023:
 pop    esi
.L458024:
 pop    ebx
.L458025:
 {load} mov    esp,ebp
.L458027:
 pop    ebp
.L458028:
 ret    0x4
.L45802b:
 jae .L458017
.L45802d:
 {load} mov    eax,edi
.L45802f:
 {load} sub    eax,edx
.L458031:
 push   eax
.L458032:
 call target_43ef50
.L458037:
 mov    DWORD PTR [ebp-0x4],0x0
.L45803e:
 {load} mov    edx,edi
.L458040:
 mov    ecx,DWORD PTR [esi+0x4]
.L458043:
 {load} mov    eax,ecx
.L458045:
 push   DWORD PTR [ebp+0x8]
.L458048:
 sub    eax,DWORD PTR [esi]
.L45804a:
 sar    eax,0x2
.L45804d:
 sub    esp,0x8
.L458050:
 {load} sub    edx,eax
.L458052:
 call target_458100
.L458057:
 mov    ecx,DWORD PTR [esi+0x4]
.L45805a:
 add    esp,0xc
.L45805d:
 {load} mov    eax,ecx
.L45805f:
 sub    eax,DWORD PTR [esi]
.L458061:
 sar    eax,0x2
.L458064:
 {load} sub    edi,eax
.L458066:
 lea    eax,[ecx+edi*4]
.L458069:
 mov    DWORD PTR [esi+0x4],eax
.L45806c:
 mov    ecx,DWORD PTR [ebp-0xc]
.L45806f:
 mov    DWORD PTR fs:0x0,ecx
.L458076:
 pop    ecx
.L458077:
 pop    edi
.L458078:
 pop    esi
.L458079:
 pop    ebx
.L45807a:
 {load} mov    esp,ebp
.L45807c:
 pop    ebp
.L45807d:
 ret    0x4
.L458080:
 mov    ecx,DWORD PTR [ebp-0x14]
.L458083:
 call target_43ed80
.L458088:
 push   0x0
.L45808a:
 push   0x0
.L45808c:
 call target_8f8d5a
.equ target_43ed80,0x43ed80
.equ target_43ef50,0x43ef50
.equ target_4580a0,0x4580a0
.equ target_458100,0x458100
.equ target_8f8d5a,0x8f8d5a
