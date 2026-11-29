; The 286 compiler's floating point (docs/ABI.md section 5).
;
; A floating value is an IEEE double: eight bytes, low word first.  c1
; keeps one in an accumulator, fltacc+0, +8, +16 or +24, numbered like
; its registers.  A helper is given the address of the accumulator it
; works on, and a binary operation takes its second operand by value:
; the eight bytes c1 has pushed above the return address.  Arguments are
; on the stack and popped by the caller, as for any call (docs/ABI.md
; section 4):
;
;	fadd(a, v)	fsub(a, v)	fmul(a, v)	fdiv(a, v)
;		*a = *a op v, v the double at [bp+6]
;	fcmp(a, v)	fcmpres = -1, 0 or 1 as *a is <, == or > v,
;			1 if either is a NaN
;	fneg(a)		*a = -*a
;	fzero(a)	*a = 0.0
;	fldd(a, p)	*a = *(double *)p
;	fstd(a, p)	*(double *)p = *a
;	fldf(a, p)	*a = *(float *)p, widened
;	fstf(a, p)	*(float *)p = *a, narrowed
;	fint(a)		fres = (int)*a
;	flng(a)		fres, fres+2 = (long)*a
;	fif(a, n)	*a = (double)n
;	flf(a, l)	*a = (double)l
;	fulf(a, l)	*a = (double)(unsigned long)l
;
; Every helper returns with all eight registers as it found them, and a
; result c1 wants beyond that is in memory: that is what lets c1 call one
; in the middle of an expression without spilling.
;
; Arithmetic is done on an unpacked value: a 64-bit mantissa with its
; leading 1 at bit 63, a sign, and an unbiased exponent, so that the
; value is mantissa * 2**(exponent-63).  A bit shifted out of a mantissa
; is ORed into its lowest bit (a "jammed" sticky bit), which keeps it
; below the rounding position and lets a subtraction borrow from it; the
; last rounding to 53 bits is to nearest, ties to even.  Arithmetic saturates to infinity
; and underflows to zero or a subnormal.  What IEEE makes a NaN, or any
; operation on one, gives one NaN, the quiet positive one.

	cpu	286
	bits	16
	section	.text
	global	fadd, fsub, fmul, fdiv, fcmp, fneg
	global	fldd, fldf, fstd, fstf, fzero
	global	fint, flng, fif, flf, fulf
	global	fltacc, fptr, fres, fcmpres
	global	fltstate, fltstate_end

; An unpacked value: the mantissa's four words, the sign, the exponent.
%define	R_M0	0
%define	R_M1	2
%define	R_M2	4
%define	R_M3	6
%define	R_SGN	8
%define	R_EXP	10
%define	RSIZE	12

; Exponent markers: a zero, an infinity, and a NaN, which is above
; E_HUGE so that "huge or more" takes it too.
%define	E_ZERO	0x8000
%define	E_HUGE	0x4000
%define	E_NAN	0x7000

; Keep every register a table entry might be holding a value in.  c1
; keeps values in ax, cx and dx (and si and di are register variables),
; so a helper that changed any of them would corrupt the expression it is
; part of; results come back in memory instead.
%macro	fenter	0
	push	bp
	mov	bp,sp
	push	ax
	push	bx
	push	cx
	push	dx
	push	si
	push	di
%endmacro

%macro	fret	0
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	pop	bp
	ret
%endmacro

; Eight bytes from [si] to [di].
%macro	mov8	0
	mov	ax,[si]
	mov	[di],ax
	mov	ax,[si+2]
	mov	[di+2],ax
	mov	ax,[si+4]
	mov	[di+4],ax
	mov	ax,[si+6]
	mov	[di+6],ax
%endmacro

