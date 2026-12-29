; PFTEST: page faults the way a protected-mode operating system takes them.
;
; Enters 32-bit protected mode with paging, runs its tests in ring 3 and
; touches pages that are not present with every kind of instruction that
; matters to a CPU core: plain reads and writes (also across a page boundary),
; read-modify-write, PUSH/POP/CALL/PUSHA/POPA on a stack that is not there,
; string instructions that fault in the middle (one copying over itself), and
; FPU loads and stores, writes to pages that may only be read, and code that
; runs into a missing page, and a segment whose limit was set to 0 (how Windows
; 98 takes the graphics card away from its display driver: the driver must get
; a general protection fault, with "segment limits=false" too), also when the
; page tables or the limit change between two loads of the same selector. The ring 0 handler maps the page and returns, as an
; operating system does - or, for two tests, returns somewhere else, so that
; the faulting instruction never completes (what a task switch or a killed
; process looks like to the emulator).
;
; Prints a checksum of everything it read back and the number of faults; both
; are the same on any correct 386. tests/paging/run_pftest.py compares the
; CPU cores with it.
;
; Assemble: nasm -f bin -o PFTEST.COM pftest.asm

T       equ 0x200000            ; sixteen test pages, linear = physical

%macro SNAP 1                    ; the checksum and fault count so far, to find where cores part
        mov eax, [sum]
        mov [snaps+%1*8], eax
        mov eax, [faults]
        mov [snaps+%1*8+4], eax
%endmacro

%macro MIX 1
        rol dword [sum], 5
        xor [sum], %1
%endmacro

        bits 16
        cpu 486
        org 0x100
start:
        cli
        mov [rm_seg], cs
        in al, 0x92             ; A20
        or al, 2
        out 0x92, al

        xor eax, eax
        mov ax, cs
        shl eax, 4
        mov [base], eax
        ; descriptors whose base is this segment
        mov si, gdt_based
.based:
        mov bx, [si]
        or bx, bx
        jz .based_done
        mov [bx+2], ax
        mov edx, eax
        shr edx, 16
        mov [bx+4], dl
        add si, 2
        jmp .based
.based_done:
        mov edx, eax
        add edx, tss
        mov [gdt_tss+2], dx
        shr edx, 16
        mov [gdt_tss+4], dl
        mov edx, eax
        add edx, gdt
        mov [gdtr+2], edx
        mov edx, eax
        add edx, idt
        mov [idtr+2], edx

        ; interrupt table: everything unexpected, then ours
        mov di, idt
        mov cx, 0x35
.idt:
        mov word [di], unexpected
        mov word [di+2], 0x08
        mov word [di+4], 0x8e00
        mov word [di+6], 0
        add di, 8
        loop .idt
        mov word [idt+14*8], pf_handler
        mov word [idt+13*8], gp_handler
        mov word [idt+0x30*8], exit0
        mov word [idt+0x30*8+4], 0xee00
        mov word [idt+0x31*8], unmap
        mov word [idt+0x31*8+4], 0xee00
        mov word [idt+0x32*8], readonly
        mov word [idt+0x32*8+4], 0xee00
        mov word [idt+0x33*8], window
        mov word [idt+0x33*8+4], 0xee00
        mov word [idt+0x34*8], revoke
        mov word [idt+0x34*8+4], 0xee00

        ; page directory and one page table, in the 64 KB after this segment
        mov ebx, [base]
        add ebx, 0x10fff
        and ebx, 0xfffff000
        mov [pd_lin], ebx
        mov eax, ebx
        add eax, 0x1000
        mov [pt0_lin], eax
        mov eax, ebx
        shr eax, 4
        mov es, ax
        xor di, di
        xor eax, eax
        mov cx, 2048
        cld
        rep stosd
        mov eax, [pt0_lin]
        or eax, 7
        mov [es:0], eax
        mov di, 0x1000
        mov eax, 7
        mov cx, 1024
.pt:
        mov [es:di], eax
        add eax, 0x1000
        add di, 4
        loop .pt
        mov di, 0x1000 + (T >> 12) * 4
        xor eax, eax
        mov cx, 16
        rep stosd
        push cs
        pop es

        mov dword [tss+4], stack0_top   ; esp0
        mov word [tss+8], 0x10          ; ss0
        mov word [tss+102], 104

        lgdt [gdtr]
        mov eax, [pd_lin]
        mov cr3, eax
        mov eax, cr0
        or eax, 0x80000001
        mov cr0, eax
        jmp dword 0x08:pm32

        bits 32
