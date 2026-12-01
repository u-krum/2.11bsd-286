; netasm.asm - the network's assembly: byte order, and the Internet
; checksum's inner loop (pdp/net_xxx.s and in_cksum.c's). In code segment 0.

#ifdef I8086
	cpu	8086
#else
	cpu	286
#endif
	bits	16
	section	.text

; u_short htons(x), ntohs(x): the network's order is the high byte first.
	global	_htons, _ntohs
_htons:
_ntohs:
	mov	bx,sp
	mov	ax,[bx+2]
	xchg	al,ah
	ret

; u_long htonl(x), ntohl(x): all four bytes turned about. A long is passed
; low word first and returned with its low word in ax, its high in dx.
	global	_htonl, _ntohl
_htonl:
_ntohl:
	mov	bx,sp
	mov	dx,[bx+2]
	xchg	dl,dh
	mov	ax,[bx+4]
	xchg	al,ah
	ret

; u_int in_ckbuf(sum, p, n): the ones' complement sum of sum and the n
; bytes at p, taken as words; an odd last byte is a word's low byte.
	global	_in_ckbuf
_in_ckbuf:
	push	bp
	mov	bp,sp
	push	si
	mov	si,[bp+6]
	mov	cx,[bp+8]
	mov	dx,[bp+4]
	mov	bx,cx
	shr	cx,1
	jz	.odd
	cld
	clc
.word:
	lodsw
	adc	dx,ax
	loop	.word
	adc	dx,0
.odd:
	test	bl,1
	jz	.done
	lodsb
	xor	ah,ah
	add	dx,ax
	adc	dx,0
.done:
	mov	ax,dx
	pop	si
	pop	bp
	ret

; insw(port, p, n), outsw(port, p, n): n words between a port and the data
; segment.
	global	_insw, _outsw
_insw:
	push	bp
	mov	bp,sp
	push	di
	push	es
	mov	ax,ds
	mov	es,ax
	mov	dx,[bp+4]
	mov	di,[bp+6]
	mov	cx,[bp+8]
	cld
	db	0xf3,0x6d		; rep insw (as has no string I/O)
	pop	es
	pop	di
	pop	bp
	ret

_outsw:
	push	bp
	mov	bp,sp
	push	si
	mov	dx,[bp+4]
	mov	si,[bp+6]
	mov	cx,[bp+8]
	cld
	db	0xf3,0x6f		; rep outsw
	pop	si
	pop	bp
	ret