; The mantissa at di shifted right cx bits, any bit shifted out ORed
; into bit 0.  A shift of 64 or more leaves 1 if the mantissa was not
; zero, 0 if it was.
;
; Jamming the lost bits into bit 0 is what makes the rounding right:
; the true value and the jammed one lie strictly between the same two
; even numbers, and every rounding boundary is a multiple of 2**9 even
; after the one-bit normalization a subtraction or a product can need,
; so the two always round alike.  A separate flag could not do that for
; a subtraction, whose true result is below the computed one.
sf_shrn:
	push	ax
	push	cx
	test	cx,cx
	jz	.done
	xor	ax,ax
	cmp	cx,64
	jb	.loop
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	or	ax,[di+R_M3]
	mov	word [di+R_M0],0
	mov	word [di+R_M1],0
	mov	word [di+R_M2],0
	mov	word [di+R_M3],0
	jmp	.jam
.loop:
	shr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	adc	ax,0
	dec	cx
	jnz	.loop
.jam:
	test	ax,ax
	jz	.done
	or	word [di+R_M0],1
.done:
	pop	cx
	pop	ax
	ret

; The mantissa at di shifted right cx bits, 0 < cx < 64, truncated: for
; a conversion to an integer, where nothing lost may show.
sf_shrt:
	push	cx
.loop:
	shr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	dec	cx
	jnz	.loop
	pop	cx
	ret

; The mantissa at di shifted left until bit 63 is set or it is zero, the
; exponent coming down to match.
sf_norm:
	push	ax
.loop:
	test	word [di+R_M3],0x8000
	jnz	.done
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	or	ax,[di+R_M3]
	jz	.done
	shl	word [di+R_M0],1
	rcl	word [di+R_M1],1
	rcl	word [di+R_M2],1
	rcl	word [di+R_M3],1
	dec	word [di+R_EXP]
	jmp	.loop
.done:
	pop	ax
	ret

; si = an IEEE double, di = its unpacked value.
sf_unpk:
	push	ax
	push	bx
	push	cx
	mov	ax,[si]
	mov	bx,ax
	shl	bx,11
	mov	[di+R_M0],bx
	mov	bx,ax
	shr	bx,5
	mov	cx,[si+2]
	mov	ax,cx
	shl	ax,11
	or	bx,ax
	mov	[di+R_M1],bx
	mov	bx,cx
	shr	bx,5
	mov	cx,[si+4]
	mov	ax,cx
	shl	ax,11
	or	bx,ax
	mov	[di+R_M2],bx
	mov	bx,cx
	shr	bx,5
	mov	cx,[si+6]
	mov	ax,cx
	and	ax,0x0f
	shl	ax,11
	or	bx,ax
	or	bx,0x8000
	mov	[di+R_M3],bx
	mov	ax,cx
	shr	ax,15
	mov	[di+R_SGN],ax
	mov	ax,cx
	shr	ax,4
	and	ax,0x7ff
	jnz	.notzero
	mov	bx,[di+R_M0]
	or	bx,[di+R_M1]
	or	bx,[di+R_M2]
	and	word [di+R_M3],0x7fff
	or	bx,[di+R_M3]
	jz	.zero
	mov	word [di+R_EXP],-1022
	call	sf_norm
	jmp	.done
.zero:
	mov	word [di+R_EXP],E_ZERO
	mov	word [di+R_M0],0
	mov	word [di+R_M1],0
	mov	word [di+R_M2],0
	mov	word [di+R_M3],0
	jmp	.done
.notzero:
	cmp	ax,0x7ff
	je	.huge
	sub	ax,1023
	mov	[di+R_EXP],ax
	jmp	.done
.huge:
	mov	word [di+R_EXP],E_HUGE
	mov	ax,[di+R_M3]
	and	ax,0x7fff
	or	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	jz	.done
	mov	word [di+R_EXP],E_NAN
.done:
	pop	cx
	pop	bx
	pop	ax
	ret

; di = an unpacked value, si = where its double goes.  Rounds to 53 bits
; to nearest, ties to even; a bit already lost is jammed into bit 0.
sf_pack:
	push	ax
	push	bx
	push	cx
	push	dx
	cmp	word [di+R_EXP],E_ZERO
	jne	.nonzero
	jmp	.zero
.nonzero:
	cmp	word [di+R_EXP],E_NAN
	jne	.number
	mov	word [si+6],0x7ff8
	mov	word [si+4],0
	mov	word [si+2],0
	mov	word [si],0
	jmp	.done
