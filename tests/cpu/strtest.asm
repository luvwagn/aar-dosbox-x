; STRTEST.COM: REP MOVS and REP STOS, and SCAS and CMPS alone and with REPE
; and REPNE, of every size, with 16-bit and 32-bit index registers, both
; directions, overlapping and not, across page ends and across the 64K wrap. The parameters come from a fixed pseudo-random series;
; a checksum of the whole work segment and of the registers and flags after
; every case
; is printed at the end, so two processor cores can be compared.
;   nasm -f bin -o STRTEST.COM strtest.asm
        cpu 386
        org 100h
CASES   equ 960

start:  mov ax, cs
        add ax, 1000h
        mov [workseg], ax
        mov word [caseno], 0
next:   test word [caseno], 15
        jnz nofill
        call fill
nofill: call params
        call docase
        call checksum
        inc word [caseno]
        cmp word [caseno], CASES
        jb next
        mov eax, [sum]
        call hex32
        mov dx, tail
        mov ah, 9
        int 21h
        mov ax, 4c00h
        int 21h

; the series: seed = seed*1103515245+12345, returns the high word in ax
rnd:    mov eax, [seed]
        imul eax, eax, 1103515245
        add eax, 12345
        mov [seed], eax
        shr eax, 16
        ret

fill:   push es
        mov es, [workseg]
        xor di, di
.l:     call rnd
        mov [es:di], ax
        add di, 2
        jnz .l
        pop es
        ret

; picks op (0..5: movsb movsw movsd stosb stosw stosd, then scas and cmps),
; address size,
; direction, count, source and target
params: call rnd
        xor dx, dx
        mov bx, 18              ; 6..11 scas/cmps with REPE, 12..17 with REPNE
        div bx                  ; (one in eight of those without a prefix)
        mov [op], dl
        call rnd
        and al, 7
        mov [norep], al
        call rnd
        and al, 1
        mov [fromdst], al
        call rnd
        and al, 1
        mov [addr32], al
        call rnd
        and al, 3               ; one in four goes down
        cmp al, 1
        sbb al, al
        and al, 1
        mov [down], al
        call rnd
        and ax, 15
        mov bx, ax
        add bx, bx
        mov ax, [counts+bx]
        mov [cnt], ax
        call rnd
        and ax, 3fffh
        add ax, 2000h           ; source 2000h..5FFFh
        mov [src], ax
        call rnd
        and ax, 31
        mov bx, ax
        add bx, bx
        mov ax, [deltas+bx]
        add ax, [src]
        and ax, 3fffh           ; the target, too, in 2000h..5FFFh: no case
        add ax, 2000h           ; leaves the segment at either end
        mov [dst], ax
        ; every eighth case with 16-bit registers runs into the 64K wrap
        mov ax, [caseno]
        and ax, 7
        cmp ax, 7
        jne .done
        cmp byte [addr32], 0
        jne .done
        call rnd
        and ax, 3fh
        cmp byte [down], 0
        jne .low
        add ax, 0ffa0h          ; going up from just below 64K
        jmp .set
.low:   nop                     ; going down from just above 0
.set:   and ax, 0fffch          ; no element may lie across the wrap itself: the
        mov [dst], ax           ; normal core raises the segment limit fault then
        xor ax, 5a4h
        mov [src], ax
        cmp word [cnt], 80h
        jbe .done
        mov word [cnt], 80h
.done:  ret

docase: push ds
        push es
        cld
        cmp byte [down], 0
        je .dir
        std
.dir:   movzx ecx, word [cnt]
        movzx esi, word [src]
        movzx edi, word [dst]
        mov eax, [seed]
        mov bl, [op]
        mov bh, [addr32]
        mov dl, [norep]
        mov dh, [fromdst]
        mov bp, [workseg]
        mov es, bp
        mov ds, bp
        cmp bl, 6
        jae compare
        cmp bh, 0
        jne .a32
        cmp bl, 0
        jne .n1
        rep movsb
        jmp .end
.n1:    cmp bl, 1
        jne .n2
        rep movsw
        jmp .end
.n2:    cmp bl, 2
        jne .n3
        rep movsd
        jmp .end
.n3:    cmp bl, 3
        jne .n4
        rep stosb
        jmp .end
