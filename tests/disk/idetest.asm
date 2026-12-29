; IDETEST: writes and reads the primary master with PIO commands. OVERWRITES THE DISK.
; Used by tests/disk/run_idetest.py, which checks the image afterwards. The disk has 20160 sectors.
;   1. WRITE MULTIPLE (16 per block), 48 sectors at 1000, REP OUTSW from an odd address; read back with REP
;      INSW and compared, then read back word by word with IN and compared
;   2. WRITE SECTORS, 64 sectors at 2000, stopped after 10 by a software reset
;   3. WRITE SECTORS, 8 sectors at 20157, 3 before the end of the disk: must end with an error
;   4. WRITE SECTORS, 64 sectors at 3000, 5 sent, then IDENTIFY DEVICE
; Word w of sector number n is n*31+w*7 (16 bit); the numbers start at 0, 100, 200 and 300 in the parts.
 org 100h
 cld
 mov dx,1F6h
 mov al,0E0h
 out dx,al
 call ready
 mov dx,1F2h
 mov al,16
 out dx,al
 mov al,0C6h             ; SET MULTIPLE MODE
 call cmd
 call ready
; 1
 mov ax,1000
 mov cl,48
 call regs
 mov al,0C5h
 call cmd
 mov bp,3
.w1: call drq
 mov di,buf+1
 mov cx,16
 call fill
 mov si,buf+1
 mov cx,4096
 mov dx,1F0h
 rep outsw
 dec bp
 jnz .w1
 call ready
 test al,1
 jnz fail1
 mov word [num],0
 mov ax,1000
 mov cl,48
 call regs
 mov al,0C4h
 call cmd
 mov bp,3
.r1: call drq
 mov di,buf+1
 mov cx,4096
 mov dx,1F0h
 rep insw
 call check
 dec bp
 jnz .r1
 mov word [num],0
 mov ax,1000
 mov cl,48
 call regs
 mov al,20h              ; one sector per block, IN instead of REP INSW
 call cmd
 mov bp,3
.r2: mov di,buf+1
 mov si,16
.s2: call drq
 mov cx,256
 mov dx,1F0h
.i2: in ax,dx
 stosw
 loop .i2
 dec si
 jnz .s2
 call check
 dec bp
 jnz .r2
; 2
 mov word [num],100
 mov ax,2000
 mov cl,64
 mov si,10
 call some
 mov dx,3F6h
 mov al,4
 out dx,al
 mov cx,2000
.d: in al,dx
 loop .d
 xor al,al
 out dx,al
 call ready
 mov dx,1F6h
 mov al,0E0h
 out dx,al
; 3
 mov word [num],200
 mov ax,20157
 mov cl,8
 mov si,3
 call some
 call wait1              ; the fourth sector: either not asked for, or refused
 test al,8
 jz .e3
 mov si,1
 call more
 call wait1
.e3: test al,1
 jz fail3
; 4
 mov word [num],300
 mov ax,3000
 mov cl,64
 mov si,5
 call some
 mov al,0ECh
 call cmd
 call wait1
 mov dx,ok
 jmp say
fail1: mov dx,f1
 jmp say
fail3: mov dx,f3
say: mov ah,9
 int 21h
 mov ax,4C00h
 int 21h

some: call regs          ; AX = LBA, CL = sectors, SI = how many are sent
 mov al,30h
 call cmd
more: call drq
 mov di,buf
 mov cx,1
 call fill
 push si
 mov si,buf
 mov cx,256
 mov dx,1F0h
 rep outsw
 pop si
 dec si
 jnz more
 ret
regs: push ax
 mov dx,1F2h
 mov al,cl
 out dx,al
 pop ax
 inc dx
 out dx,al
 inc dx
 mov al,ah
 out dx,al
 inc dx
 xor al,al
 out dx,al
 inc dx
 mov al,0E0h
 out dx,al
 ret
cmd: mov dx,1F7h
 out dx,al
 ret
ready: mov dx,1F7h
.r: in al,dx
 test al,80h
 jnz .r
 ret
wait1: call ready
 test al,9
 jz wait1
 ret
drq: call ready
 test al,1
 jnz fail1
 test al,8
 jz drq
 ret
fill: push cx            ; CX sectors at DI
 mov ax,[num]
 inc word [num]
 mov dx,31
 mul dx
 mov cx,256
.f: stosw
 add ax,7
 loop .f
 pop cx
 loop fill
 ret
check: push si           ; 16 sectors at buf+1
 mov si,buf+1
 mov cx,16
.c: push cx
 mov ax,[num]
 inc word [num]
 mov dx,31
 mul dx
 mov cx,256
.k: cmp ax,[si]
 jne fail1
 add si,2
 add ax,7
 loop .k
 pop cx
 loop .c
 pop si
 ret
num dw 0
ok db 'IDETEST OK$'
f1 db 'IDETEST FAILED: data$'
f3 db 'IDETEST FAILED: no error past the end$'
 align 16
buf:
