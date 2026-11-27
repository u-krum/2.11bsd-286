; The 286 compiler's long arithmetic helpers (docs/ABI.md section 5).
;
; c1 calls these for long *, / and % (optable, cr82 and cr86), by the
; PDP-11 runtime's names.  Arguments are on the stack as for any call, a
; long low word first:
;
;	lmul(a, b)	ldiv(a, b)	lrem(a, b)	uldiv(a, b)	ulrem(a, b)
;		[bp+4] a, [bp+8] b; the result in dx:ax
;	almul(p, b)	aldiv(p, b)	alrem(p, b)	ualdiv(p, b)	ualrem(p, b)
;		[bp+4] p, the address of a long, [bp+6] b; *p = *p op b,
;		and the result in dx:ax
;
; They keep si, di and bp, as any function does, and use ax, bx, cx and
; dx.  Division truncates toward zero and a remainder has the sign of
; the dividend, as the PDP-11's did; dividing by zero raises the
; processor's divide error, as an int division does.

	cpu	286
	bits	16
	section	.text
	global	lmul, ldiv, lrem, uldiv, ulrem
	global	almul, aldiv, alrem, ualdiv, ualrem

; The low 32 bits of a*b: a.lo*b.lo, plus the low words of a.hi*b.lo and
; a.lo*b.hi in the high word.  Signed or not, the low 32 bits are these.
lmul:
	push	bp
	mov	bp,sp
	mov	ax,[bp+6]
	mul	word [bp+8]
	mov	cx,ax
	mov	ax,[bp+4]
	mul	word [bp+10]
	add	cx,ax
	mov	ax,[bp+4]
	mul	word [bp+8]
	add	dx,cx
	pop	bp
	ret

; Unsigned 32/32: dx:ax by cx:bx, giving the quotient in dx:ax and the
; remainder in si:di.  Shift and subtract, a bit at a time; the dividend
; is shifted out of dx:ax as the quotient is shifted in.
udivmod:
	mov	si,cx
	or	si,bx
	jnz	.ok
	div	si			; by zero: the divide error
.ok:
	push	bp
	xor	si,si
	xor	di,di
	mov	bp,32
.loop:
	shl	ax,1
	rcl	dx,1
	rcl	di,1
	rcl	si,1
	cmp	si,cx
	jb	.next
	ja	.sub
	cmp	di,bx
	jb	.next
.sub:
	sub	di,bx
	sbb	si,cx
	inc	ax
.next:
	dec	bp
	jnz	.loop
	pop	bp
	ret

; Load a (at [bp+4]) into dx:ax and b (at [bp+8]) into cx:bx.
%macro	args	0
	mov	ax,[bp+4]
	mov	dx,[bp+6]
	mov	bx,[bp+8]
	mov	cx,[bp+10]
%endmacro

%macro	neg32	2		; negate %1:%2, high:low
	neg	%1
	neg	%2
	sbb	%1,0
%endmacro

%macro	enter_	0
	push	bp
	mov	bp,sp
	push	si
	push	di
%endmacro

%macro	leave_	0
	pop	di
	pop	si
	pop	bp
	ret
%endmacro

uldiv:
	enter_
	args
	call	udivmod
	leave_

ulrem:
	enter_
	args
	call	udivmod
	mov	ax,di
	mov	dx,si
	leave_

; Signed: divide the magnitudes; the quotient is negative when the signs
; differ, the remainder when the dividend is.
ldiv:
	enter_
	args
	push	dx
	push	cx
	call	sdivmod
	pop	cx
	pop	bx
	xor	bx,cx
	jns	.pos
	neg32	dx,ax
.pos:
	leave_

lrem:
	enter_
	args
	push	dx
	call	sdivmod
	mov	ax,di
	mov	dx,si
	pop	bx
	test	bx,bx
	jns	.pos
	neg32	dx,ax
.pos:
	leave_

; dx:ax and cx:bx made positive, then divided as unsigned.
sdivmod:
	test	dx,dx
	jns	.a
	neg32	dx,ax
.a:
	test	cx,cx
	jns	.b
	neg32	cx,bx
.b:
	jmp	udivmod

; The assignment forms: *p op= b.  The long at p and b are pushed as the
; arguments of the plain form, whose result is stored back through p.
%macro	assign	1
	push	bp
	mov	bp,sp
	push	word [bp+8]		; b
	push	word [bp+6]
	mov	bx,[bp+4]		; *p
	push	word [bx+2]
	push	word [bx]
	call	%1
	add	sp,8
	mov	bx,[bp+4]
	mov	[bx],ax
	mov	[bx+2],dx
	pop	bp
	ret
%endmacro

almul:	assign	lmul
aldiv:	assign	ldiv
alrem:	assign	lrem
ualdiv:	assign	uldiv
ualrem:	assign	ulrem
