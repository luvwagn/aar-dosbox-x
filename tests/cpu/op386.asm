; OP386.COM: the 386/486 instructions SETcc, BT/BTS/BTR/BTC, BSF/BSR,
; CMPXCHG and XADD, with register and memory operands (16-bit and 32-bit
; addresses, with and without LOCK), over every pair of a table of values.
; Results, the other operands and the flags each instruction defines are
; folded into a checksum. One line is printed: the checksum after each group
; (BT, BTS, BTR, BTC, SETcc after ADD, SUB and AND, BSF, BSR, CMPXCHG, XADD,
; INC/DEC after instructions that set the carry),
; added up over the pairs, and the final one; two processor cores can be
; compared with it.
;   nasm -f bin -o OP386.COM op386.asm
        cpu 586
        org 100h

%macro FOLD 1                   ; sum = rol(sum,5) + value
        rol dword [sum], 5
        add [sum], %1
%endmacro
%macro FLAGS 1                  ; fold the flags in mask %1
        pushfd
        pop edx
        and edx, %1
        FOLD edx
%endmacro
%macro SETUP 0                  ; eax=a ebx=b ecx=a, flags from a+b, buffer filled
        call fillbuf
        mov eax, [va]
        mov ebx, [vb]
        mov ecx, eax
        mov edi, buf+32
        mov esi, eax
        add esi, ebx
%endmacro
ARITH   equ 8d5h                ; CF PF AF ZF SF OF

; ---- bit tests: %1 instruction, %2 register size prefix (e or nothing via operand)
%macro BTREG 3                  ; op, target reg, index reg
        SETUP
        %1 %2, %3
        FLAGS ARITH
        FOLD eax
        FOLD ebx
%endmacro
%macro BTIMM 3                  ; op, target reg, imm
        SETUP
        %1 %2, %3
        FLAGS ARITH
        FOLD eax
%endmacro
%macro BTMEMI 4                 ; op, size, address reg (di/edi), imm
        SETUP
        %1 %2 [%3], %4
        FLAGS ARITH
        call foldbuf
%endmacro
%macro BTMEMR 4                 ; op, size, address reg, index reg (ebx/bx): index -128..127
        SETUP
        and ebx, 0ffh
        sub ebx, 80h
        %1 %2 [%3], %4
        FLAGS ARITH
        call foldbuf
%endmacro
%macro BTALL 1
        BTREG %1, eax, ebx
        BTREG %1, ax, bx
        BTREG %1, ecx, eax
        BTIMM %1, eax, 0
        BTIMM %1, eax, 7
        BTIMM %1, eax, 31
        BTIMM %1, eax, 37
        BTIMM %1, ax, 15
        BTIMM %1, ax, 21
        BTMEMI %1, dword, edi, 5
        BTMEMI %1, dword, di, 30
        BTMEMI %1, word, edi, 9
        BTMEMI %1, word, di, 16
        BTMEMR %1, dword, edi, ebx
        BTMEMR %1, word, edi, bx
        BTMEMR %1, dword, di, ebx
        BTMEMR %1, word, di, bx
%endmacro

%macro SETALL 1                 ; after instruction %1 ecx, ebx
%assign cc 0
%rep 16
        SETUP
        %1 ecx, ebx
        db 0fh, 90h+cc, 0c2h    ; setcc dl
        movzx edx, dl
        FOLD edx
        SETUP
        %1 cx, bx
        db 0fh, 90h+cc, 05h     ; setcc [di]
        call foldbuf
        SETUP
        %1 cl, bl
        db 67h, 0fh, 90h+cc, 47h, 03h   ; setcc [edi+3]
        call foldbuf
%assign cc cc+1
%endrep
%endmacro

%macro BSX 1
        SETUP
        %1 eax, ebx
        FLAGS 40h
        FOLD eax
        SETUP
        %1 ax, bx
        FLAGS 40h
        FOLD eax
        SETUP
        %1 ecx, [edi]
        FLAGS 40h
        FOLD ecx
        SETUP
        %1 cx, [di+2]
        FLAGS 40h
        FOLD ecx
%endmacro

%macro CMPX 0
        SETUP
        cmpxchg ebx, ecx        ; equal when a = b
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        cmpxchg bx, cx
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        cmpxchg bl, ch
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        cmpxchg eax, ebx        ; always equal
        FLAGS ARITH
        FOLD eax
        SETUP
        mov [edi], ebx
        cmpxchg [edi], ecx
        FLAGS ARITH
        FOLD eax
        call foldbuf
        SETUP
        mov [di], bx
        lock cmpxchg [di], cx
        FLAGS ARITH
        FOLD eax
        call foldbuf
        SETUP
        mov [di+1], bl
        cmpxchg [di+1], ch
        FLAGS ARITH
        FOLD eax
        call foldbuf
        SETUP
        mov eax, [edi+4]        ; equal to the memory
        lock cmpxchg [edi+4], ebx
        FLAGS ARITH
        FOLD eax
        call foldbuf
