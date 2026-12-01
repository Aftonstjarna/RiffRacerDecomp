# Mechanically transcribed reference evidence, not high-level recovery.
# Game.exe SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x4533a0,0x4533f7); instruction-contiguous extent, INT3 padding excluded.
# Resource instance destructor cleanup reached from the deleting-destructor thunk at
# 0x453310 with ECX pointing at the base subobject. It installs the two base vtables,
# releases the recorded slot when nonnegative, clears the slot index and writes the
# next base vtable. Callees, vtables, global manager and deallocator stay external.
.intel_syntax noprefix
.code32
.text
.global original_resource_instance_destructor
original_resource_instance_destructor:
.L4533a0:
 mov eax,DWORD PTR [ecx+0x4]
.L4533a3:
 push esi
.L4533a4:
 push edi
.L4533a5:
 lea edi,[ecx+0x14]
.L4533a8:
 mov DWORD PTR [edi-0x14],0x9fa558
.L4533af:
 mov eax,DWORD PTR [eax+0x4]
.L4533b2:
 mov DWORD PTR [eax+edi*1-0x10],0x9fa50c
.L4533ba:
 mov esi,DWORD PTR [edi-0xc]
.L4533bd:
 test esi,esi
.L4533bf:
 js .L4533ee
.L4533c1:
 call 0x4171e0
.L4533c6:
 mov ecx,DWORD PTR [eax+0x4]
.L4533c9:
 mov eax,DWORD PTR [eax+0x28]
.L4533cc:
 movsx ecx,WORD PTR [ecx+esi*2]
.L4533d0:
 dec DWORD PTR [eax+ecx*8+0x4]
.L4533d4:
 jne .L4533e7
.L4533d6:
 mov esi,DWORD PTR [edi-0xc]
.L4533d9:
 call 0x4171e0
.L4533de:
 push esi
.L4533df:
 lea ecx,[eax+0x4]
.L4533e2:
 call 0x41c090
.L4533e7:
 mov DWORD PTR [edi-0xc],0xffffffff
.L4533ee:
 mov DWORD PTR [edi],0xba20bc
.L4533f4:
 pop edi
.L4533f5:
 pop esi
.L4533f6:
 ret
.section .note.GNU-stack,"",@progbits
