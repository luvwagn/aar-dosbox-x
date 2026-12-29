; DSKSPD S|R: read-only disk speed test (nasm -f bin -o DSKSPD.COM)
; S = 128 x 32 KB in a row by INT 13h (4 MB from sector 400000); R = 1500 scattered sectors
org 100h
 cld
 mov [dap+6],ds
 mov al,[82h]
 cmp al,'R'
 je rnd
 mov bp,128
.a: call rd
 jc err
 add word [dap+8],64
 adc word [dap+10],0
 dec bp
 jnz .a
 jmp ok
rnd: mov word [dap+2],1
 mov bp,1500
.b: call rd
 jc err
 mov ax,[seed]
 mov cx,25173
 mul cx
 add ax,13849
 mov [seed],ax
 mov [dap+8],ax
 xor cx,cx
 mov cl,ah
 and cl,15
 mov [dap+10],cx
 dec bp
 jnz .b
ok: mov ah,0
 int 1ah
 mov bx,dx
.t: mov ah,0
 int 1ah
 sub dx,bx
 cmp dx,45
 jb .t
 mov dx,[sum]
 mov cx,4
 mov di,m1+3
.h: rol dx,4
 mov al,dl
 and al,15
 add al,'0'
 cmp al,'9'
 jbe .i
 add al,7
.i: stosb
 loop .h
 mov dx,m1
 jmp say
err: mov dx,m2
say: mov ah,9
 int 21h
 ret
rd: push ds
 pop es
 mov ah,42h
 mov dl,80h
 mov si,dap
 int 13h
 ; checksum of what came in
 pushf
 mov si,2000h
 mov cx,[dap+2]
 xchg ch,cl
 xor dx,dx
.c: lodsw
 add dx,ax
 rol dx,1
 loop .c
 add [sum],dx
 popf
 ret
seed dw 1
sum dw 0
dap: db 10h,0
 dw 64,2000h,0
 dd 400000,0
m1 db 'OK 0000',13,10,'$'
m2 db 'ERR$'
