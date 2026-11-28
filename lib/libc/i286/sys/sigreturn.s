; sigreturn(scp): back to the context a signal interrupted, or to a
; longjmp's. The PDP-11's also switched overlays; the 286 has none.

	cpu	286
	bits	16
	section	.text
	global	_sigreturn
	extern	cerror
_sigreturn:
	mov	ax,103
	int	0x80
	jmp	cerror
