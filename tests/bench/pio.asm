; PIO R|W|N: 4 MB from or to sector 98304 of the primary master by READ/WRITE MULTIPLE in DOS (nasm -f bin -o PIO.COM). W OVERWRITES THE DISK
org 100h
; R = PIO READ MULTIPLE 256 sectors x32 (4 MB), 16 per block ; W = same, writes ; N = nothing
 cld
 mov al,[82h]
 mov [mode],al
 cmp al,'N'
 je ok
 mov dx,1F6h
 mov al,0E0h
 out dx,al
 call rdy
 mov dx,1F2h
 mov al,16
 out dx,al
 mov dx,1F7h
 mov al,0C6h
 out dx,al
 call rdy
 mov bp,32
.cmd: mov dx,1F2h
 xor al,al
 out dx,al
 inc dx
 out dx,al
 inc dx
 mov al,[mid]
 out dx,al
 inc byte [mid]
 inc dx
 mov al,1
 out dx,al
 inc dx
 mov al,0E0h
 out dx,al
 inc dx
 mov al,0C4h
 cmp byte [mode],'W'
 jne .g
 inc al
.g: out dx,al
 mov si,16
.l: mov dx,1F7h
.w: in al,dx
 test al,80h
 jnz .w
 test al,1
 jnz err
 test al,8
 jz .w
 mov cx,4096
 mov dx,1F0h
 cmp byte [mode],'W'
 je .o
 mov di,2000h
 rep insw
 jmp .n
.o: push si
 mov di,2000h
 mov cx,4096
 mov ax,[cnt]
.f: stosw
 add ax,40503
 loop .f
 mov [cnt],ax
 mov cx,4096
 mov dx,1F0h
 mov si,2000h
 rep outsw
 pop si
.n: dec si
 jnz .l
 call rdy
 dec bp
 jnz .cmd
ok: mov dx,m1
 jmp say
err: mov dx,m2
say: mov ah,9
 int 21h
 ret
rdy: mov dx,1F7h
.r: in al,dx
 test al,80h
 jnz .r
 ret
mid db 80h
mode db 0
cnt dw 1
m1 db 'OK$'
m2 db 'ERR$'
