; CPUBUGS.COM: small checks of things DOSBox-X's processor cores get wrong
; (as of December 2026), one line each: PASS, FAIL with what was seen, or SKIP.
; Run it once with core=normal and once with core=dynamic; the multi-byte NOP
; needs cputype=ppro_slow or later.
;   nasm -f bin -o CPUBUGS.COM cpubugs.asm
        cpu 586
        bits 16
        org 100h

%macro SAY 1
        mov dx, %1
        mov ah, 9
        int 21h
%endmacro
%macro RESULT 0                 ; ZF set: pass
        jnz %%f
        SAY pass
        jmp short %%e
%%f:    SAY fail
%%e:
%endmacro

start:  cld

; 1. The multi-byte NOP 0F 1F /0 has a ModR/M byte (and displacement). A core
;    that does not step over them runs them: here INC SP and an ADD to memory.
        SAY t_nop
        pushfd                  ; a Pentium Pro or later? (CPUID family)
        pop eax
        mov ecx, eax
        xor eax, 200000h
        push eax
        popfd
        pushfd
        pop eax
        push ecx
        popfd
        xor eax, ecx
        test eax, 200000h
        jz .skip
        mov eax, 1
        cpuid
        and ah, 0fh
        cmp ah, 6
        jb .skip
        mov byte [scratch], 0
        mov bx, scratch-9090h
        xor si, si
        mov dl, 1
        mov bp, sp
        db 0fh, 1fh, 44h, 00h   ; nop word [si+0]
        nop                     ; (read as "add [bx+si+9090h], dl" with the two
        nop                     ;  NOPs after it when the NOP ended too early)
        nop
        mov ax, sp
        mov sp, bp
        cmp ax, bp
        jne .bad
        cmp byte [scratch], 0
.bad:   RESULT
        jmp short .done
.skip:  SAY skip
.done:

; 2. SAHF leaves the overflow flag alone. (The recompiler dropped the flags of
;    the instruction before it.)
        SAY t_sahf
        push word 0802h         ; the overflow flag set
        popf
        mov di, 1
        and di, di              ; no overflow
        mov ah, 0
        sahf
        seto bl
        cmp bl, 0
        RESULT

; 3. PF is the parity of the low byte of a result, whatever the operand size.
        SAY t_pf
        mov eax, 100h
        add eax, 3              ; 103h: low byte 03h, two bits: PF set
        setp bl
        mov ax, 1100h
        or ax, 11h              ; 1111h: low byte 11h, two bits: PF set
        setp bh
        cmp bx, 0101h
        RESULT

; 4. Two-operand IMUL: 32767 and -32768 (and the 32-bit limits) still fit.
        SAY t_imul
        mov ax, 32767
        mov bx, 1
        imul ax, bx
        setc cl
        mov ax, -32768
        imul ax, bx
        setc ch
        mov eax, 7fffffffh
        mov ebx, 1
        imul eax, ebx
        seto dl
        mov eax, 80000000h
        imul eax, ebx
        seto dh
        or cx, dx
        cmp cx, 0
        RESULT

; 5. CMPXCHG sets all the arithmetic flags, as CMP of the accumulator with the
;    destination does, not only ZF.
        SAY t_cmpxchg
        mov al, 1
        mov bl, 2
        mov cl, 5
        clc
        cmpxchg bl, cl          ; 1 - 2: borrow and sign
        setc dl
        sets dh
        cmp dx, 0101h
        RESULT

        mov ax, 4c00h
        int 21h

pass:   db 'PASS', 13, 10, '$'
fail:   db 'FAIL', 13, 10, '$'
skip:   db 'SKIP (needs cputype=ppro_slow)', 13, 10, '$'
t_nop:  db 'multi-byte NOP steps over its operand bytes: $'
t_sahf: db 'SAHF keeps the overflow flag:                $'
t_pf:   db 'PF from the low byte (16/32-bit results):    $'
t_imul: db 'IMUL r,r/m: no overflow at the limits:       $'
t_cmpxchg: db 'CMPXCHG sets CF and SF like CMP:             $'
scratch: db 0