.number:
	cmp	word [di+R_EXP],E_HUGE
	jl	.finite
	jmp	.inf
.finite:
	call	sf_norm
	mov	dx,[di+R_EXP]
	add	dx,1023
	jg	.round
	; too small for the smallest exponent: shift down to it, and round
	mov	cx,1
	sub	cx,dx
	call	sf_shrn
	mov	dx,1
.round:
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	or	ax,[di+R_M3]
	jz	.zero
	mov	ax,[di+R_M0]
	and	ax,0x7ff
	cmp	ax,0x400
	jb	.drop
	ja	.up
	test	word [di+R_M0],0x800	; a tie: to even
	jz	.drop
.up:
	add	word [di+R_M0],0x800
	adc	word [di+R_M1],0
	adc	word [di+R_M2],0
	adc	word [di+R_M3],0
	jnc	.drop
	rcr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	inc	dx
.drop:
	mov	cx,11
.dloop:
	shr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	dec	cx
	jnz	.dloop
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	or	ax,[di+R_M3]
	jz	.zero
	xor	ax,ax
	test	word [di+R_M3],0x10
	jz	.havex
	mov	ax,dx
.havex:
	cmp	ax,2047
	jae	.inf
	mov	bx,[di+R_SGN]
	shl	bx,15
	mov	cx,ax
	shl	cx,4
	or	bx,cx
	mov	cx,[di+R_M3]
	and	cx,0x0f
	or	bx,cx
	mov	[si+6],bx
	mov	ax,[di+R_M2]
	mov	[si+4],ax
	mov	ax,[di+R_M1]
	mov	[si+2],ax
	mov	ax,[di+R_M0]
	mov	[si],ax
	jmp	.done
.inf:
	mov	bx,[di+R_SGN]
	shl	bx,15
	or	bx,0x7ff0
	mov	[si+6],bx
	mov	word [si+4],0
	mov	word [si+2],0
	mov	word [si],0
	jmp	.done
.zero:
	mov	bx,[di+R_SGN]
	shl	bx,15
	mov	[si+6],bx
	mov	word [si+4],0
	mov	word [si+2],0
	mov	word [si],0
.done:
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	ret

; --- loading and storing ---

fldd:
	fenter
	mov	di,[bp+4]
	mov	si,[bp+6]
	mov8
	fret

fstd:
	fenter
	mov	si,[bp+4]
	mov	di,[bp+6]
	mov8
	fret

fzero:
	fenter
	mov	di,[bp+4]
	mov	word [di],0
	mov	word [di+2],0
	mov	word [di+4],0
	mov	word [di+6],0
	fret

fneg:
	fenter
	mov	di,[bp+4]
	xor	word [di+6],0x8000
	fret

; a float to a double: exact
fldf:
	fenter
	mov	bx,[bp+6]
	mov	ax,[bx]
	mov	dx,[bx+2]
	mov	di,ua
	mov	word [di+R_M0],0
	mov	word [di+R_M1],0
	mov	cx,ax
	shl	cx,8
	mov	[di+R_M2],cx
	mov	cx,dx
	and	cx,0x7f
	shl	cx,8
	or	cx,0x8000
	mov	bx,ax
	shr	bx,8
	or	cx,bx
	mov	[di+R_M3],cx
	mov	cx,dx
	shr	cx,15
	mov	[di+R_SGN],cx
	mov	cx,dx
	shr	cx,7
	and	cx,0xff
	jnz	.norm
	and	word [di+R_M3],0x7fff
	mov	word [di+R_EXP],-126
	call	sf_norm
	jmp	.pack
.norm:
	cmp	cx,255
	je	.huge
	sub	cx,127
	mov	[di+R_EXP],cx
	jmp	.pack
.huge:
	mov	word [di+R_EXP],E_HUGE
	mov	ax,[di+R_M3]
	and	ax,0x7fff
	or	ax,[di+R_M2]
	jz	.pack
	mov	word [di+R_EXP],E_NAN
.pack:
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	fret