pm32:
        mov ax, 0x10
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov esp, stack0_top
        lidt [idtr]
        mov ax, 0x48
        ltr ax
        mov ax, 0x3b
        mov ds, ax
        mov ax, 0x43
        mov es, ax
        mov fs, ax
        mov gs, ax
        push dword 2                    ; no nested task, interrupts off
        popfd
        push dword 0x3b                 ; ss
        push dword stack3_top           ; esp
        push dword 2                    ; eflags: interrupts stay off
        push dword 0x33                 ; cs
        push dword ring3
        iretd

; ---- ring 0 ----

unexpected:
        mov ax, 0x10
        mov ds, ax
        mov dword [sum], 0xbad0bad0
exit0:
        mov ax, 0x10
        mov ds, ax
        mov ss, ax
        mov esp, stack0_top
        mov eax, cr0
        and eax, 0x7fffffff
        mov cr0, eax
        xor eax, eax
        mov cr3, eax
        jmp 0x20:pm16

; the test pages are not present again
unmap:
        pushad
        push es
        mov ax, 0x18
        mov es, ax
        mov edi, [ss:pt0_lin]
        add edi, (T >> 12) * 4
        xor eax, eax
        mov ecx, 16
        cld
        rep stosd
        mov eax, cr3
        mov cr3, eax
        pop es
        popad
        iretd

; the test pages that are present may only be read
readonly:
        pushad
        push es
        mov ax, 0x18
        mov es, ax
        mov edi, [ss:pt0_lin]
        add edi, (T >> 12) * 4
        mov ecx, 16
.page:
        and dword [es:edi], ~2
        add edi, 4
        loop .page
        mov eax, cr3
        mov cr3, eax
        pop es
        popad
        iretd

; the 4 MB at E0000000h (where DOSBox-X puts segments with limit 0, REVOKED_SEG_BASE)
; are mapped to the first 4 MB, or not mapped again
window:
        pushad
        push es
        mov ax, 0x18
        mov es, ax
        mov edi, [ss:pd_lin]
        mov eax, [ss:pt0_lin]
        or eax, 7
        xor [es:edi+(0xE0000000 >> 22)*4], eax
        mov eax, cr3
        mov cr3, eax
        pop es
        popad
        iretd

; the limit of selector 5b becomes 0, or what it was
revoke:
        xor word [ss:gdt_revoked], 0xffff
        xor byte [ss:gdt_revoked+6], 0x8f
        iretd

pf_handler:
        push eax
        push ebx
        push ds
        push es
        mov ax, 0x10
        mov ds, ax
        mov ax, 0x18
        mov es, ax
        inc dword [faults]
        mov eax, cr2
        mov ebx, [sum]
        rol ebx, 5
        xor ebx, eax
        mov [sum], ebx
        cmp dword [skip_to], 0
        je .map
        mov ebx, [skip_to]              ; the instruction never completes
        mov [esp+20], ebx
        mov dword [skip_to], 0
        jmp .done
.map:
        mov ebx, eax
        shr ebx, 12
        and eax, 0xfffff000
        or eax, 7
        push edx
        mov edx, [pt0_lin]
        mov [es:edx+ebx*4], eax
        pop edx
        mov eax, cr3
        mov cr3, eax
.done:
        pop es
        pop ds
        pop ebx
        pop eax
        add esp, 4
        iretd

; a general protection fault that a test waits for: count it and go to skip_to
gp_handler:
        push eax
        push ds
        mov ax, 0x10
        mov ds, ax
        cmp dword [skip_to], 0
        je unexpected
        inc dword [gp_faults]
        mov eax, [esp+8]                ; the error code
        MIX eax
        mov eax, [skip_to]
        mov [esp+12], eax
        mov dword [skip_to], 0
        pop ds
        pop eax
        add esp, 4
        iretd

; ---- ring 3: the tests ----

; runs one instruction that must end in a general protection fault
%macro GP 1+
        mov dword [skip_to], %%after
        %1
        mov dword [sum], 0xbad0bad0     ; it did not
        int 0x30
%%after:
%endmacro

