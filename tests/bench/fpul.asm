 cpu 386
 bits 16
 org 100h
 fninit
 fld1
 fld1
 mov ebp,3000
.o: mov cx,1000
.l:     fmul st0, st1
        fadd st0, st1
        fmul st0, st1
        fsub st0, st1
        dec cx
        jnz .l
 dec ebp
 jnz .o
 mov ax,4c00h
 int 21h