; a double to a float, rounded to nearest
fstf:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	cmp	word [di+R_EXP],E_NAN
	jne	.number
	mov	si,[bp+6]
	mov	word [si+2],0x7fc0
	mov	word [si],0
	jmp	.done
.number:
	cmp	word [di+R_EXP],E_ZERO
	jne	.nonzero
	jmp	.zero
.nonzero:
	cmp	word [di+R_EXP],E_HUGE
	jl	.finite
	jmp	.inf
.finite:
	call	sf_norm
	mov	dx,[di+R_EXP]
	add	dx,127
	jg	.round
	mov	cx,1
	sub	cx,dx
	call	sf_shrn
	mov	dx,1
.round:
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	or	ax,[di+R_M3]
	jz	.zero
	mov	cx,[di+R_M0]		; cx: the bits below the round bit
	or	cx,[di+R_M1]
	mov	bx,[di+R_M2]
	and	bx,0x7f
	or	cx,bx
	test	word [di+R_M2],0x80	; the round bit
	jz	.drop
	test	cx,cx
	jnz	.up			; above half way
	test	word [di+R_M2],0x100	; a tie: to even
	jz	.drop
.up:
	add	word [di+R_M2],0x100
	adc	word [di+R_M3],0
	jnc	.drop
	rcr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	inc	dx
.drop:
	mov	cx,40
.dloop:
	shr	word [di+R_M3],1
	rcr	word [di+R_M2],1
	rcr	word [di+R_M1],1
	rcr	word [di+R_M0],1
	dec	cx
	jnz	.dloop
	mov	ax,[di+R_M0]
	or	ax,[di+R_M1]
	or	ax,[di+R_M2]
	jz	.zero
	xor	ax,ax
	test	word [di+R_M1],0x80
	jz	.havex
	mov	ax,dx
.havex:
	cmp	ax,255
	jae	.inf
	mov	si,[bp+6]
	mov	bx,[di+R_SGN]
	shl	bx,15
	mov	cx,ax
	shl	cx,7
	or	bx,cx
	mov	ax,[di+R_M1]
	and	ax,0x7f
	or	bx,ax
	mov	[si+2],bx
	mov	ax,[di+R_M0]
	mov	[si],ax
	jmp	.done
.inf:
	mov	si,[bp+6]
	mov	bx,[di+R_SGN]
	shl	bx,15
	or	bx,0x7f80
	mov	[si+2],bx
	mov	word [si],0
	jmp	.done
.zero:
	mov	si,[bp+6]
	mov	bx,[di+R_SGN]
	shl	bx,15
	mov	[si+2],bx
	mov	word [si],0
.done:
	fret

; --- comparison ---

; carry set if the double at si is a NaN
sf_isnan:
	push	ax
	mov	ax,[si+6]
	and	ax,0x7fff
	cmp	ax,0x7ff0
	ja	.yes
	jb	.no
	mov	ax,[si]
	or	ax,[si+2]
	or	ax,[si+4]
	jnz	.yes
.no:
	pop	ax
	clc
	ret
.yes:
	pop	ax
	stc
	ret

fcmp:
	fenter
	mov	si,[bp+4]
	lea	di,[bp+6]
	call	sf_isnan
	jc	.unordered
	xchg	si,di
	call	sf_isnan
	xchg	si,di
	jnc	.ordered
.unordered:
	mov	ax,1			; no answer is right: "greater"
	jmp	.ret
.ordered:
	mov	ax,[si+6]
	xor	ax,[di+6]
	test	ax,0x8000
	jz	.same
	; different signs: -0 and +0 are equal, otherwise the negative is less
	mov	ax,[si]
	or	ax,[si+2]
	or	ax,[si+4]
	mov	bx,[si+6]
	and	bx,0x7fff
	or	ax,bx
	jnz	.aneg
	mov	ax,[di]
	or	ax,[di+2]
	or	ax,[di+4]
	mov	bx,[di+6]
	and	bx,0x7fff
	or	ax,bx
	jnz	.aneg
	xor	ax,ax
	jmp	.ret
.aneg:
	test	word [si+6],0x8000
	jz	.plus1
	mov	ax,-1
	jmp	.ret
.plus1:
	mov	ax,1
	jmp	.ret
