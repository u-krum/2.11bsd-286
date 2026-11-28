; setlogin(name): also forgets the name getlogin() kept.

	cpu	286
	bits	16
	section	.text
	global	_setlogin
	extern	cerror, __logname_valid
_setlogin:
	mov	word [__logname_valid],0
	mov	ax,43
	int	0x80
	jc	.err
	ret
.err:
	jmp	cerror
