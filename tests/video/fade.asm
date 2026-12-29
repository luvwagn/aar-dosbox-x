; FADE.COM: fills mode 13h with colour 1, then turns that colour red without touching
; the pixels. The screen must go from blue to red (it stayed blue with indexed output
; until 29 December 2026). nasm -f bin -o FADE.COM fade.asm
org 100h
 mov ax,13h
 int 10h
 mov ax,0a000h
 mov es,ax
 xor di,di
 mov cx,64000
 mov al,1
 rep stosb
 mov cx,8        ; ~0.45 s
 call wt
 mov dx,3c8h     ; colour 1 = red, the pixels stay
 mov al,1
 out dx,al
 inc dx
 mov al,63
 out dx,al
 xor al,al
 out dx,al
 out dx,al
 mov cx,20
 call wt
 mov ax,3
 int 10h
 ret
wt: mov ah,0
 push cx
 int 1ah
 pop cx
 mov bx,dx
 add bx,cx
.l: push bx
 mov ah,0
 int 1ah
 pop bx
 cmp dx,bx
 jb .l
 ret
