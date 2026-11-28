; ptrace(request, pid, addr, data): -1 is a value it can return, so errno
; is cleared first, for the caller to tell the two apart.

	cpu	286
	bits	16
	section	.text
	global	_ptrace
	extern	cerror, _errno
_ptrace:
	mov	word [_errno],0
	mov	ax,26
	int	0x80
	jc	.err
	ret
.err:
	jmp	cerror
