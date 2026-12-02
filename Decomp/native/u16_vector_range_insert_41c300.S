# Mechanically transcribed reference evidence, not high-level recovery.
# Original Game.exe SHA-256: 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2
# Original VA [0x41c300,0x41c397); instruction-contiguous extent, INT3 padding excluded.
# Limits: transcription only; the 16-bit vector layout, insertion semantics and
# exception behavior are not certified. External ensure-spare callee 0x41c470 stays outside.
.intel_syntax noprefix
.code32
.text
.global original_u16_vector_range_insert_41c300
.equ ensure_spare,0x41c470
original_u16_vector_range_insert_41c300:
.L41c300:
 push ebp
.L41c301:
 mov.s ebp,esp
.L41c303:
 push ecx
.L41c304:
 push esi
.L41c305:
 mov esi,DWORD PTR [ebp+0x8]
.L41c308:
 push edi
.L41c309:
 mov.s edi,ecx
.L41c30b:
 mov eax,DWORD PTR [edi+0x4]
.L41c30e:
 mov.s ecx,eax
.L41c310:
 mov edx,DWORD PTR [edi]
.L41c312:
 sub.s ecx,edx
.L41c314:
 sar ecx,1
.L41c316:
 mov DWORD PTR [ebp-0x4],edx
.L41c319:
 cmp.s ecx,esi
.L41c31b:
 jbe .L41c32d
.L41c31d:
 sub.s esi,ecx
.L41c31f:
 lea eax,[eax+esi*2]
.L41c322:
 mov DWORD PTR [edi+0x4],eax
.L41c325:
 pop edi
.L41c326:
 pop esi
.L41c327:
 mov.s esp,ebp
.L41c329:
 pop ebp
.L41c32a:
 ret 0x8
.L41c32d:
 jae .L41c38f
.L41c32f:
 push ebx
.L41c330:
 mov ebx,DWORD PTR [ebp+0xc]
.L41c333:
 cmp.s ebx,eax
.L41c335:
 jae .L41c353
.L41c337:
 cmp.s edx,ebx
.L41c339:
 ja .L41c353
.L41c33b:
 mov.s eax,esi
.L41c33d:
 sub.s eax,ecx
.L41c33f:
 mov.s ecx,edi
.L41c341:
 push eax
.L41c342:
 call ensure_spare
.L41c347:
 sub.s ebx,DWORD PTR [ebp-0x4]
.L41c34a:
 mov eax,DWORD PTR [edi]
.L41c34c:
 sar ebx,1
.L41c34e:
 lea ebx,[eax+ebx*2]
.L41c351:
 jmp .L41c35f
.L41c353:
 mov.s eax,esi
.L41c355:
 sub.s eax,ecx
.L41c357:
 mov.s ecx,edi
.L41c359:
 push eax
.L41c35a:
 call ensure_spare
.L41c35f:
 mov edx,DWORD PTR [edi+0x4]
.L41c362:
 mov.s ecx,esi
.L41c364:
 mov.s eax,edx
.L41c366:
 sub.s eax,DWORD PTR [edi]
.L41c368:
 sar eax,1
.L41c36a:
 sub.s ecx,eax
.L41c36c:
 je .L41c37d
.L41c36e:
 mov.s edi,edi
.L41c370:
 mov ax,WORD PTR [ebx]
.L41c373:
 lea edx,[edx+0x2]
.L41c376:
 mov WORD PTR [edx-0x2],ax
.L41c37a:
 dec ecx
.L41c37b:
 jne .L41c370
.L41c37d:
 mov ecx,DWORD PTR [edi+0x4]
.L41c380:
 mov.s eax,ecx
.L41c382:
 sub.s eax,DWORD PTR [edi]
.L41c384:
 sar eax,1
.L41c386:
 sub.s esi,eax
.L41c388:
 pop ebx
.L41c389:
 lea eax,[ecx+esi*2]
.L41c38c:
 mov DWORD PTR [edi+0x4],eax
.L41c38f:
 pop edi
.L41c390:
 pop esi
.L41c391:
 mov.s esp,ebp
.L41c393:
 pop ebp
.L41c394:
 ret 0x8
.section .note.GNU-stack,"",@progbits
