; alloca(n): n bytes on the caller's stack, freed when it returns (cret
; restores sp from bp). The caller pops the argument after the call, so
; a word is left for it below the block. Not inside an argument list.

	cpu	286
	bits	16
	section	.text
	global	_alloca
_alloca:
	pop	bx			; the return address
	pop	cx			; n
	inc	cx
	and	cx,0xfffe
	sub	sp,cx
	mov	ax,sp
	push	cx			; for the caller to pop
	jmp	bx