%endmacro

%macro XADDS 0
        SETUP
        xadd eax, ebx
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        xadd ax, bx
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        xadd al, bh
        FLAGS ARITH
        FOLD eax
        FOLD ebx
        SETUP
        xadd ebx, ebx
        FLAGS ARITH
        FOLD ebx
        SETUP
        xadd bl, bl
        FLAGS ARITH
        FOLD ebx
        SETUP
        lock xadd [edi], ebx
        FLAGS ARITH
        FOLD ebx
        call foldbuf
        SETUP
        xadd [di+2], bx
        FLAGS ARITH
        FOLD ebx
        call foldbuf
        SETUP
        xadd [di+5], bl
        FLAGS ARITH
        FOLD ebx
        call foldbuf
%endmacro

; INC and DEC right after an instruction that sets the carry flag (they keep
; it): the flags, the carry through ADC and SBB, and through a jump
%macro IDAFTER 2                ; the instruction before, inc or dec
        SETUP
        %1 eax, ebx
        %2 ecx
        FLAGS ARITH
        FOLD ecx
        SETUP
        %1 eax, ebx
        %2 ecx
        adc esi, 0
        FOLD esi
        SETUP
        %1 eax, ebx
        mov ebp, ecx
        %2 ebp
        sbb ebp, ebp
        FOLD ebp
        SETUP
        %1 ax, bx
        %2 ecx
        %2 ecx
        jc %%c
        add ecx, 1000h
%%c:    FOLD ecx
        SETUP
        %1 al, bl
        %2 cx
        FLAGS ARITH
        FOLD ecx
%endmacro
%macro IDALL 1
        IDAFTER add, %1
        IDAFTER sub, %1
        IDAFTER cmp, %1
        IDAFTER and, %1
        IDAFTER or, %1
        IDAFTER xor, %1
        IDAFTER test, %1
        IDAFTER adc, %1
        IDAFTER sbb, %1
%endmacro

start:  mov si, values
outer:  mov di, values
inner:  mov eax, [si]
        mov [va], eax
        mov eax, [di]
        mov [vb], eax
        push si
        push di
        call tests
        pop di
        pop si
        add di, 4
        cmp di, values_end
        jb inner
        add si, 4
        cmp si, values_end
        jb outer
        mov si, parts           ; one line: the groups' sums, then the total
        mov bp, 13
.next:  mov eax, [si]
        cmp bp, 1
        jne .grp
        mov eax, [sum]
.grp:   mov cx, 8
.h:     rol eax, 4
        push ax
        and al, 15
        add al, '0'
        cmp al, '9'
        jbe .o
        add al, 7
.o:     mov dl, al
        mov ah, 2
        int 21h
        pop ax
        loop .h
        mov dl, ' '
        mov ah, 2
        int 21h
        add si, 4
        dec bp
        jnz .next
        mov dx, tail
        mov ah, 9
        int 21h
        mov ax, 4c00h
        int 21h

%macro PART 1                   ; the checksum so far, added up per group
        mov eax, [sum]
        add [parts+4*%1], eax
%endmacro
tests:  BTALL bt
        PART 0
        BTALL bts
        PART 1
        BTALL btr
        PART 2
        BTALL btc
        PART 3
        SETALL add
        PART 4
        SETALL sub
        PART 5
        SETALL and
        PART 6
        BSX bsf
        PART 7
        BSX bsr
        PART 8
        CMPX
        PART 9
        XADDS
        PART 10
        IDALL inc
        IDALL dec
        PART 11
        ret

; the buffer gets a pattern made from a and b
fillbuf:
        push eax
        push ecx
        push di
        mov eax, [va]
        xor eax, 5a5a1234h
        mov di, buf
        mov cx, 16
.l:     mov [di], eax
        add eax, [vb]
        rol eax, 3
        add di, 4
        loop .l
        pop di
        pop ecx
        pop eax
        ret

foldbuf:
        push eax
        push cx
        push si
        mov si, buf
        mov cx, 16
.l:     mov eax, [si]
        FOLD eax
        add si, 4
        loop .l
        pop si
        pop cx
        pop eax
        ret

tail:   db 13, 10, '$'
        align 4
sum:    dd 0
parts:  times 13 dd 0
va:     dd 0
vb:     dd 0
buf:    times 64 db 0
values: dd 0, 1, 2, 7fh, 80h, 0ffh, 8000h, 0ffffh, 10000h, 12345678h
        dd 7fffffffh, 80000000h, 0fffffffeh, 0ffffffffh, 0aaaa5555h, 00ff00f0h
values_end:
