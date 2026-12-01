; 8086 floppy bootstrap for a kernel image and its second-stage loader.

	cpu	8086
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
.hang:
	cli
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
console:	db	0
nloader:	dw	0
nimage:		dw	0
		dw	0xaa55
