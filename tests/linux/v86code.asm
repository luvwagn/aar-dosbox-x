; The 16-bit program vm86test.c runs in virtual-8086 mode (at 1000:0000).
; Arithmetic, string instructions, the flag instructions a V86 monitor has to
; emulate (PUSHF, POPF, CLI, STI), a software interrupt and port I/O in every
; round; the result is handed over with INT 61h.
        bits 16
        org 0
start:  mov ax, cs
        mov ds, ax
        mov es, ax
        cld
        xor bp, bp
        mov cx, 4000
round:  mov ax, cx
        mul cx
        add bp, ax
        adc bp, dx
        rol bp, 3
        push cx
        mov di, buf
        mov al, cl
        mov cx, 64
        rep stosb
        mov si, buf+3
        mov di, buf2
        mov cx, 20
        rep movsw
        pop cx
        mov si, buf2+1
        lodsw
        xor bp, ax
        pushf
        cli
        pop ax
        and ax, 0ad5h           ; with the interrupt flag as it was
        xor bp, ax
        pushf
        pop ax
        and ax, 0200h           ; clear now
        add bp, ax
        sti
        pushf
        pop ax
        and ax, 0200h           ; set again
        add bp, ax
        mov ax, 08d5h           ; POPF: the arithmetic flags from the checksum,
        and ax, bp              ; interrupts on
        or ax, 0200h
        push ax
        popf
        pushf
        pop ax
        and ax, 0ad5h
        xor bp, ax
        mov ax, bp
        int 60h                 ; the monitor changes AX
        mov bp, ax
        out 0e0h, al            ; trapped: the monitor adds AL up
        in al, 0e1h             ; trapped: the monitor answers
        xor ah, ah
        add bp, ax
        mov bx, cx
        and bx, 7
        jnz skip
        push bp                 ; an interrupt handler of its own, through INT 62h -> IRET
        int 62h
        pop bp
        add bp, dx
skip:   dec cx
        jnz round
        mov ax, bp
        int 61h
        hlt
buf:    times 64 db 0
buf2:   times 64 db 0
