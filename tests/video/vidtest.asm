; VIDTEST: draws a fixed pattern in the mode given on the command line, waits three seconds and exits.
;   1: mode 13h (chained 256 colours)   2: mode X (unchained, planes)   3: VESA 101h 640x480x256 (banked)
    bits 16
    cpu 386
    org 0x100
    mov al, [0x82]
    cmp al, '2'
    je modex
    cmp al, '3'
    je vesa
    mov ax, 0x13
    int 0x10
    mov ax, 0xa000
    mov es, ax
    xor di, di
    xor dx, dx              ; y
.row:
    xor cx, cx              ; x
.px:
    mov al, cl
    xor al, dl
    add al, dh
    stosb
    inc cx
    cmp cx, 320
    jb .px
    inc dx
    cmp dx, 200
    jb .row
    jmp wait_forever
modex:
    mov ax, 0x13
    int 0x10
    mov dx, 0x3c4
    mov ax, 0x0604          ; unchain
    out dx, ax
    mov dx, 0x3d4
    mov ax, 0x0014          ; underline off: byte mode addressing
    out dx, ax
    mov ax, 0xe317
    out dx, ax
    mov ax, 0xa000
    mov es, ax
    xor bx, bx              ; plane
.plane:
    mov dx, 0x3c4
    mov al, 2
    mov ah, 1
    mov cl, bl
    shl ah, cl
    out dx, ax
    xor di, di
    xor si, si              ; y
.mrow:
    xor cx, cx              ; x/4
.mpx:
    mov al, cl
    shl al, 2
    add al, bl
    mov dx, si
    xor al, dl
    stosb
    inc cx
    cmp cx, 80
    jb .mpx
    inc si
    cmp si, 200
    jb .mrow
    inc bx
    cmp bx, 4
    jb .plane
    jmp wait_forever
vesa:
    mov ax, 0x4f02
    mov bx, 0x101
    int 0x10
    mov ax, 0xa000
    mov es, ax
    xor bp, bp              ; bank
.bank:
    mov ax, 0x4f05
    xor bx, bx
    mov dx, bp
    int 0x10
    xor di, di
.fill:
    mov ax, di
    xor al, ah
    add ax, bp
    stosb
    or di, di
    jnz .fill
    inc bp
    cmp bp, 5
    jb .bank
wait_forever:
    xor ax, ax
    int 0x1a                ; ticks in cx:dx
    mov bx, dx
    add bx, 55              ; three seconds
.tick:
    hlt
    xor ax, ax
    int 0x1a
    cmp dx, bx
    jne .tick
    ret