.n4:    cmp bl, 4
        jne .n5
        rep stosw
        jmp .end
.n5:    rep stosd
        jmp .end
.a32:   cmp bl, 0
        jne .m1
        a32 rep movsb
        jmp .end
.m1:    cmp bl, 1
        jne .m2
        a32 rep movsw
        jmp .end
.m2:    cmp bl, 2
        jne .m3
        a32 rep movsd
        jmp .end
.m3:    cmp bl, 3
        jne .m4
        a32 rep stosb
        jmp .end
.m4:    cmp bl, 4
        jne .m5
        a32 rep stosw
        jmp .end
.m5:    a32 rep stosd
.end:   pushf
        cld
        pop bx
        pop es
        pop ds
        and bx, 8d5h
        mov [after_fl], bx
        mov [after_si], esi
        mov [after_di], edi
        mov [after_cx], ecx
        ret

; scas and cmps: half the scans look for what is at the target
compare:
        cmp dh, 0
        je .own
        mov eax, [di]
.own:   sub bl, 6               ; 0..5 REPE, 6..11 REPNE: scasb scasw scasd cmpsb cmpsw cmpsd
        cmp bh, 0
        jne .n0
        cmp bl, 0
        jne .n0
        cmp dl, 0
        je .p0
        repe scasb
        jmp docase.end
.p0:   scasb
        jmp docase.end
.n0:
        cmp bh, 0
        jne .n1
        cmp bl, 1
        jne .n1
        cmp dl, 0
        je .p1
        repe scasw
        jmp docase.end
.p1:   scasw
        jmp docase.end
.n1:
        cmp bh, 0
        jne .n2
        cmp bl, 2
        jne .n2
        cmp dl, 0
        je .p2
        repe scasd
        jmp docase.end
.p2:   scasd
        jmp docase.end
.n2:
        cmp bh, 0
        jne .n3
        cmp bl, 3
        jne .n3
        cmp dl, 0
        je .p3
        repe cmpsb
        jmp docase.end
.p3:   cmpsb
        jmp docase.end
.n3:
        cmp bh, 0
        jne .n4
        cmp bl, 4
        jne .n4
        cmp dl, 0
        je .p4
        repe cmpsw
        jmp docase.end
.p4:   cmpsw
        jmp docase.end
.n4:
        cmp bh, 0
        jne .n5
        cmp bl, 5
        jne .n5
        cmp dl, 0
        je .p5
        repe cmpsd
        jmp docase.end
.p5:   cmpsd
        jmp docase.end
.n5:
        cmp bh, 0
        jne .n6
        cmp bl, 6
        jne .n6
        cmp dl, 0
        je .p6
        repne scasb
        jmp docase.end
.p6:   scasb
        jmp docase.end
.n6:
        cmp bh, 0
        jne .n7
        cmp bl, 7
        jne .n7
        cmp dl, 0
        je .p7
        repne scasw
        jmp docase.end
.p7:   scasw
        jmp docase.end
.n7:
        cmp bh, 0
        jne .n8
        cmp bl, 8
        jne .n8
        cmp dl, 0
        je .p8
        repne scasd
        jmp docase.end
.p8:   scasd
        jmp docase.end
.n8:
        cmp bh, 0
        jne .n9
        cmp bl, 9
        jne .n9
        cmp dl, 0
        je .p9
        repne cmpsb
        jmp docase.end
.p9:   cmpsb
        jmp docase.end
.n9:
        cmp bh, 0
        jne .n10
        cmp bl, 10
        jne .n10
        cmp dl, 0
        je .p10
        repne cmpsw
        jmp docase.end
.p10:   cmpsw
        jmp docase.end
.n10:
        cmp bh, 0
        jne .n11
        cmp bl, 11
        jne .n11
        cmp dl, 0
        je .p11
        repne cmpsd
        jmp docase.end
.p11:   cmpsd
        jmp docase.end
.n11:
        cmp bh, 1
        jne .n12
        cmp bl, 0
        jne .n12
        cmp dl, 0
        je .p12
        a32 repe scasb
        jmp docase.end
.p12:   a32 scasb
        jmp docase.end
.n12:
        cmp bh, 1
        jne .n13
        cmp bl, 1
        jne .n13
        cmp dl, 0
        je .p13
        a32 repe scasw
        jmp docase.end
