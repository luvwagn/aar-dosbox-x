; SKIPTEST: random drawing in VESA 101h (640x480, 256 colours) on an S3 card, to check "skip unchanged
; lines" (run with =check, which logs each line that changed although no write to it was seen).
; Writes go through the linear framebuffer, the bank window and the S3 engine; the hardware cursor,
; the display start and the palette change in between, with pauses of up to two pictures.
;   skiptest [u|p|i|f] [h|t] [seed digit]
;     u: real mode with a 4GB segment     p: 16-bit protected mode with paging (as Windows has it)
;     i: a still picture and one small change every 0.5 s, for 10 s (to measure)
;     h, t: with 16-bit or 32-bit colour instead of 256 colours
;     f: a 320x400 mode, then 640x480 and one LFB fill after a second (the picture that froze)
    bits 16
    cpu 586
    org 0x100
start:
    mov si, 0x81
.arg:
    lodsb
    cmp al, 13
    je .argend
    cmp al, '0'
    jb .arg
    cmp al, '9'
    ja .letter
    sub al, '0'
    mov [seed+1], al
    jmp .arg
.letter:
    cmp al, 'h'
    jne .l2
    mov word [vmode], 0x4111
    jmp .arg
.l2:
    cmp al, 't'
    jne .l3
    mov word [vmode], 0x4112
    jmp .arg
.l3:
    mov [kind], al
    jmp .arg
.argend:
    ; memory above the program is used for the page tables: 64K behind us
    mov ax, cs
    add ax, 0x2000
    mov [ptseg], ax
    cmp byte [kind], 'f'
    jne .mode
    ; 320x400: mode 13h with the scan doubling off
    mov ax, 0x13
    int 0x10
    mov dx, 0x3d4
    mov al, 9
    out dx, al
    inc dx
    in al, dx
    and al, 0xe0
    out dx, al
    mov ecx, 5000000
    call pause
.mode:
    mov ax, 0x4f01
    mov cx, 0x101
    mov di, info
    int 0x10
    mov eax, [info+0x28]
    mov [lfb], eax
    mov ax, 0x4f02
    mov bx, [vmode]
    int 0x10
    ; unlock the S3 registers, enable the engine
    mov ax, 0x4838
    call crtc
    mov ax, 0xa539
    call crtc
    mov al, 0x40
    call crtcr
    or al, 1
    mov ah, al
    mov al, 0x40
    call crtc
    mov dx, 0x4ae8
    mov ax, 1
    out dx, ax
    mov dx, 0xbee8
    mov ax, 0x1000
    out dx, ax
    mov ax, 0x2000
    out dx, ax
    mov ax, 0x3fff
    out dx, ax
    mov ax, 0x4fff
    out dx, ax
    mov ax, 0xa000
    out dx, ax
    ; cursor pattern at 1MB (offset / 1024)
    mov ax, 0x044c
    call crtc
    mov ax, 0x004d
    call crtc
    ; gdt
    xor eax, eax
    mov ax, cs
    shl eax, 4
    mov [gdt.code+2], ax
    mov [gdt.data+2], ax
    push eax
    shr eax, 16
    mov [gdt.code+4], al
    mov [gdt.data+4], al
    pop eax
    add eax, gdt
    mov [gdtr+2], eax
    cli
    lgdt [gdtr]
    cmp byte [kind], 'p'
    je paged
    ; real mode, es with a 4GB limit
    mov eax, cr0
    or al, 1
    mov cr0, eax
    jmp short $+2
    mov bx, 0x18
    mov es, bx
    and al, 0xfe
    mov cr0, eax
    jmp short $+2
    xor bx, bx
    mov es, bx
    call run
    sti
    mov ax, 0x4c00
    int 0x21

