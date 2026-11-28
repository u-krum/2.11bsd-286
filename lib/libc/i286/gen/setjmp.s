; setjmp, longjmp, _setjmp and _longjmp for the 286, by docs/ABI.md
; section 8 (upstream's are pdp/gen/setjmp.s and _setjmp.s). A jmp_buf:
;
;	word 0	bp		word 3	si
;	word 1	sp after the call	word 4	di
;	word 2	the return IP	words 5, 6  the signal mask (setjmp only)
;	word 7	CS		word 8	_xcall_depth
;	words 9-12  the shadow frame at the top, if the depth is not 0
;
; In a program of several code segments (docs/MEDIUM.md) setjmp may be
; reached through ld's stubs, so that it returns into one: the jump back
; is to CS and IP, with the shadow stack as it was.  In a program of one
; the depth stays 0.
; setjmp(env) saves them and returns 0; longjmp(env, val) restores the
; mask and the registers and returns val (1 if it is 0) from the setjmp.
; _setjmp and _longjmp leave the signal mask alone.

	cpu	286
	bits	16
	section	.text
	global	_setjmp, _longjmp, __setjmp, __longjmp
	extern	_sigprocmask, _xcall_depth, _xcall_frames

_setjmp:
	push	bp
	mov	bp,sp
	mov	bx,[bp+4]
	call	save
	lea	ax,[bx+10]		; sigprocmask(SIG_BLOCK, 0, &env[5])
	push	ax
	push	word 0
	push	word 1
	call	_sigprocmask
	add	sp,6
	xor	ax,ax
	pop	bp
	ret

__setjmp:
	push	bp
	mov	bp,sp
	mov	bx,[bp+4]
	call	save
	xor	ax,ax
	pop	bp
	ret

; The caller's registers, from setjmp's frame at bp, into env at bx.
save:
	mov	ax,[bp]
	mov	[bx],ax
	lea	ax,[bp+4]
	mov	[bx+2],ax
	mov	ax,[bp+2]
	mov	[bx+4],ax
	mov	[bx+6],si
	mov	[bx+8],di
	mov	ax,cs
	mov	[bx+14],ax
	mov	ax,[_xcall_depth]
	mov	[bx+16],ax
	test	ax,ax
	jz	.done
	dec	ax
	shl	ax,3
	push	si
	mov	si,ax
	mov	ax,[_xcall_frames+si]
	mov	[bx+18],ax
	mov	ax,[_xcall_frames+si+2]
	mov	[bx+20],ax
	mov	ax,[_xcall_frames+si+4]
	mov	[bx+22],ax
	mov	ax,[_xcall_frames+si+6]
	mov	[bx+24],ax
	pop	si
.done:
	ret

_longjmp:
	push	bp
	mov	bp,sp
	mov	bx,[bp+4]		; sigprocmask(SIG_SETMASK, &env[5], 0)
	lea	ax,[bx+10]
	push	word 0
	push	ax
	push	word 3
	call	_sigprocmask
	add	sp,6
	jmp	jump

__longjmp:
	push	bp
	mov	bp,sp
jump:
	mov	bx,[bp+4]
	mov	ax,[bp+6]
	test	ax,ax
	jnz	.val
	inc	ax
.val:
	; the shadow stack first: a signal here uses the levels above it
	mov	cx,[bx+16]
	mov	[_xcall_depth],cx
	jcxz	.regs
	dec	cx
	shl	cx,3
	mov	si,cx
	mov	cx,[bx+18]
	mov	[_xcall_frames+si],cx
	mov	cx,[bx+20]
	mov	[_xcall_frames+si+2],cx
	mov	cx,[bx+22]
	mov	[_xcall_frames+si+4],cx
	mov	cx,[bx+24]
	mov	[_xcall_frames+si+6],cx
.regs:
	mov	si,[bx+6]
	mov	di,[bx+8]
	mov	bp,[bx]
	mov	sp,[bx+2]
	push	word [bx+14]
	push	word [bx+4]
	retf
