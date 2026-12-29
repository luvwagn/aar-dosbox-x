; INTB.COM: 10 million rounds of AARBENCH's integer loop (10 instructions each),
; for counting host instructions. Prints nothing.
        cpu 386
        bits 16
        org 100h
        mov ebp, 10000
.o:     mov cx, 1000
        mov eax, 12345678h
        mov ebx, 9ABCDEF0h
        mov esi, 1
.l:     add eax, ebx
        xor ebx, esi
        shl esi, 1
        adc esi, 0
        sub ebx, eax
        or eax, 3
        inc esi
        and ebx, 7FFFFFFFh
        dec cx
        jnz .l
        dec ebp
        jnz .o
        mov ax, 4C00h
        int 21h