.same:
	mov	ax,[si+6]
	and	ax,0x7fff
	mov	bx,[di+6]
	and	bx,0x7fff
	cmp	ax,bx
	ja	.gt
	jb	.lt
	mov	ax,[si+4]
	cmp	ax,[di+4]
	ja	.gt
	jb	.lt
	mov	ax,[si+2]
	cmp	ax,[di+2]
	ja	.gt
	jb	.lt
	mov	ax,[si]
	cmp	ax,[di]
	ja	.gt
	jb	.lt
	xor	ax,ax
	jmp	.ret
.gt:
	mov	ax,1
	jmp	.sgn
.lt:
	mov	ax,-1
.sgn:
	test	word [si+6],0x8000
	jz	.ret
	neg	ax
.ret:
	mov	[fcmpres],ax
	fret

; --- addition and subtraction ---

fadd:
	mov	word [fsubf],0
	jmp	sf_addsub
fsub:
	mov	word [fsubf],1
sf_addsub:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	lea	si,[bp+6]
	mov	di,ub
	call	sf_unpk
	cmp	word [fsubf],0
	je	.nosub
	xor	word [ub+R_SGN],1
.nosub:
	cmp	word [ua+R_EXP],E_NAN
	je	.isnan
	cmp	word [ub+R_EXP],E_NAN
	jne	.nonan
.isnan:
	mov	word [ua+R_EXP],E_NAN
	jmp	.packa
.nonan:
	cmp	word [ub+R_EXP],E_ZERO
	jne	.bnz
	; b is zero: the answer is a, and for two zeros -0 only if both are
	cmp	word [ua+R_EXP],E_ZERO
	jne	.packa
	mov	ax,[ub+R_SGN]
	and	[ua+R_SGN],ax
	jmp	.packa
.bnz:
	cmp	word [ua+R_EXP],E_ZERO
	jne	.both
	; a is zero: the answer is b
	mov	di,ub
	mov	si,[bp+4]
	call	sf_pack
	jmp	.done
.both:
	cmp	word [ua+R_EXP],E_HUGE
	jge	.hugea
	cmp	word [ub+R_EXP],E_HUGE
	jge	.hugeb
	; bring both to the larger exponent
	mov	cx,[ua+R_EXP]
	sub	cx,[ub+R_EXP]
	jge	.a_ge
	neg	cx
	mov	di,ua
	call	sf_shrn
	mov	ax,[ub+R_EXP]
	jmp	.same
.a_ge:
	mov	di,ub
	call	sf_shrn
	mov	ax,[ua+R_EXP]
.same:
	mov	[ua+R_EXP],ax
	mov	[ub+R_EXP],ax
	mov	ax,[ua+R_SGN]
	cmp	ax,[ub+R_SGN]
	jne	.subt
	mov	ax,[ub+R_M0]
	add	[ua+R_M0],ax
	mov	ax,[ub+R_M1]
	adc	[ua+R_M1],ax
	mov	ax,[ub+R_M2]
	adc	[ua+R_M2],ax
	mov	ax,[ub+R_M3]
	adc	[ua+R_M3],ax
	jnc	.packa
	rcr	word [ua+R_M3],1
	rcr	word [ua+R_M2],1
	rcr	word [ua+R_M1],1
	rcr	word [ua+R_M0],1
	jnc	.nojam
	or	word [ua+R_M0],1
.nojam:
	inc	word [ua+R_EXP]
	jmp	.packa
.subt:
	mov	ax,[ub+R_M0]
	sub	[ua+R_M0],ax
	mov	ax,[ub+R_M1]
	sbb	[ua+R_M1],ax
	mov	ax,[ub+R_M2]
	sbb	[ua+R_M2],ax
	mov	ax,[ub+R_M3]
	sbb	[ua+R_M3],ax
	jnc	.nobor
	not	word [ua+R_M0]
	not	word [ua+R_M1]
	not	word [ua+R_M2]
	not	word [ua+R_M3]
	add	word [ua+R_M0],1
	adc	word [ua+R_M1],0
	adc	word [ua+R_M2],0
	adc	word [ua+R_M3],0
	mov	ax,[ub+R_SGN]
	mov	[ua+R_SGN],ax
