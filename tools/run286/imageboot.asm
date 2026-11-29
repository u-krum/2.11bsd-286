; Bootstrap for a B286EXE image.  The loader and image are separate disk
; extents; run286.py patches their sector counts into the last four bytes,
; and the console to use into the byte before them.

	cpu	286
	bits	16
	org	0x7c00

SPT	equ	18
LOADER	equ	0x0800
IMAGE	equ	0x6000
TRIES	equ	3

start:
	cli
	cld
	xor	ax,ax
	mov	ds,ax
	mov	es,ax
	mov	ss,ax
	mov	sp,0x7c00
	sti
	mov	[drive],dl

	mov	ax,LOADER
	mov	es,ax
	mov	si,1
	mov	cx,[nloader]
	call	load
	mov	ax,IMAGE
	mov	es,ax
	mov	cx,[nimage]
	call	load
	jmp	LOADER:0

; Load cx sectors from LBA si to es:0.  Read one sector at a time so no
; request crosses a track or a 64K DMA boundary.
load:
	jcxz	.done
.next:
	push	cx
	mov	ax,si
	xor	dx,dx
	mov	bx,SPT
	div	bx
	mov	cl,dl
	inc	cl
	xor	dx,dx
	mov	bx,2
	div	bx
	mov	ch,al
	mov	dh,dl
	mov	dl,[drive]
	xor	bx,bx
	mov	di,TRIES
.try:
	mov	ax,0x0201
	int	0x13
	jnc	.ok
	xor	ah,ah
	int	0x13
	dec	di
	jnz	.try
	mov	al,'!'
	out	0xe9,al
	mov	al,0x7f
	out	0xf4,al
.hang:	cli
	hlt
	jmp	.hang
.ok:
	mov	ax,es
	add	ax,512/16
	mov	es,ax
	inc	si
	pop	cx
	loop	.next
.done:
	ret

drive:	db	0
	times	0x1f9-($-$$) db 0
; The console the system is to use, at 0:0x7df9, where the kernel reads it
; (sys/i286/cons.c): 0 the screen and keyboard, 1 the first serial port.
; run286.py sets it.
console: db	0
nloader:	dw	0
nimage:		dw	0
		dw	0xaa55
