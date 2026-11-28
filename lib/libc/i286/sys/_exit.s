; _exit(status): the exit system call, which does not return.

	cpu	286
	bits	16
	section	.text
	global	__exit
__exit:
	mov	ax,1
	int	0x80
	jmp	__exit