.nobor:
	mov	di,ua
	call	sf_norm
	mov	ax,[ua+R_M0]
	or	ax,[ua+R_M1]
	or	ax,[ua+R_M2]
	or	ax,[ua+R_M3]
	jnz	.packa
	mov	word [ua+R_SGN],0
.packa:
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	jmp	.done
.hugea:
	; two infinities of opposite signs have no sum
	cmp	word [ub+R_EXP],E_HUGE
	jne	.packhugea
	mov	ax,[ua+R_SGN]
	cmp	ax,[ub+R_SGN]
	je	.packhugea
	mov	word [ua+R_EXP],E_NAN
.packhugea:
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	jmp	.done
.hugeb:
	mov	di,ub
	mov	si,[bp+4]
	call	sf_pack
.done:
	fret

; --- multiplication ---

fmul:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	lea	si,[bp+6]
	mov	di,ub
	call	sf_unpk
	cmp	word [ua+R_EXP],E_NAN
	je	.nan
	cmp	word [ub+R_EXP],E_NAN
	je	.nan
	; nothing times an infinity has no value
	cmp	word [ub+R_EXP],E_ZERO
	jne	.bnz
	cmp	word [ua+R_EXP],E_HUGE
	je	.nan
	jmp	.zero
.bnz:
	cmp	word [ua+R_EXP],E_ZERO
	jne	.anz
	cmp	word [ub+R_EXP],E_HUGE
	je	.nan
	jmp	.zero
.nan:
	mov	word [ua+R_EXP],E_NAN
	jmp	.pack
.anz:
	cmp	word [ua+R_EXP],E_HUGE
	jge	.huge
	cmp	word [ub+R_EXP],E_HUGE
	jge	.huge
	call	sf_mul64
	mov	ax,[prod+0]
	or	ax,[prod+2]
	or	ax,[prod+4]
	or	ax,[prod+6]
	jz	.nost
	or	word [prod+8],1		; the low half, jammed
.nost:
	mov	ax,[prod+8]
	mov	[ua+R_M0],ax
	mov	ax,[prod+10]
	mov	[ua+R_M1],ax
	mov	ax,[prod+12]
	mov	[ua+R_M2],ax
	mov	ax,[prod+14]
	mov	[ua+R_M3],ax
	mov	ax,[ua+R_EXP]
	add	ax,[ub+R_EXP]
	inc	ax
	mov	[ua+R_EXP],ax
	mov	ax,[ua+R_SGN]
	xor	ax,[ub+R_SGN]
	mov	[ua+R_SGN],ax
	mov	di,ua
	call	sf_norm
	jmp	.pack
.zero:
	mov	word [ua+R_EXP],E_ZERO
.zero1:
	mov	ax,[ua+R_SGN]
	xor	ax,[ub+R_SGN]
	mov	[ua+R_SGN],ax
	jmp	.pack
.huge:
	mov	word [ua+R_EXP],E_HUGE
	jmp	.zero1
.pack:
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	fret

; prod = the 64-bit mantissas of ua and ub multiplied: eight words.
sf_mul64:
	push	ax
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	xor	ax,ax
	mov	di,prod
	mov	cx,8
.clr:
	mov	[di],ax
	add	di,2
	dec	cx
	jnz	.clr
	xor	si,si
.iloop:
	xor	di,di
	mov	word [carry],0
.jloop:
	mov	bx,si
	shl	bx,1
	mov	ax,[ua+bx]
	mov	bx,di
	shl	bx,1
	mul	word [ub+bx]
	mov	bx,si
	add	bx,di
	shl	bx,1
	add	ax,[prod+bx]
	adc	dx,0
	add	ax,[carry]
	adc	dx,0
	mov	[prod+bx],ax
	mov	[carry],dx
	inc	di
	cmp	di,4
	jb	.jloop
	mov	bx,si
	add	bx,4
	shl	bx,1
	mov	ax,[carry]
	mov	[prod+bx],ax
	inc	si
	cmp	si,4
	jb	.iloop
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	ret

