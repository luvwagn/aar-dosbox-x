; AARBENCH.COM - a small DOS speed test for DOSBox-X on AAR.
;
; Measures what the emulated PC can do per second of real time, so that one
; build can be compared with another and the ZZ9000 with a PC. Run DOSBox-X
; with "cycles=max" (it then runs as many instructions as the host allows);
; with a fixed cycle count the results only reflect that setting.
;
;   int   integer ALU loop, 10 instructions per iteration  -> MIPS
;   mem   copy 16 KiB in conventional memory, dword loop  -> KB/s
;   vga   fill the 64000-byte mode 13h screen, dword loop -> KB/s
;   fpu   FMUL/FADD loop, 4 floating-point ops/iteration  -> MFLOPS
;
; Each test runs for 36 BIOS timer ticks (about 2 s). Needs a 386 or later
; and, for the fpu test, an FPU. The last line is one machine-readable line:
;   AARBENCH int=<MIPS x100> mem=<KB/s> vga=<KB/s> fpu=<MFLOPS x100>
;
; Build: nasm -f bin -o AARBENCH.COM aarbench.asm
; SPDX-License-Identifier: MIT

        bits 16
        org 100h

TICKS   equ 36                      ; test length in BIOS ticks (18.2065 Hz)

start:
        mov dx, banner
        call puts

        ; ---- int
        mov word [work], work_int
        call measure                ; eax = rate x100 (units per second)
        xor edx, edx
        mov ecx, 100
        div ecx                     ; MIPS x100 = rate x100 / 100
        mov [r_int], eax
        mov dx, s_int
        call puts                   ; (int 21h changes ax)
        mov eax, [r_int]
        call put_fixed2
        mov dx, s_mips
        call puts

        ; ---- mem
        mov ax, cs
        add ax, 1000h
        mov [seg_a], ax
        add ax, 1000h
        mov [seg_b], ax
        mov word [work], work_mem
        call measure
        mov ecx, 16                 ; KB/s = rate * 16 KiB
        mul ecx
        mov ecx, 100
        div ecx
        mov [r_mem], eax
        mov dx, s_mem
        call puts
        mov eax, [r_mem]
        call put_u32
        mov dx, s_kbs
        call puts

        ; ---- vga (mode 13h, back to text mode 3 after)
        mov ax, 0013h
        int 10h
        mov word [work], work_vga
        call measure
        push eax
        mov ax, 0003h
        int 10h
        pop eax
        mov ecx, 625                ; KB/s = rate * 62.5 KiB
        mul ecx
        mov ecx, 1000
        div ecx
        mov [r_vga], eax
        mov dx, banner
        call puts
        mov dx, s_int
        call puts
        mov eax, [r_int]
        call put_fixed2
        mov dx, s_mips
        call puts
        mov dx, s_mem
        call puts
        mov eax, [r_mem]
        call put_u32
        mov dx, s_kbs
        call puts
        mov dx, s_vga
        call puts
        mov eax, [r_vga]
        call put_u32
        mov dx, s_kbs
        call puts

        ; ---- fpu, if there is one
        fninit
        mov word [fpu_cw], 0
        fnstcw [fpu_cw]
        cmp word [fpu_cw], 037Fh
        jne .nofpu
        fld1
        fld1                        ; st0 = 1, st1 = 1 for the loop
        mov word [work], work_fpu
        call measure
        fninit
        mov ecx, 4                  ; MFLOPS x100 = rate x100 * 4000 / 1e6
        mul ecx
        mov ecx, 1000
        div ecx
        mov [r_fpu], eax
        mov dx, s_fpu
        call puts
        mov eax, [r_fpu]
        call put_fixed2
        mov dx, s_mflops
        call puts
        jmp .summary
.nofpu:
        mov dx, s_nofpu
        call puts

.summary:
        mov dx, s_sum
        call puts
        mov eax, [r_int]
        call put_u32
        mov dx, s_sum_mem
        call puts
        mov eax, [r_mem]
        call put_u32
        mov dx, s_sum_vga
        call puts
        mov eax, [r_vga]
        call put_u32
        mov dx, s_sum_fpu
        call puts
        mov eax, [r_fpu]
        call put_u32
        mov dx, crlf
        call puts
        mov ax, 4C00h
        int 21h

