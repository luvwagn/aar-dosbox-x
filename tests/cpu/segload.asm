; SEGLOAD.COM: segment register loads in 16-bit protected mode while the descriptors change.
; CPU_SetSegGeneral (cpu.cpp) keeps what earlier loads gave; this checks that a changed descriptor, another
; LDT, another table base, a cleared accessed bit and a descriptor that has become bad are seen at the next load.
; Prints one letter per check, small when it failed, and "SEGLOAD OK" or "SEGLOAD FAILED".
; nasm -f bin -o SEGLOAD.COM segload.asm
        org 100h
        cpu 386
        bits 16
%macro check 2          ; %1 letter, %2 condition for success
        mov     byte [letter], %1
        j%2     %%ok
        or      byte [letter], 20h
        inc     word [failed]
%%ok:   call    note
%endmacro
%macro load 1           ; ES = selector %1; fault = vector, 0 if none
        mov     byte [fault], 0
        mov     ax, %1
        mov     es, ax          ; 2 bytes: the handlers skip them
%endmacro

start:  mov     ax, cs
        mov     ds, ax
        xor     ebx, ebx
        mov     bx, ax
        shl     ebx, 4
        mov     [linear], ebx
        mov     [rmseg], ax
        ; bases of the fixed descriptors
        mov     si, gdt+8
        mov     eax, ebx
        call    setbase                 ; code
        mov     si, gdt+10h
        call    setbase                 ; data
        lea     eax, [ebx+ldt1]
        mov     si, gdt+20h
        call    setbase
        lea     eax, [ebx+ldt2]
        mov     si, gdt+28h
        call    setbase
        lea     eax, [ebx+bufa]
        mov     si, gdt+18h
        call    setbase
        mov     si, ldt1
        call    setbase
        lea     eax, [ebx+bufb]
        mov     si, ldt2
        call    setbase
        lea     eax, [ebx+gdt]
        mov     [gdtr+2], eax
        lea     eax, [ebx+gdt2]
        mov     [gdtr2+2], eax
        lea     eax, [ebx+idt]
        mov     [idtr+2], eax
        cli
        lgdt    [gdtr]
        lidt    [idtr]
        mov     eax, cr0
        or      al, 1
        mov     cr0, eax
        jmp     8:pm

pm:     mov     ax, 10h
        mov     ds, ax
        mov     ss, ax
        ; A: a plain load, twice
        load    18h
        load    18h
        cmp     byte [es:0], 'a'
        check   'A', e
        ; B: the base changes
        mov     eax, [linear]
        add     eax, bufb
        mov     si, gdt+18h
        call    setbase
        load    18h
        cmp     byte [es:0], 'b'
        check   'B', e
        ; C: the accessed bit is set again after it was cleared
        and     byte [gdt+18h+5], 0FEh
        load    18h
        test    byte [gdt+18h+5], 1
        check   'C', nz
        ; D: not present: #NP, and ES stays
        load    18h
        and     byte [gdt+18h+5], 7Fh
        load    18h
        cmp     byte [fault], 11
        check   'D', e
        ; E: present again
        or      byte [gdt+18h+5], 80h
        load    18h
        cmp     byte [fault], 0
        check   'E', e
        ; F: a system type: #GP
        and     byte [gdt+18h+5], 0EFh
        load    18h
        cmp     byte [fault], 13
        check   'F', e
        or      byte [gdt+18h+5], 10h
        ; G: RPL 3 on a DPL 0 descriptor: #GP, although RPL 0 was loaded just before; H: DPL 3: allowed
        load    18h
        load    1Bh
        cmp     byte [fault], 13
        check   'G', e
        or      byte [gdt+18h+5], 60h
        load    1Bh
        cmp     byte [fault], 0
        check   'H', e
        and     byte [gdt+18h+5], 9Fh
        ; I, J, K: the same LDT selector with another LDT, and back
        mov     ax, 20h
        lldt    ax
        load    4
        cmp     byte [es:0], 'a'
        check   'I', e
        mov     ax, 28h
        lldt    ax
        load    4
        cmp     byte [es:0], 'b'
        check   'J', e
        mov     ax, 20h
        lldt    ax
        load    4
        cmp     byte [es:0], 'a'
        check   'K', e
        ; L: the selector past the LDT's end: #GP
        load    0Ch
        cmp     byte [fault], 13
        check   'L', e
        ; M: another GDT with another descriptor 18h; N: a shorter one without it
        mov     si, gdt
        mov     di, gdt2
        mov     cx, 30h/2
        push    ds
        pop     es
        cld
        rep     movsw
        mov     eax, [linear]
        add     eax, bufa
        mov     si, gdt2+18h
        call    setbase
        load    18h                     ; the old table: b
        lgdt    [gdtr2]
        load    18h
        cmp     byte [es:0], 'a'
        check   'M', e
        mov     word [gdtr2], 17h
        lgdt    [gdtr2]
        load    18h
        cmp     byte [fault], 13
        check   'N', e
        lgdt    [gdtr]
        ; O: selectors that share an entry (64 apart), in turn
        mov     eax, [linear]
        add     eax, bufa
        mov     si, gdt+18h+200h
        call    setbase
        mov     cx, 2000
        xor     dx, dx
