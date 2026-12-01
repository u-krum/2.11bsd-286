; sigaction(sig, act, oact), as pdp/sys/sigaction.s: the kernel's takes
; the address of the signal trampoline first (sys/kern_sig2.c), and
; sendsig() (sys/ia16/machdep.c) starts a caught signal's handler through
; it, with the handler's address in ax and the handler's arguments, the
; signal number, a code and the context, at sp. The trampoline calls the
; handler, and gives the context to sigreturn, which does not return.

	cpu	286
	bits	16
	section	.text
	global	_sigaction
	extern	cerror, _sigreturn

_sigaction:
	mov	bx,sp
	push	word [bx+6]
	push	word [bx+4]
	push	word [bx+2]
	push	sigtramp
	push	word [bx]		; where the kernel expects a return address
	mov	ax,31
	int	0x80
	jc	.err
	add	sp,10
	ret
.err:
	add	sp,10
	jmp	cerror

sigtramp:
	call	ax
	mov	bx,sp
	push	word [bx+4]		; the context
	call	_sigreturn
.die:
	int	3			; as upstream's iot: sigreturn failed
	jmp	.die