paged:
    ; page directory at ptseg:0, tables behind it: 0-4MB and the first 4MB of the LFB, both one to
    ; one, and the LFB a second time at 40000000h
    mov es, [ptseg]
    xor di, di
    xor eax, eax
    mov cx, 0x1000
    cld
    rep stosd
    xor ebx, ebx
    mov bx, es
    shl ebx, 4              ; physical address of the directory
    add ebx, 0xfff
    and ebx, 0xfffff000
    mov [cr3v], ebx
    mov eax, ebx
    xor ecx, ecx
    mov cx, es
    shl ecx, 4
    sub eax, ecx
    mov di, ax              ; its offset in es
    lea eax, [ebx+0x1000+7]
    mov [es:di], eax
    lea eax, [ebx+0x2000+7]
    mov [es:di+0x400], eax
    mov ecx, [lfb]
    shr ecx, 22
    mov si, cx
    shl si, 2
    add si, di
    mov [es:si], eax
    add di, 0x1000
    mov eax, 7
    mov cx, 1024
.t1:
    stosd
    add eax, 0x1000
    loop .t1
    mov eax, [lfb]
    or al, 7
    mov cx, 1024
.t2:
    stosd
    add eax, 0x1000
    loop .t2
    mov eax, [cr3v]
    mov cr3, eax
    mov [rmcs], cs
    mov eax, cr0
    or eax, 0x80000001
    mov cr0, eax
    jmp 0x08:.pm
.pm:
    mov ax, 0x10
    mov ds, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov ax, 0x18
    mov es, ax
    call run
    mov ax, 0x10
    mov es, ax
    mov eax, cr0
    and eax, 0x7ffffffe
    mov cr0, eax
    db 0xea
    dw backrm
rmcs: dw 0
backrm:
    mov ax, cs
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov cr3, eax
    sti
    mov ax, 0x4c00
    int 0x21

; ---------------------------------------------------------------------------------------------
run:
    cld
    ; a first picture
    mov edi, [lfb]
    mov ecx, 640*480/4
    mov eax, 0x03020100
.fill:
    a32 stosd
    add eax, 0x01010101
    test cl, 0x1f
    jnz .f1
    rol eax, 3
.f1:
    dec ecx
    jnz .fill
    ; the cursor's pattern
    mov edi, [lfb]
    add edi, 0x100000
    mov ecx, 256
.cur:
    call rnd
    a32 stosd
    dec ecx
    jnz .cur
    cmp byte [kind], 'i'
    je idle
    cmp byte [kind], 'f'
    je frozen
    mov word [ops], 3000
.op:
    call rnd
    and eax, 15
    mov bx, ax
    shl bx, 1
    call [optab+bx]
    call rnd
    test al, 3              ; three in four without a pause
    jnz .next
    call rnd
    mov ecx, eax
    and ecx, 0x7ffff
    call pause
.next:
    dec word [ops]
    jnz .op
    ; the end: everything as it is for a second
    mov ax, 0x000c
    call crtc
    mov ax, 0x000d
    call crtc
    mov ecx, 20000000
    call pause
    ret

frozen:
    mov ecx, 20000000
    call pause
    mov edi, [lfb]
    add edi, 640*100
    mov ecx, 640*50
    mov al, 0x55
    a32 rep stosb
    mov ecx, 20000000
    call pause
    ret

idle:
    mov word [ops], 20
.i:
    mov ax, [ops]
    mov edi, [lfb]
    add edi, 640*300+100
    mov dx, 16
.ir:
    mov ecx, 40
    a32 rep stosb
    add edi, 600
    dec dx
    jnz .ir
    mov ecx, 10000000
    call pause
    dec word [ops]
    jnz .i
    ret

optab: dw lfbdword, lfbdword, lfbbyte, lfbword, lfbstos, lfbmovs, bank, bank
       dw rectfill, rectfill, rectblit, rectblit, cursor, scroll, palette, alias

rnd:                        ; eax: random
    mov eax, [seed]
    imul eax, eax, 1103515245
    add eax, 12345
    mov [seed], eax
    rol eax, 15
    ret

pause:                      ; ecx cycles, about
.p: dec ecx
    jns .p
    ret

pos:                        ; edi: a random address in the first 512KB of the LFB, eax random
    call rnd
    mov edi, eax
    and edi, 0x7ffff
    add edi, [lfb]
    call rnd
    ret

lfbdword:
    call pos
    mov [es:edi], eax
    ret
lfbbyte:
    call pos
    mov [es:edi], al
    ret
lfbword:
    call pos
    or edi, 0xfff           ; across two pages
    mov [es:edi], ax
    ret