; ---- measure: runs [work] repeatedly for TICKS timer ticks.
; Returns eax = units per second x100 (count * 18.2065 * 100 / TICKS).
measure:
        push es
        xor ax, ax
        mov es, ax
        mov eax, [es:046Ch]
.sync:  cmp eax, [es:046Ch]         ; start on a tick edge
        je .sync
        mov eax, [es:046Ch]
        mov [t0], eax
        mov dword [count], 0
.run:   pop es
        push es
        call [work]
        inc dword [count]
        xor ax, ax
        mov es, ax
        mov eax, [es:046Ch]
        sub eax, [t0]
        cmp eax, TICKS
        jb .run
        pop es
        mov eax, [count]
        mov ecx, 182065
        mul ecx                     ; edx:eax = count * 182065
        mov ecx, TICKS * 100
        div ecx                     ; count * 182065 / (TICKS * 100) = rate x100
        ret

; ---- work units
work_int:                           ; 1000 iterations x 10 instructions
        mov cx, 1000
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
        ret

work_mem:                           ; 16 KiB copy between two segments
        push ds                     ; (a loop, not REP MOVSD: DOSBox-X charges a
        push es                     ; REP string op so few cycles that its auto
        mov ax, [seg_b]             ; cycle setting overshoots by far, and the
        mov es, ax                  ; emulated clock then falls behind real time)
        mov ax, [seg_a]
        mov ds, ax
        xor si, si
        xor di, di
        mov cx, 4096
.l:     mov eax, [si]
        mov [es:di], eax
        add si, 4
        add di, 4
        dec cx
        jnz .l
        pop es
        pop ds
        ret

work_vga:                           ; fill the mode 13h screen (a loop, as above)
        push es
        mov ax, 0A000h
        mov es, ax
        xor di, di
        mov eax, [pattern]
        add dword [pattern], 01010101h
        mov cx, 16000
.l:     mov [es:di], eax
        add di, 4
        dec cx
        jnz .l
        pop es
        ret

work_fpu:                           ; 1000 iterations x 4 FP ops
        mov cx, 1000
.l:     fmul st0, st1
        fadd st0, st1
        fmul st0, st1
        fsub st0, st1
        dec cx
        jnz .l
        ret

; ---- output
puts:                               ; dx = '$'-terminated string
        mov ah, 09h
        int 21h
        ret

put_u32:                            ; eax unsigned, decimal
        push eax
        push ebx
        push ecx
        push edx
        mov ebx, 10
        xor ecx, ecx
.d:     xor edx, edx
        div ebx
        push dx
        inc cx
        test eax, eax
        jnz .d
.p:     pop dx
        add dl, '0'
        mov ah, 02h
        int 21h
        loop .p
        pop edx
        pop ecx
        pop ebx
        pop eax
        ret

put_fixed2:                         ; eax = value x100, printed as n.nn
        push eax
        push ebx
        push edx
        xor edx, edx
        mov ebx, 100
        div ebx
        call put_u32
        push dx
        mov dl, '.'
        mov ah, 02h
        int 21h
        pop ax
        aam                         ; ah = tens, al = units
        push ax
        mov dl, ah
        add dl, '0'
        mov ah, 02h
        int 21h
        pop ax
        mov dl, al
        add dl, '0'
        mov ah, 02h
        int 21h
        pop edx
        pop ebx
        pop eax
        ret

banner  db 'AARBENCH 1.0 - DOSBox-X on AAR speed test (run with cycles=max)', 13, 10, '$'
s_int   db '  int  $'
s_mips  db ' MIPS', 13, 10, '$'
s_mem   db '  mem  $'
s_vga   db '  vga  $'
s_kbs   db ' KB/s', 13, 10, '$'
s_fpu   db '  fpu  $'
s_mflops db ' MFLOPS', 13, 10, '$'
s_nofpu db '  fpu  none', 13, 10, '$'
s_sum   db 'AARBENCH int=$'
s_sum_mem db ' mem=$'
s_sum_vga db ' vga=$'
s_sum_fpu db ' fpu=$'
crlf    db 13, 10, '$'

        align 4
work    dw 0, 0
t0      dd 0
count   dd 0
r_int   dd 0
r_mem   dd 0
r_vga   dd 0
r_fpu   dd 0
pattern dd 03020100h
seg_a   dw 0
seg_b   dw 0
fpu_cw  dw 0