.p13:   a32 scasw
        jmp docase.end
.n13:
        cmp bh, 1
        jne .n14
        cmp bl, 2
        jne .n14
        cmp dl, 0
        je .p14
        a32 repe scasd
        jmp docase.end
.p14:   a32 scasd
        jmp docase.end
.n14:
        cmp bh, 1
        jne .n15
        cmp bl, 3
        jne .n15
        cmp dl, 0
        je .p15
        a32 repe cmpsb
        jmp docase.end
.p15:   a32 cmpsb
        jmp docase.end
.n15:
        cmp bh, 1
        jne .n16
        cmp bl, 4
        jne .n16
        cmp dl, 0
        je .p16
        a32 repe cmpsw
        jmp docase.end
.p16:   a32 cmpsw
        jmp docase.end
.n16:
        cmp bh, 1
        jne .n17
        cmp bl, 5
        jne .n17
        cmp dl, 0
        je .p17
        a32 repe cmpsd
        jmp docase.end
.p17:   a32 cmpsd
        jmp docase.end
.n17:
        cmp bh, 1
        jne .n18
        cmp bl, 6
        jne .n18
        cmp dl, 0
        je .p18
        a32 repne scasb
        jmp docase.end
.p18:   a32 scasb
        jmp docase.end
.n18:
        cmp bh, 1
        jne .n19
        cmp bl, 7
        jne .n19
        cmp dl, 0
        je .p19
        a32 repne scasw
        jmp docase.end
.p19:   a32 scasw
        jmp docase.end
.n19:
        cmp bh, 1
        jne .n20
        cmp bl, 8
        jne .n20
        cmp dl, 0
        je .p20
        a32 repne scasd
        jmp docase.end
.p20:   a32 scasd
        jmp docase.end
.n20:
        cmp bh, 1
        jne .n21
        cmp bl, 9
        jne .n21
        cmp dl, 0
        je .p21
        a32 repne cmpsb
        jmp docase.end
.p21:   a32 cmpsb
        jmp docase.end
.n21:
        cmp bh, 1
        jne .n22
        cmp bl, 10
        jne .n22
        cmp dl, 0
        je .p22
        a32 repne cmpsw
        jmp docase.end
.p22:   a32 cmpsw
        jmp docase.end
.n22:
        cmp bh, 1
        jne .n23
        cmp bl, 11
        jne .n23
        cmp dl, 0
        je .p23
        a32 repne cmpsd
        jmp docase.end
.p23:   a32 cmpsd
        jmp docase.end
.n23:
        jmp docase.end

; sum = rol(sum,5) + value, over the registers and every word of the segment
checksum:
        push ds
        mov ebx, [sum]
        rol ebx, 5
        add ebx, [after_si]
        rol ebx, 5
        add ebx, [after_di]
        rol ebx, 5
        add ebx, [after_cx]
        rol ebx, 5
        movzx eax, word [after_fl]
        add ebx, eax
        mov ds, [workseg]
        xor si, si
.l:     movzx eax, word [si]
        rol ebx, 5
        add ebx, eax
        add si, 2
        jnz .l
        pop ds
        mov [sum], ebx
        ret

hex32:  mov cx, 8
.l:     rol eax, 4
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .p
        add al, 7
.p:     mov dl, al
        mov ah, 2
        int 21h
        pop ax
        loop .l
        ret

tail:   db 13, 10, '$'
seed:   dd 12345678h
sum:    dd 0
after_si: dd 0
after_di: dd 0
after_cx: dd 0
after_fl: dw 0
norep:  db 0
fromdst: db 0
workseg: dw 0
caseno: dw 0
cnt:    dw 0
src:    dw 0
dst:    dw 0
op:     db 0
addr32: db 0
down:   db 0
counts: dw 0, 1, 2, 3, 4, 5, 7, 16, 17, 63, 100, 255, 1000, 1024, 1025, 2047
deltas: dw 0, 1, 2, 3, 4, 5, 7, 8, 16, 100h, 0fffh, 1000h, 1001h, 2000h, 3fffh, 5000h
        dw -1, -2, -3, -4, -5, -7, -8, -16, -100h, -0fffh, -1000h, -1001h, -1fffh, 6, -6, 9