lfbstos:
    call pos
    mov ecx, eax
    and ecx, 0x7ff
    a32 rep stosd
    ret
lfbmovs:
    call pos
    push edi
    call pos
    mov ecx, eax
    and ecx, 0x3ff
    mov esi, edi
    pop edi
    a32 es rep movsd
    ret
alias:                      ; the second mapping (with paging), else as lfbdword
    call pos
    cmp byte [kind], 'p'
    jne .n
    sub edi, [lfb]
    add edi, 0x40000000
.n: xor [es:edi], eax
    ret
bank:                       ; through A0000h
    call rnd
    and al, 7
    mov ah, al
    mov al, 0x6a
    call crtc
    call rnd
    mov edi, eax
    and edi, 0xefff
    add edi, 0xa0000
    call rnd
    mov ecx, eax
    and ecx, 0x3ff
    a32 rep stosd
    ret

rectgeo:                    ; destination and size
    call rnd
    and ax, 511
    mov dx, 0x8ee8
    out dx, ax
    call rnd
    and ax, 511
    mov dx, 0x8ae8
    out dx, ax
    call rnd
    and ax, 127
    mov dx, 0x96e8
    out dx, ax
    call rnd
    and ax, 63
    mov dx, 0xbee8
    out dx, ax
    ret
rectfill:
    call rectgeo
    call rnd
    mov dx, 0xa6e8
    out dx, ax
    mov dx, 0xbae8
    mov ax, 0x27
    test byte [seed+2], 4
    jz .new
    mov al, 0x25            ; xor
.new:
    out dx, ax
    mov dx, 0x9ae8
    mov ax, 0x40b1
    out dx, ax
    ret
rectblit:
    call rectgeo
    call rnd
    and ax, 511
    mov dx, 0x86e8
    out dx, ax
    call rnd
    and ax, 511
    mov dx, 0x82e8
    out dx, ax
    mov dx, 0xbae8
    mov ax, 0x67
    out dx, ax
    mov dx, 0x9ae8
    mov ax, 0xc0b1
    out dx, ax
    ret

cursor:
    call rnd
    mov bl, al
    and al, 7
    cmp al, 1               ; off once in eight times
    mov ax, 0x0045
    je .set
    mov ah, 1
.set:
    call crtc
    call rnd
    and ah, 1
    push ax
    mov al, 0x46
    call crtc
    pop ax
    call rnd
    mov al, 0x47
    call crtc
    call rnd
    and ah, 1
    mov al, 0x48
    call crtc
    call rnd
    mov al, 0x49
    call crtc
    ret

scroll:                     ; display start: whole lines, or any dword; back to 0 half the time
    call rnd
    xor bx, bx
    test al, 1
    jz .set
    mov bx, ax
    and bx, 0x3fff
    test ah, 0x40
    jz .set
    mov ax, bx
    xor dx, dx
    mov cx, 160
    div cx
    mul cx
    mov bx, ax
.set:
    mov al, 0x0c
    mov ah, bh
    call crtc
    mov al, 0x0d
    mov ah, bl
    call crtc
    ret

palette:
    call rnd
    mov dx, 0x3c8
    out dx, al
    inc dx
    mov cx, 3
.c: call rnd
    and al, 63
    out dx, al
    loop .c
    ret

crtc:                       ; al index, ah value
    push dx
    mov dx, 0x3d4
    out dx, al
    inc dx
    xchg al, ah
    out dx, al
    xchg al, ah
    pop dx
    ret
crtcr:                      ; al index -> al
    push dx
    mov dx, 0x3d4
    out dx, al
    inc dx
    in al, dx
    pop dx
    ret

    align 8
gdt:    dq 0
.code:  dw 0xffff, 0
        db 0, 0x9b, 0, 0
.data:  dw 0xffff, 0
        db 0, 0x93, 0, 0
.flat:  dw 0xffff, 0
        db 0, 0x93, 0xcf, 0
gdtr:   dw 31
        dd 0
seed:   dd 0x12340078
lfb:    dd 0
cr3v:   dd 0
ptseg:  dw 0
ops:    dw 0
kind:   db 'u'
vmode:  dw 0x4101
        align 16
info:   times 256 db 0