.o:     load    18h
        cmp     byte [es:0], 'b'
        je      .o1
        inc     dx
.o1:    load    218h
        cmp     byte [es:0], 'a'
        je      .o2
        inc     dx
.o2:    loop    .o
        or      dx, dx
        check   'O', z
        ; P: 20000 loads with the base changed at random before some of them
        mov     cx, 20000
        xor     dx, dx
.p:     mov     eax, [seed]
        imul    eax, eax, 1103515245
        add     eax, 12345
        mov     [seed], eax
        test    eax, 30000h
        jnz     .p1
        mov     bl, 0
        test    eax, 40000h
        mov     eax, [linear]
        jz      .pa
        add     eax, bufb-bufa
        inc     bl
.pa:    add     eax, bufa
        mov     [now], bl
        mov     si, gdt+18h
        call    setbase
.p1:    load    18h
        mov     al, [now]
        cmp     al, 2
        je      .p2
        add     al, 'a'
        cmp     [es:0], al
        je      .p2
        inc     dx
.p2:    loop    .p
        or      dx, dx
        check   'P', z
        ; Q: with "segment limits" on, a shorter limit is seen: #GP at the access
        load    18h
        mov     word [gdt+18h], 0Fh
        load    18h
        mov     byte [fault], 0
        mov     al, [es:20h]            ; 4 bytes
        mov     al, [fault]
        mov     [limits], al
        mov     word [gdt+18h], 0FFFFh
        ; back
        mov     ax, 30h
        mov     es, ax
        mov     ds, ax
        mov     ss, ax
        mov     eax, cr0
        and     al, 0FEh
        mov     cr0, eax
        db      0EAh
        dw      rm
rmseg:  dw      0

rm:     mov     ax, cs
        mov     ds, ax
        mov     es, ax
        mov     ss, ax
        lidt    [rmidtr]
        sti
        mov     dx, letters
        mov     ah, 9
        int     21h
        mov     dx, tlim
        cmp     byte [limits], 13
        je      .l
        mov     dx, tnolim
.l:     mov     ah, 9
        int     21h
        mov     dx, tok
        cmp     word [failed], 0
        je      .e
        mov     dx, tfail
.e:     mov     ah, 9
        int     21h
        mov     ax, 4C00h
        int     21h

setbase:                                ; descriptor at SI: base = EAX
        push    eax
        mov     [si+2], ax
        shr     eax, 16
        mov     [si+4], al
        mov     [si+7], ah
        pop     eax
        ret

note:   push    bx
        push    ax
        mov     al, [letter]
        mov     bx, [nletter]
        mov     [letters+bx], al
        inc     word [nletter]
        pop     ax
        pop     bx
        ret

np:     mov     byte [ss:fault], 11
        jmp     skip
gp:     mov     byte [ss:fault], 13
skip:   add     sp, 2                   ; the error code
        push    bp
        mov     bp, sp
        push    bx
        push    es
        push    ds
        push    ss
        pop     ds
        mov     bx, [bp+2]
        cmp     byte [bx], 26h          ; the ES: read of check Q
        jne     .two
        add     word [bp+2], 2
.two:   add     word [bp+2], 2
        pop     ds
        add     sp, 2                   ; not the ES that could not be loaded
        pop     bx
        pop     bp
        iret

        align 8
gdt:    dq      0
        dw      0FFFFh, 0, 9A00h, 0     ; 08 code
        dw      0FFFFh, 0, 9200h, 0     ; 10 data
        dw      0FFFFh, 0, 9200h, 0     ; 18 the one that changes
        dw      7, 0, 8200h, 0          ; 20 LDT 1
        dw      7, 0, 8200h, 0          ; 28 LDT 2
        dw      0FFFFh, 0, 9200h, 0     ; 30 for the way back
        times   (218h-38h) db 0
        dw      0FFFFh, 0, 9200h, 0     ; 218
gdtend:
ldt1:   dw      0FFFFh, 0, 9200h, 0
ldt2:   dw      0FFFFh, 0, 9200h, 0
idt:    times   11 dq 0
        dw      np, 8, 8600h, 0
        dq      0
        dw      gp, 8, 8600h, 0
idtend:
gdtr:   dw      gdtend-gdt-1
        dd      0
gdtr2:  dw      2Fh
        dd      0
idtr:   dw      idtend-idt-1
        dd      0
rmidtr: dw      3FFh
        dd      0
linear  dd      0
seed    dd      1
failed  dw      0
nletter dw      0
fault   db      0
letter  db      0
limits  db      0
now     db      2
letters times   17 db '$'
tlim    db      ' limits on$'
tnolim  db      ' limits off$'
tok     db      ' SEGLOAD OK', 13, 10, '$'
tfail   db      ' SEGLOAD FAILED', 13, 10, '$'
bufa    db      'a'
        times   63 db 0
bufb    db      'b'
        times   63 db 0
gdt2:   times   30h db 0
