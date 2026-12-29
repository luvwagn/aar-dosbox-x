; The 16-bit protected-mode program ldttest.c calls (far, from 32-bit code)
; through LDT segments, the way 16-bit Windows code runs: its own 16-bit
; stack segment, data and extra segments with bases of their own, near and
; far calls, BP frames, string instructions with overrides, segment register
; loads (one of a segment that is not present: the monitor's fault handler
; makes it present), and 32-bit operands and addresses under prefixes.
; In: AX data, DX stack, CX extra, SI not-present and DI second code selector,
; BX rounds. Data segment: 0 old SS, 2 old ESP, 6 not-present selector,
; 8 extra selector, 10 far pointer, 16 checksum, 100h a table of 256 bytes.
        bits 16
        org 0
old_ss  equ 0
old_esp equ 2
sel_np  equ 6
sel_ext equ 8
far_ptr equ 10
sum     equ 16
table   equ 100h

entry:  push ds
        push es
        mov ds, ax
        mov es, cx
        mov [old_ss], ss
        mov [old_esp], esp
        mov ss, dx
        mov sp, 0fff0h
        mov [sel_np], si
        mov [sel_ext], cx
        mov word [far_ptr], 0
        mov [far_ptr+2], di
        mov es, [sel_np]        ; not present the first time: fault, then again
        mov es, [sel_ext]
        mov cx, bx
round:  push cx
        mov bx, table           ; 16-bit addressing
        mov si, cx
        and si, 0feh
        mov ax, [bx+si]
        add ax, cx
        mov [bx+si], ax
        add [sum], ax
        adc word [sum+2], 0
        push ax                 ; a near call with a BP frame on the 16-bit stack
        call near_fn
        add sp, 2
        xor [sum], ax
        pop cx
        push cx
        mov dx, cx
        call far [far_ptr]      ; into the second code segment and back
        add [sum+2], dx
        mov si, table           ; strings between the segments
        mov di, 0400h
        mov cx, 32
        rep movsw
        mov di, 0400h
        mov ax, [es:di+6]
        xor [sum], ax
        mov al, [cs:cdata]
        add [sum], al
        mov bx, sp
        mov ax, [ss:bx]
        add [sum+1], al
        push ds                 ; segment registers through the stack
        push es
        pop ds
        mov ax, [0406h]
        pop ds
        xor [sum+2], ax
        les bx, [far_ptr]       ; ES:BX from memory (the code segment is readable)
        mov ax, [es:bx+far_fn.fdata-far_fn]
        add [sum], ax
        mov es, [sel_ext]
        mov eax, [sum]          ; 32-bit operands in 16-bit code
        mov edx, eax
        shl edx, 7
        imul eax, eax, 1103515245
        add eax, edx
        push eax
        movzx ecx, word [table+4]
        pop ebx
        lea eax, [ebx+ecx*2+12345]
        mov [sum], eax
        mov ebx, table          ; 32-bit addressing in a 16-bit segment
        mov ecx, 3
        mov eax, [ebx+ecx*4]
        xor [sum], eax
        pusha
        mov bp, sp
        mov ax, [bp+14]
        add [sum], ax
        popa
        pushf
        pop ax
        and ax, 0400h           ; the direction flag is clear
        add [sum+2], ax
        pop cx
        dec cx
        jnz round
        mov ss, [old_ss]
        mov esp, [old_esp]
        pop es
        pop ds
        o32 retf

near_fn:
        enter 4, 0
        mov ax, [bp+4]
        mov [bp-2], ax
        rol word [bp-2], 5
        mov ax, [bp-2]
        add ax, [bp+4]
        leave
        ret
cdata:  db 5ah

        times 1000h-($-$$) db 0
far_fn: push bp                 ; offset 0 of the second code segment
        mov bp, sp
        mov ax, [bp+4]          ; the caller's code selector
        xor dx, ax
        rol dx, 3
        add dx, [cs:.fdata-far_fn]
        pop bp
        retf
.fdata: dw 1357h
