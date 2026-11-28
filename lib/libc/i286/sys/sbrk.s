; brk(addr) and sbrk(incr), as pdp/sys/brk.s and sbrk.s: the kernel's
; sbrk call sets the break to the address it is given; curbrk is where
; it is now, starting at the end of the program's bss (_end, from ld),
; and minbrk is as low as brk may set it.

	cpu	286
	bits	16
	section	.data
	global	curbrk, minbrk
	extern	_end
curbrk:	dw	_end
minbrk:	dw	_end

	section	.text
	global	_sbrk, _brk
	extern	cerror

; sbrk(incr): the old break, the break moved by incr.
_sbrk:
	mov	bx,sp
	mov	ax,[bx+2]
	test	ax,ax
	jz	.same
	add	ax,[curbrk]
	push	ax
	push	ax			; where the kernel expects a return address
	mov	ax,69
	int	0x80
	jc	.err
	add	sp,4
	mov	bx,sp
	mov	ax,[curbrk]
	mov	cx,[bx+2]
	add	[curbrk],cx
	ret
.same:
	mov	ax,[curbrk]
	ret
.err:
	add	sp,4
	jmp	cerror

; brk(addr): 0, the break at addr (at least minbrk).
_brk:
	mov	bx,sp
	mov	ax,[bx+2]
	cmp	ax,[minbrk]
	jae	.ok
	mov	ax,[minbrk]
.ok:
	push	ax
	push	ax
	mov	ax,69
	int	0x80
	jc	.err
	pop	ax
	pop	ax
	mov	[curbrk],ax
	xor	ax,ax
	ret
.err:
	add	sp,4
	jmp	cerror