ring3:
        ; A: a write and a read across a page boundary
        mov dword [es:T+0xffe], 0x11223344
        int 0x31
        mov eax, [es:T+0xffe]
        MIX eax

        SNAP 0
        ; B: read-modify-write, one that uses the carry
        mov dword [es:T+0x2ffe], 0x7fffffff
        int 0x31
        mov ebx, 0x01010101
        add [es:T+0x2ffe], ebx
        pushfd
        pop eax
        and eax, 0x8d5
        MIX eax
        int 0x31
        stc
        adc [es:T+0x2ffe], ebx
        mov eax, [es:T+0x2ffe]
        MIX eax
        int 0x31
        inc dword [es:T+0x2ffe]
        mov eax, 0x55aa55aa
        xchg eax, [es:T+0x2ffe]
        MIX eax
        int 0x31
        movzx ebx, byte [es:T+0x3000]
        MIX ebx
        mov eax, 0x55aa55aa
        cmp [es:T+0x2ffe], eax
        setz al
        movzx eax, al
        MIX eax

        SNAP 1
        ; C: a stack that is not there
        int 0x31
        mov edx, esp
        push es
        pop ss
        mov esp, T+0x5000
        push dword 0xcafebabe
        mov eax, 0x0badf00d
        push eax
        call .fn
        pop ebx
        pop ecx
        MIX ebx
        MIX ecx
        MIX eax
        int 0x31
        mov esp, T+0x6008
        mov esi, 0x51515151
        mov ebx, 0xb0b0b0b0
        pushad
        int 0x31
        xor esi, esi
        xor ebx, ebx
        popad
        MIX esi
        MIX ebx
        mov eax, esp
        MIX eax
        ; a push that never completes: esp must not move
        mov dword [skip_to], .skipped_push
        int 0x31
        mov esp, T+0x7000
        push eax
.skipped_push:
        mov eax, esp
        push ds
        pop ss
        mov esp, edx
        MIX eax
        jmp .strings
.fn:
        mov eax, [esp+4]
        add eax, [esp+8]
        ret

.strings:
        SNAP 2
        ; D: string instructions that fault part of the way through
        int 0x31
        mov esi, source
        mov edi, T+0x8fe0
        mov ecx, 16
        cld
        rep movsd
        MIX edi
        MIX ecx
        mov eax, [es:T+0x8ffe]
        MIX eax
        ; a copy over itself: it must go on where it faulted, not start again
        mov ecx, 16
.fill:
        mov [es:T+0xaff0+ecx-1], cl
        loop .fill
        int 0x31
        mov esi, T+0xaff0
        mov edi, T+0xaff4
        mov ecx, 24
        db 0xf3, 0x26, 0xa4             ; rep es movsb
        MIX esi
        MIX ecx
        mov eax, [es:T+0xb004]
        MIX eax
        mov eax, [es:T+0xaffc]
        MIX eax
        int 0x31
        mov edi, T+0xcff8
        mov eax, 0xa5a5a5a5
        mov ecx, 8
        rep stosd
        int 0x31
        mov esi, T+0xcffe
        db 0x26, 0xad                   ; es lodsd
        MIX eax
        MIX esi

        SNAP 3
        ; E: the FPU
        int 0x31
        fninit
        fld1
        fstp dword [es:T+0xe000]
        int 0x31
        fld dword [es:T+0xe000]
        fadd st0, st0
        fstp qword [es:T+0xeffc]
        int 0x31
        mov eax, [es:T+0xf000]
        MIX eax

        SNAP 4
        ; F: a read that never completes
        mov dword [skip_to], .skipped_read
        int 0x31
        mov eax, 0x12345678
        mov eax, [es:T]
.skipped_read:
        MIX eax

        SNAP 5
        ; G: instructions that never complete, part of the way through
        int 0x31
        mov byte [es:T+0x8000], 0       ; the first page is there, the second is not
        mov dword [skip_to], .skipped_movs
        mov esi, source
        mov edi, T+0x8fe0
        mov ecx, 16
        rep movsd
.skipped_movs:
        MIX ecx
        MIX edi
        MIX esi
        int 0x31
        mov edx, esp
        push es
        pop ss
        mov esp, T+0x6008
        mov byte [es:T+0x6000], 0
        mov dword [skip_to], .skipped_pushad
        pushad
.skipped_pushad:
        mov eax, esp
        MIX eax
        int 0x31
        mov esp, T+0x7000
        mov dword [skip_to], .skipped_push16
        push ax
.skipped_push16:
        mov eax, esp
        MIX eax
        int 0x31
        mov esp, T+0x7000
        mov dword [skip_to], .skipped_pop
        mov ebx, 0x0b0b0b0b
        pop ebx
.skipped_pop:
        mov eax, esp
        push ds
        pop ss
        mov esp, edx
        MIX eax
        MIX ebx
        int 0x31
        fninit
        fldz
        mov dword [skip_to], .skipped_fld
        fld dword [es:T+0xe000]
