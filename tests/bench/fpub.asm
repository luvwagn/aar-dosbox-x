; FPUB.COM: a fixed amount of x87 work (a rotate-and-project loop like a 3D
; game's: loads, multiplies, adds, a divide, a compare, a float store and an
; integer store), for counting host instructions. Prints the final sum.
        cpu 386
        bits 16
        org 100h
        finit
        fldz                            ; the running sum
        mov ecx, 1000000
.l:     fld dword [x]                   ; x
        fmul dword [cosa]               ; x*cos
        fld dword [y]
        fmul dword [sina]               ; y*sin
        fsubp st1, st0                  ; x' = x*cos - y*sin
        fld dword [x]
        fmul dword [sina]
        fld dword [y]
        fmul dword [cosa]
        faddp st1, st0                  ; y' = x*sin + y*cos
        fld qword [z]
        fadd qword [one]                ; z+1
        fdivr dword [scale]             ; scale/(z+1)
        fmul st2, st0                   ; x'' = x' * s
        fmulp st1, st0                  ; y'' = y' * s
        fcom st1
        fnstsw ax
        sahf
        jb .le
        fxch st1
.le:    fistp dword [iy]                ; one coordinate as an integer
        fst dword [x]                   ; the other back as the next x
        fmul dword [small]              ; a little of it
        faddp st1, st0                  ; into the sum
        mov eax, [iy]
        and eax, 7
        add eax, 3
        mov [n], eax
        fild dword [n]
        fstp dword [y]
        dec ecx
        jnz .l
        fistp qword [sum]
        mov eax, [sum]
        xor eax, [x]
        xor eax, [iy]
        mov cx, 8
.h:     rol eax, 4
        mov dl, al
        and dl, 15
        add dl, '0'
        cmp dl, '9'
        jbe .d
        add dl, 7
.d:     push eax
        mov ah, 2
        int 21h
        pop eax
        loop .h
        mov ax, 4c00h
        int 21h
x:      dd 1.5
y:      dd 2.25
z:      dq 3.0
one:    dq 1.0
sina:   dd 0.6
cosa:   dd 0.8
scale:  dd 2.0
small:  dd 0.001
iy:     dd 0
n:      dd 0
sum:    dq 0
