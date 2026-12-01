; SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
; Fake native leaf with deliberately nonstandard live volatile outputs. The
; probe records them immediately after either the leaf or the actual detour.
.code
bsx_lua_policy_register_leaf PROC
    mov rax, 101h
    mov rcx, 102h
    mov rdx, 103h
    mov r8, 104h
    mov r9, 105h
    mov r10, 106h
    mov r11, 107h
    pcmpeqd xmm0, xmm0
    mov eax, 41000000h ; 8.0f, with sentinel upper lanes
    pinsrd xmm0, eax, 0
    mov rax, 101h
    pcmpeqd xmm1, xmm1
    pcmpeqd xmm2, xmm2
    pcmpeqd xmm3, xmm3
    pcmpeqd xmm4, xmm4
    pcmpeqd xmm5, xmm5
    cmp rax, rax
    ret
bsx_lua_policy_register_leaf ENDP

bsx_lua_policy_register_probe PROC FRAME
    push rbx
    .pushreg rbx
    sub rsp, 20h
    .allocstack 20h
    .endprolog
    mov rbx, r8
    mov rax, rcx
    mov rcx, rdx
    call rax
    mov [rbx], rax
    mov [rbx+8], rcx
    mov [rbx+10h], rdx
    mov [rbx+18h], r8
    mov [rbx+20h], r9
    mov [rbx+28h], r10
    mov [rbx+30h], r11
    movups [rbx+40h], xmm0
    movups [rbx+50h], xmm1
    movups [rbx+60h], xmm2
    movups [rbx+70h], xmm3
    movups [rbx+80h], xmm4
    movups [rbx+90h], xmm5
    pushfq
    pop rax
    mov [rbx+38h], rax
    add rsp, 20h
    pop rbx
    ret
bsx_lua_policy_register_probe ENDP
END