.skipped_fld:
        xor eax, eax
        fnstsw ax
        and eax, 0x3800                 ; still one value on the FPU stack
        MIX eax
        int 0x31
        mov dword [skip_to], .skipped_stos
        mov byte [es:T+0xc000], 0
        mov edi, T+0xcff8
        mov eax, 0x5a5a5a5a
        mov ecx, 8
        rep stosd
.skipped_stos:
        MIX ecx
        MIX edi

        SNAP 6
        ; H: the write faults after the read went well (a page that may only be
        ; read): the instruction runs again and must find the carry it started with
        mov dword [es:T+0x4000], 5
        mov dword [es:T+0x4010], 0x80000001
        int 0x32
        mov ebx, 1
        stc
        adc [es:T+0x4000], ebx
        setc al
        movzx eax, al
        MIX eax
        mov eax, [es:T+0x4000]
        MIX eax
        int 0x32
        stc
        rcl dword [es:T+0x4010], 1
        mov eax, [es:T+0x4010]
        MIX eax
        int 0x32
        clc
        sbb [es:T+0x4000], ebx
        mov eax, [es:T+0x4000]
        MIX eax

        ; I: an instruction that reaches into a page that is not there, as the
        ; first of a block and after others
        mov dword [es:T+0x1ffb], 0x78b89090     ; nop; nop; mov eax, 0x12345678; ret
        mov dword [es:T+0x1fff], 0xc3123456
        int 0x31
        mov bl, [es:T+0x1000]
        xor eax, eax
        mov edx, T+0x1ffd
        sub edx, [base]
        call edx
        MIX eax
        int 0x31
        mov bl, [es:T+0x1000]
        xor eax, eax
        mov edx, T+0x1ffb
        sub edx, [base]
        call edx
        MIX eax
        SNAP 7

        ; J: segments with limit 0
        push es
        mov ax, 0x53
        mov es, ax
        mov ebx, 0x9ae8
        mov eax, 0x13579bdf
        GP mov eax, [es:ebx]
        MIX eax
        GP mov ax, [es:bx]
        GP mov [es:ebx], eax
        GP or byte [es:0x100], 1
        GP cmp word [es:0xfffe], 0
        ; 32-bit offsets: Windows' S3 driver writes at 4B000h, into the frame buffer
        mov edi, 0x4b000
        GP mov [es:edi], eax
        GP mov [es:0x60000], ax
        GP mov eax, [es:0x3ffffc]
        GP mov al, [es:0x0ffffff0]
        GP mov al, [es:0xfffffff0]
        mov esi, source
        mov edi, 0x8000
        mov ecx, 4
        GP rep movsd
        MIX ecx
        MIX esi
        MIX edi
        mov ax, 0x53
        mov fs, ax
        mov gs, ax
        pop es                          ; a good selector again
        GP mov eax, [fs:0x20]
        GP mov [gs:0x20], eax
        int 0x31
        mov dword [es:T+0x20], 0x24682468
        mov eax, [es:T+0x20]
        MIX eax
        push es
        pop fs
        mov eax, [fs:T+0x20]
        MIX eax
        mov eax, [gp_faults]
        MIX eax
        SNAP 8

        ; K: the same selector again after the page tables or its limit changed (a
        ; core that remembers what loading a descriptor gave must notice)
        int 0x31
        mov dword [es:T], 0x31415926
        mov dword [es:T+0x40], 0x27182818
        push es
        mov ax, 0x53
        int 0x33                        ; loaded while E0000000h is mapped
        mov es, ax
        mov es, ax
        movzx ebx, byte [es:0]          ; the only byte within the limit
        MIX ebx
        int 0x33                        ; and while it is not
        mov es, ax
        GP mov ebx, [es:0x40]
        mov es, ax
        GP mov [es:0x40], ebx
        int 0x33                        ; and mapped again: the right memory
        mov es, ax
        movzx ebx, byte [es:0]
        MIX ebx
        int 0x33
        mov edx, 3
.revoked:
        mov ax, 0x5b                    ; a good segment
        mov es, ax
        mov es, ax
        mov ebx, [es:0x40]
        MIX ebx
        int 0x34                        ; taken away
        mov es, ax
        GP mov ebx, [es:0x40]
        mov es, ax
        mov fs, ax
        GP mov ebx, [fs:0x40]
        int 0x34                        ; and given back
        mov es, ax
        mov ebx, [es:0x40]
        MIX ebx
        mov fs, ax
        add [fs:0x40], edx
        dec edx
        jnz .revoked
        pop es
        push es
        pop fs
        mov eax, [es:T+0x40]
        MIX eax
        mov eax, [gp_faults]
        MIX eax
        SNAP 9
        mov eax, [faults]
        MIX eax
        int 0x30

