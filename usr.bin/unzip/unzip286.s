; unzip's CRC-32 for the 286: the compiler shifts a long a bit at a time,
; and every byte of every file goes through here.  The C is in unzip.c,
; for a host.
;
; crc_update(cp, p, n): *cp, a long, carried over the n bytes at p, with
; the table crc_tab[256] of longs that unzip.c makes.  docs/ABI.md
; section 4: si, di and bp kept.

	cpu	286
	bits	16
	section	.text
	global	_crc_update
	extern	_crc_tab

_crc_update:
	push	bp
	mov	bp,sp
	push	si
	push	di
	mov	bx,[bp+4]
	mov	ax,[bx]		; dx:ax = the CRC
	mov	dx,[bx+2]
	mov	si,[bp+6]
	mov	cx,[bp+8]
	jcxz	.done
.byte:
	mov	bl,al
	xor	bl,[si]
	xor	bh,bh
	shl	bx,2
	mov	al,ah		; dx:ax >>= 8
	mov	ah,dl
	mov	dl,dh
	xor	dh,dh
	xor	ax,[_crc_tab+bx]
	xor	dx,[_crc_tab+bx+2]
	inc	si
	loop	.byte
.done:
	mov	bx,[bp+4]
	mov	[bx],ax
	mov	[bx+2],dx
	pop	di
	pop	si
	pop	bp
	ret
