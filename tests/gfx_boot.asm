; tests/gfx_boot.asm -- boot sectors that draw in a graphics mode.  1.1.0.
; tests/make_gfx_boot.py assembles one for each mode; what Retro PC shows
; was compared with QEMU's screen, pixel for pixel, before the checksums in
; tests/gfx_boot.h were written down.
org 0x7C00
bits 16
xor ax,ax
mov ds,ax
mov ss,ax
mov sp,0x7C00
mov ax,MODE
int 0x10
; diagonal colour bars with INT 10h AH=0Ch: 120 x 60
xor dx,dx
l1: xor cx,cx
l2: mov ax,cx
add ax,dx
shr ax,2
mov ah,0x0C
xor bh,bh
int 0x10
inc cx
cmp cx,120
jb l2
inc dx
cmp dx,60
jb l1
; text
mov ah,2
xor bh,bh
mov dx,0x0A03
int 0x10
mov si,msg
t: lodsb
or al,al
jz e
mov ah,0x0E
mov bx,0x000E
int 0x10
jmp t
e:
%ifdef MODEX
; the unchained 320x240 of the games: square pixels, four planes
mov dx,0x3C4
mov ax,0x0604
out dx,ax
mov ax,0x0100
out dx,ax
mov dx,0x3C2
mov al,0xE3
out dx,al
mov dx,0x3C4
mov ax,0x0300
out dx,ax
mov dx,0x3D4
mov al,0x11
out dx,al
inc dx
in al,dx
and al,0x7F
out dx,al
dec dx
mov si,crtc
mov cx,10
c: lodsw
out dx,ax
loop c
mov ax,0xA000
mov es,ax
mov dx,0x3C4
mov bl,1
pl: mov al,2
mov ah,bl
out dx,ax
mov di,0
mov cx,80*240
pi: mov ax,di
add al,bl
stosb
loop pi
shl bl,1
cmp bl,16
jne pl
%elif MODE = 0x13
mov ax,0xA000
mov es,ax
mov di,120*320
mov cx,320*40
p: mov ax,di
shr ax,1
stosb
loop p
%elif MODE > 6
; write mode 2 and set/reset, with the bit mask, then a latch copy
mov ax,0xA000
mov es,ax
mov dx,0x3CE
mov ax,0x0205
out dx,ax
mov ax,0x3C08
out dx,ax
mov di,8000
mov cx,4000
p: mov ax,cx
and al,15
mov ah,[es:di]
stosb
loop p
mov ax,0x0105
out dx,ax
mov ax,0xFF08
out dx,ax
mov ax,es
mov ds,ax
mov si,0
mov di,12000
mov cx,3000
rep movsb
mov ax,0x0005
out dx,ax
mov ax,0x1803     ; XOR
out dx,ax
mov ax,0x0500
out dx,ax
mov ax,0x0F01
out dx,ax
mov di,10000
mov cx,1000
q: mov al,[es:di]
stosb
loop q
%else
mov ax,0xB800
mov es,ax
mov di,120*40
mov cx,1600
p: mov ax,di
stosb
loop p
%endif

h: nop
jmp h
%ifdef MODEX
crtc: dw 0x0D06,0x3E07,0x4109,0xEA10,0xAC11,0xDF12,0x0014,0xE715,0x0616,0xE317
%endif
msg: db "Retro PC 0123",0
times 510-($-$$) db 0
dw 0xAA55