; ---- back to real mode ----

        bits 16
pm16:
        mov ax, 0x28
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov fs, ax
        mov gs, ax
        mov eax, cr0
        and al, 0xfe
        mov cr0, eax
        db 0xea
        dw real
rm_seg: dw 0
real:
        mov ax, cs
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov sp, 0xfffe
        lidt [rm_idtr]
        sti
        mov dx, msg_sum
        mov ebx, [sum]
        call print_hex
        mov dx, msg_faults
        mov ebx, [faults]
        call print_hex
        mov dx, crlf
        mov ah, 9
        int 0x21
        mov si, snaps
.snap:
        mov dx, msg_step
        mov ebx, [si]
        call print_hex
        mov dx, msg_faults
        mov ebx, [si+4]
        call print_hex
        mov dx, crlf
        mov ah, 9
        int 0x21
        add si, 8
        cmp si, snaps_end
        jb .snap
        mov ax, 0x4c00
        int 0x21

print_hex:
        mov ah, 9
        int 0x21
        mov cx, 8
.digit:
        rol ebx, 4
        mov dl, bl
        and dl, 15
        add dl, '0'
        cmp dl, '9'
        jbe .put
        add dl, 7
.put:
        mov ah, 2
        int 0x21
        loop .digit
        ret

msg_sum:    db 'PFTEST sum=$'
msg_faults: db ' faults=$'
msg_step:   db ' after a part: sum=$'
crlf:       db 13, 10, '$'

        align 4
base:       dd 0
pd_lin:     dd 0
pt0_lin:    dd 0
sum:        dd 0
faults:     dd 0
gp_faults:  dd 0
skip_to:    dd 0
snaps:      times 16 dd 0
snaps_end:
source:     dd 0x00010203, 0x04050607, 0x08090a0b, 0x0c0d0e0f, 0x10111213, 0x14151617, 0x18191a1b, 0x1c1d1e1f
            dd 0x20212223, 0x24252627, 0x28292a2b, 0x2c2d2e2f, 0x30313233, 0x34353637, 0x38393a3b, 0x3c3d3e3f
gdtr:       dw gdt_end - gdt - 1
            dd 0
idtr:       dw 0x35 * 8 - 1
            dd 0
rm_idtr:    dw 0x3ff
            dd 0
gdt_based:  dw gdt_code0, gdt_data0, gdt_code16, gdt_data16, gdt_code3, gdt_data3, 0

        align 8
gdt:        dq 0
gdt_code0:  db 0xff, 0xff, 0, 0, 0, 0x9a, 0xcf, 0   ; 08: ring 0 code, base = this segment
gdt_data0:  db 0xff, 0xff, 0, 0, 0, 0x92, 0xcf, 0   ; 10: ring 0 data, base = this segment
            db 0xff, 0xff, 0, 0, 0, 0x92, 0xcf, 0   ; 18: ring 0 data, base 0
gdt_code16: db 0xff, 0xff, 0, 0, 0, 0x9a, 0x00, 0   ; 20: 16-bit code
gdt_data16: db 0xff, 0xff, 0, 0, 0, 0x92, 0x00, 0   ; 28: 16-bit data
gdt_code3:  db 0xff, 0xff, 0, 0, 0, 0xfa, 0xcf, 0   ; 33: ring 3 code, base = this segment
gdt_data3:  db 0xff, 0xff, 0, 0, 0, 0xf2, 0xcf, 0   ; 3b: ring 3 data, base = this segment
            db 0xff, 0xff, 0, 0, 0, 0xf2, 0xcf, 0   ; 43: ring 3 data, base 0
gdt_tss:    db 0x67, 0x00, 0, 0, 0, 0x89, 0x00, 0   ; 48: task state segment
            db 0x00, 0x00, 0, 0, 0x20, 0xf2, 0x40, 0  ; 53: ring 3 data, base T, limit 0
gdt_revoked: db 0xff, 0xff, 0, 0, 0x20, 0xf2, 0xcf, 0  ; 5b: ring 3 data, base T, limit set by revoke
gdt_end:

        align 4
tss:        times 104 db 0
idt:        times 0x35 * 8 db 0
            times 512 db 0
stack3_top:
            times 512 db 0
stack0_top:
