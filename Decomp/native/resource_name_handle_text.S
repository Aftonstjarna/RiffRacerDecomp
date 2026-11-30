# Mechanically transcribed reference evidence from Game.exe SHA-256
# 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
# VA [0x418540,0x41856e); alignment excluded. Global pool and string remain external.
# Byte equality establishes instruction transcription only, not behavior validation.
.intel_syntax noprefix
.code32
.text
.global original_resource_name_handle_text
.equ manager_get,0x417420
original_resource_name_handle_text:
 push esi
 mov esi,DWORD PTR [ecx]
 test.s esi,esi
 js invalid
 call manager_get
 mov.s edx,eax
 mov eax,DWORD PTR [edx+4]
 movsx ecx,WORD PTR [eax+esi*2]
 mov eax,DWORD PTR [edx+0x28]
 pop esi
 mov ecx,DWORD PTR [eax+ecx*8]
 mov eax,DWORD PTR [0xbfcb38]
 add eax,4
 add.s eax,ecx
 ret
invalid:
 mov eax,0x9998bc
 pop esi
 ret
.section .note.GNU-stack,"",@progbits
