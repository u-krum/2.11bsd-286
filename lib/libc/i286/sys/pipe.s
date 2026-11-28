; pipe(fds): the two descriptors come back in ax and dx.

	cpu	286
	bits	16
	section	.text
	global	_pipe
	extern	cerror
_pipe:
	mov	ax,42
	int	0x80
	jc	.err
	mov	bx,sp
	mov	bx,[bx+2]
	mov	[bx],ax
	mov	[bx+2],dx
	xor	ax,ax
	ret
.err:
	jmp	cerror