; --- division ---

fdiv:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	lea	si,[bp+6]
	mov	di,ub
	call	sf_unpk
	cmp	word [ua+R_EXP],E_NAN
	je	.nan
	cmp	word [ub+R_EXP],E_NAN
	je	.nan
	cmp	word [ub+R_EXP],E_ZERO
	jne	.nz
	cmp	word [ua+R_EXP],E_ZERO
	je	.nan			; 0 / 0
	mov	word [ua+R_EXP],E_HUGE
	jmp	.sign
.nan:
	mov	word [ua+R_EXP],E_NAN
	jmp	.sign
.nz:
	cmp	word [ua+R_EXP],E_ZERO
	jne	.chk
	mov	word [ua+R_EXP],E_ZERO
	jmp	.sign
.chk:
	cmp	word [ua+R_EXP],E_HUGE
	jge	.huge
	cmp	word [ub+R_EXP],E_HUGE
	jge	.zero
	call	sf_div64
	mov	ax,[quo+0]
	mov	[ua+R_M0],ax
	mov	ax,[quo+2]
	mov	[ua+R_M1],ax
	mov	ax,[quo+4]
	mov	[ua+R_M2],ax
	mov	ax,[quo+6]
	mov	[ua+R_M3],ax
	mov	ax,[ua+R_EXP]
	sub	ax,[ub+R_EXP]
	mov	[ua+R_EXP],ax
	mov	di,ua
	call	sf_norm
	jmp	.sign
.zero:
	mov	word [ua+R_EXP],E_ZERO
	jmp	.sign
.huge:
	cmp	word [ub+R_EXP],E_HUGE
	je	.nan			; infinity / infinity
	mov	word [ua+R_EXP],E_HUGE
.sign:
	mov	ax,[ua+R_SGN]
	xor	ax,[ub+R_SGN]
	mov	[ua+R_SGN],ax
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	fret

; quo = floor(ua.m * 2**63 / ub.m), with bit 0 jammed if the remainder
; is not zero.  Both mantissas are normalized, so the quotient is between
; 2**62 and 2**64.
sf_div64:
	push	ax
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	xor	ax,ax
	mov	di,quo
	mov	cx,4
.clrq:
	mov	[di],ax
	add	di,2
	dec	cx
	jnz	.clrq
	mov	di,rem
	mov	cx,4
.clrr:
	mov	[di],ax
	add	di,2
	dec	cx
	jnz	.clrr
	; the integer bit: if ua.m >= ub.m, subtract once
	mov	ax,[ua+R_M3]
	cmp	ax,[ub+R_M3]
	ja	.ge
	jb	.lt
	mov	ax,[ua+R_M2]
	cmp	ax,[ub+R_M2]
	ja	.ge
	jb	.lt
	mov	ax,[ua+R_M1]
	cmp	ax,[ub+R_M1]
	ja	.ge
	jb	.lt
	mov	ax,[ua+R_M0]
	cmp	ax,[ub+R_M0]
	jb	.lt
.ge:
	mov	ax,[ub+R_M0]
	sub	[ua+R_M0],ax
	mov	ax,[ub+R_M1]
	sbb	[ua+R_M1],ax
	mov	ax,[ub+R_M2]
	sbb	[ua+R_M2],ax
	mov	ax,[ub+R_M3]
	sbb	[ua+R_M3],ax
	mov	word [quo+0],1
.lt:
	mov	ax,[ua+R_M0]
	mov	[rem+0],ax
	mov	ax,[ua+R_M1]
	mov	[rem+2],ax
	mov	ax,[ua+R_M2]
	mov	[rem+4],ax
	mov	ax,[ua+R_M3]
	mov	[rem+6],ax
	mov	cx,63
.loop:
	mov	bh,0
	shl	word [rem+0],1
	rcl	word [rem+2],1
	rcl	word [rem+4],1
	rcl	word [rem+6],1
	jnc	.noc
	mov	bh,1
