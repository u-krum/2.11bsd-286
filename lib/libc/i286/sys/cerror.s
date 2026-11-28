; cerror.s - where a failed system call's stub goes (upstream's x_error,
; in pdp/sys/_exit.s): the error number from ax to errno, and -1 returned,
; in dx too, so that a call returning a long returns -1L.

	cpu	286
	bits	16
	section	.text
	global	cerror
	common	_errno 2
cerror:
	mov	[_errno],ax
	mov	ax,-1
	mov	dx,-1
	ret
