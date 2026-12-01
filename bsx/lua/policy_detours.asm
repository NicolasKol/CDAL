; SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
; Getter callers keep R11 live on all five checked builds. Preserve the native
; chain's volatile register/flag outputs, not just the Win64 nonvolatile set.
; Only XMM0's low float may change. One RCX argument, no stack arguments.
EXTERN bsx_lua_rain_next:QWORD
EXTERN bsx_lua_snow_next:QWORD
EXTERN bsx_lua_dust_next:QWORD
EXTERN bsx_lua_precipitation_after:PROC
.code
PRECIPITATION_DETOUR MACRO symbol, next_link, is_snow
symbol PROC FRAME
    push rbp
    .pushreg rbp
    sub rsp, 0D0h
    .allocstack 0D0h
    lea rbp, [rsp+0D0h]
    .setframe rbp, 0D0h
    .endprolog
    mov [rsp+20h], rcx
    call QWORD PTR [next_link]
    mov [rsp+28h], rax
    mov [rsp+30h], rcx
    mov [rsp+38h], rdx
    mov [rsp+40h], r8
    mov [rsp+48h], r9
    mov [rsp+50h], r10
    mov [rsp+58h], r11
    movups [rsp+60h], xmm0
    movups [rsp+70h], xmm1
    movups [rsp+80h], xmm2
    movups [rsp+90h], xmm3
    movups [rsp+0A0h], xmm4
    movups [rsp+0B0h], xmm5
    pushfq
    pop rax
    mov [rsp+0C0h], rax
    mov rcx, [rsp+20h]
    movss xmm1, DWORD PTR [rsp+60h]
    mov r8d, is_snow
    call bsx_lua_precipitation_after
    movss DWORD PTR [rsp+60h], xmm0
    movups xmm0, [rsp+60h]
    movups xmm1, [rsp+70h]
    movups xmm2, [rsp+80h]
    movups xmm3, [rsp+90h]
    movups xmm4, [rsp+0A0h]
    movups xmm5, [rsp+0B0h]
    mov rcx, [rsp+30h]
    mov rdx, [rsp+38h]
    mov r8, [rsp+40h]
    mov r9, [rsp+48h]
    mov r10, [rsp+50h]
    mov r11, [rsp+58h]
    push QWORD PTR [rsp+0C0h]
    popfq
    mov rax, [rsp+28h]
    lea rsp, [rbp]
    pop rbp
    ret
symbol ENDP
ENDM
PRECIPITATION_DETOUR bsx_lua_rain_detour, bsx_lua_rain_next, 0
PRECIPITATION_DETOUR bsx_lua_snow_detour, bsx_lua_snow_next, 1
PRECIPITATION_DETOUR bsx_lua_dust_detour, bsx_lua_dust_next, 2
END
