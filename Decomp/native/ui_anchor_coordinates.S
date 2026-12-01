# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA [0x449040,0x44910a); indirect branch requires the original table at 0x44910c.
.intel_syntax noprefix
.code32
.text
.global original_ui_anchor_coordinates
.equ anchor_table,0x44910c
original_ui_anchor_coordinates:
 push ebp
 mov.s ebp,esp
 mov eax,DWORD PTR [ecx+0x38]
 cmp eax,8
 ja .default
 jmp DWORD PTR [eax*4+anchor_table]
.case1:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f000000
 mov DWORD PTR [eax+4],0
 pop ebp
 ret 4
.case2:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f800000
 mov DWORD PTR [eax+4],0
 pop ebp
 ret 4
.case3:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0
 mov DWORD PTR [eax+4],0x3f000000
 pop ebp
 ret 4
.case4:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f000000
 mov DWORD PTR [eax+4],0x3f000000
 pop ebp
 ret 4
.case5:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f800000
 mov DWORD PTR [eax+4],0x3f000000
 pop ebp
 ret 4
.case6:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0
 mov DWORD PTR [eax+4],0x3f800000
 pop ebp
 ret 4
.case7:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f000000
 mov DWORD PTR [eax+4],0x3f800000
 pop ebp
 ret 4
.case8:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0x3f800000
 mov DWORD PTR [eax+4],0x3f800000
 pop ebp
 ret 4
.default:
 mov eax,DWORD PTR [ebp+8]
 mov DWORD PTR [eax],0
 mov DWORD PTR [eax+4],0
 pop ebp
 ret 4
.section .note.GNU-stack,"",@progbits