.noc:
	shl	word [quo+0],1
	rcl	word [quo+2],1
	rcl	word [quo+4],1
	rcl	word [quo+6],1
	or	[quo+0],bh
	test	bh,bh
	jnz	.sub
	mov	ax,[rem+6]
	cmp	ax,[ub+R_M3]
	ja	.sub
	jb	.keep
	mov	ax,[rem+4]
	cmp	ax,[ub+R_M2]
	ja	.sub
	jb	.keep
	mov	ax,[rem+2]
	cmp	ax,[ub+R_M1]
	ja	.sub
	jb	.keep
	mov	ax,[rem+0]
	cmp	ax,[ub+R_M0]
	jb	.keep
.sub:
	mov	ax,[ub+R_M0]
	sub	[rem+0],ax
	mov	ax,[ub+R_M1]
	sbb	[rem+2],ax
	mov	ax,[ub+R_M2]
	sbb	[rem+4],ax
	mov	ax,[ub+R_M3]
	sbb	[rem+6],ax
	or	word [quo+0],1
.keep:
	dec	cx
	jnz	.loop
	mov	ax,[rem+0]
	or	ax,[rem+2]
	or	ax,[rem+4]
	or	ax,[rem+6]
	jz	.nost
	or	word [quo+0],1
.nost:
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	ret

; --- conversions ---

; ua to the integer part in dx:ax, its sign in cx
sf_toint:
	cmp	word [ua+R_EXP],E_ZERO
	je	.zero
	cmp	word [ua+R_EXP],E_HUGE
	jge	.zero
	mov	cx,63
	sub	cx,[ua+R_EXP]
	js	.zero
	cmp	cx,64
	jae	.zero
	mov	di,ua
	test	cx,cx
	jz	.whole
	call	sf_shrt
.whole:
	mov	ax,[ua+R_M0]
	mov	dx,[ua+R_M1]
	mov	cx,[ua+R_SGN]
	test	cx,cx
	jz	.ret
	neg	dx
	neg	ax
	sbb	dx,0
.ret:
	mov	[fres],ax
	mov	[fres+2],dx
	ret
.zero:
	xor	ax,ax
	xor	dx,dx
	jmp	.ret

fint:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	call	sf_toint
	mov	word [fres+2],0
	fret

flng:
	fenter
	mov	si,[bp+4]
	mov	di,ua
	call	sf_unpk
	call	sf_toint
	fret

fif:
	fenter
	mov	ax,[bp+6]
	cwd
	jmp	sf_fromlong

flf:
	fenter
	mov	ax,[bp+6]
	mov	dx,[bp+8]
	jmp	sf_fromlong

fulf:
	fenter
	mov	ax,[bp+6]
	mov	dx,[bp+8]
	; magnitude as it is, sign 0
	xor	cx,cx
	jmp	sf_frommag

sf_fromlong:
	xor	cx,cx
	test	dx,dx
	jns	sf_frommag
	neg	dx
	neg	ax
	sbb	dx,0
	mov	cx,1
sf_frommag:
	; value = (dx:ax) * 2**32 = m * 2**(31-63)
	push	si
	push	di
	mov	word [ua+R_M0],0
	mov	word [ua+R_M1],0
	mov	[ua+R_M2],ax
	mov	[ua+R_M3],dx
	mov	[ua+R_SGN],cx
	mov	word [ua+R_EXP],31
	mov	ax,dx
	or	ax,[ua+R_M2]
	jnz	.norm
	mov	word [ua+R_EXP],E_ZERO
	mov	word [ua+R_SGN],0
	jmp	.pack
.norm:
	mov	di,ua
	call	sf_norm
.pack:
	mov	di,ua
	mov	si,[bp+4]
	call	sf_pack
	pop	di
	pop	si
	fret

	section	.bss
fltstate:
fltacc:	resb	32			; the four accumulators
ua:	resb	RSIZE
ub:	resb	RSIZE
prod:	resb	16			; a product, eight words
quo:	resb	8
rem:	resb	8
fsubf:	resw	1
fptr:	resw	1			; a destination between two helpers
fres:	resw	2			; an int or long a helper returned
fcmpres:	resw	1			; a comparison's sign
carry:	resw	1
fltstate_end:
