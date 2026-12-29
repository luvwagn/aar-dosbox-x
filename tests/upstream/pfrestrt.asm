; PFRESTRT.COM: instructions that take a page fault at their write and are run
; again. Enters 32-bit protected mode with paging (it must be started from
; plain real-mode DOS: no EMM386), write-protects one page, and lets one
; instruction at a time write to it. The fault handler makes the page writable
; and returns, so the instruction runs a second time; registers, memory and
; carry must be what one run would have given. One line per instruction: PASS
; or FAIL. The last line: CMPXCHG8B in the fault handler itself must work
; (cputype=pentium or later); with core=dynamic that handler is run by the
; full core, which does not have the instruction.
;   nasm -f bin -o PFRESTRT.COM pfrestrt.asm
        cpu 586
        bits 16
        org 100h
NTEST   equ 7

start:  cld
        mov [realptr+2], cs
        mov [save_sp], sp
        xor eax, eax
        mov ax, cs
        shl eax, 4
        mov [base], eax
        mov bx, gdt+8
.d:     mov eax, [base]
        mov [bx+2], ax
        shr eax, 16
        mov [bx+4], al
        mov [bx+7], ah
        add bx, 8
        cmp bx, gdt_end
        jb .d
        mov eax, [base]
        add eax, gdt
        mov [gdtr+2], eax
        mov eax, [base]
        add eax, idt
        mov [idtr+2], eax
        cli
        lgdt [gdtr]
        mov eax, cr0
        or al, 1
        mov cr0, eax
        jmp dword 8:pm_entry

        bits 32
pm_entry:
        mov ax, 10h
        mov ds, ax
        mov es, ax
        mov ss, ax
        movzx esp, sp
        ; behind the segment: a page directory, a page table (the first 4 MB
        ; onto themselves) and the page the tests write to
        mov eax, [base]
        add eax, 10fffh
        and eax, 0fffff000h
        mov [pagedir], eax
        mov edi, eax
        sub edi, [base]
        push edi
        xor eax, eax
        mov ecx, 3*1024
        rep stosd
        pop edi
        mov eax, [pagedir]
        add eax, 1007h
        mov [edi], eax
        add edi, 1000h
        mov [pagetab], edi
        mov eax, 7
        mov ecx, 1024
.p:     mov [edi], eax
        add eax, 1000h
        add edi, 4
        dec ecx
        jnz .p
        mov [page], edi         ; the test page, as an offset in our segment
        lidt [idtr]
        mov eax, [pagedir]
        mov cr3, eax
        mov eax, cr0
        or eax, 80010000h       ; paging, and WP: read-only counts in ring 0
        mov cr0, eax
        jmp short .on
.on:

; --- XCHG: memory 11111111h, register 22222222h
        call protect
        mov dword [edi], 11111111h      ; (faults too: the handler unprotects)
        call protect
        mov ebx, 22222222h
        xchg [edi], ebx
        cmp ebx, 11111111h
        jne .f0
        cmp dword [edi], 22222222h
.f0:    sete [result+0]

; --- XADD: memory 5, register 3 -> memory 8, register 5
        mov dword [edi], 5
        call protect
        mov ebx, 3
        xadd [edi], ebx
        cmp ebx, 5
        jne .f1
        cmp dword [edi], 8
.f1:    sete [result+1]

; --- ADC with the carry clear: 1 + FFFFFFFFh + 0 = 0
        mov dword [edi], 1
        call protect
        xor eax, eax
        cmp eax, eax
        adc dword [edi], 0ffffffffh
        cmp dword [edi], 0
        sete [result+2]

; --- SBB with the carry clear: 1 - 2 - 0 = FFFFFFFFh
        mov dword [edi], 1
        call protect
        xor eax, eax
        cmp eax, eax
        sbb dword [edi], 2
        cmp dword [edi], 0ffffffffh
        sete [result+3]

; --- INC keeps the carry (clear)
        mov dword [edi], 1
        call protect
        mov eax, 5
        cmp eax, eax
        inc dword [edi]
        setnc [result+4]

; --- DEC keeps the carry (clear)
        mov dword [edi], 1
        call protect
        mov eax, 5
        cmp eax, eax
        dec dword [edi]
        setnc [result+5]

; --- CMPXCHG8B in the fault handler
        mov byte [result+6], 1
        mov byte [cx8], 1
        call protect
        mov esi, qword1
        movsd                   ; (a string instruction: the recompiler's
        mov byte [cx8], 0       ;  page fault inside one is the nested kind)

        mov eax, cr0
        and eax, 7ffeffffh
        mov cr0, eax
        jmp short .off
.off:   xor eax, eax
        mov cr3, eax
        jmp 18h:back16

; the test page read-only; EDI = its offset
protect:
        push eax
        push ebx
        mov edi, [page]
        mov eax, [base]
        add eax, edi
        shr eax, 12
        mov ebx, [pagetab]
        and dword [ebx+eax*4], ~2
        invlpg [edi]
        pop ebx
        pop eax
        ret

pagefault:
        push eax
        push ebx
        cmp byte [cx8], 0
        je .plain
        push ecx
        push edx
        mov eax, [qword1]
        mov edx, [qword1+4]
        mov ebx, 12345678h
        mov ecx, 9abcdef0h
        cmpxchg8b [qword1]
        pop edx
        pop ecx
.plain: mov eax, cr2
        shr eax, 12
        mov ebx, [pagetab]
        or dword [ebx+eax*4], 2
        mov eax, cr2
        sub eax, [base]
        invlpg [eax]
        pop ebx
        pop eax
        add esp, 4
        iretd

; invalid opcode: only the CMPXCHG8B above can be it. Noted, and stepped over.
badop:  mov byte [result+6], 0
        add dword [esp], 7
        iretd

        bits 16
back16: mov ax, 20h
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov eax, cr0
        and al, 0feh
        mov cr0, eax
        jmp far [cs:realptr]
back_real:
        lidt [cs:realidt]
        mov ax, cs
        mov ds, ax
        mov es, ax
        mov ss, ax
        mov sp, [save_sp]
        sti
        cld
        xor si, si
.l:     mov bx, si
        add bx, bx
        mov dx, [names+bx]
        mov ah, 9
        int 21h
        mov dx, pass
        cmp byte [result+si], 0
        jne .p
        mov dx, fail
.p:     mov ah, 9
        int 21h
        inc si
        cmp si, NTEST
        jb .l
        mov ax, 4c00h
        int 21h

pass:   db 'PASS', 13, 10, '$'
fail:   db 'FAIL', 13, 10, '$'
names:  dw n0, n1, n2, n3, n4, n5, n6
n0:     db 'XCHG [mem],reg after a write fault:       $'
n1:     db 'XADD [mem],reg after a write fault:       $'
n2:     db 'ADC [mem],imm after a write fault:        $'
n3:     db 'SBB [mem],imm after a write fault:        $'
n4:     db 'INC [mem] keeps CF after a write fault:   $'
n5:     db 'DEC [mem] keeps CF after a write fault:   $'
n6:     db 'CMPXCHG8B inside the page fault handler:  $'
result: times NTEST db 0
cx8:    db 0
        align 4
qword1: dd 1, 2
base:   dd 0
pagedir: dd 0
pagetab: dd 0
page:   dd 0
save_sp: dw 0
realptr: dw back_real, 0
realidt: dw 3ffh
        dd 0
idtr:   dw 15*8-1
        dd 0
gdtr:   dw gdt_end-gdt-1
        dd 0
        align 8
idt:    times 6 dq 0
        dw badop, 8, 8e00h, 0           ; 6: invalid opcode
        times 7 dq 0
        dw pagefault, 8, 8e00h, 0       ; 14: page fault
gdt:    dq 0
        dw 0ffffh, 0, 9a00h, 00cfh      ; 08: 32-bit code
        dw 0ffffh, 0, 9200h, 00cfh      ; 10: 32-bit data
        dw 0ffffh, 0, 9a00h, 0          ; 18: 16-bit code
        dw 0ffffh, 0, 9200h, 0          ; 20: 16-bit data
gdt_end:
