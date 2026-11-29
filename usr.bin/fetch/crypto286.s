; The inner loops of fetch's cryptography (crypto.h), for the 286.  Each
; has its C beside its caller, under #ifndef ASM286, and test/cryptotest.py
; runs the two against the host's results.
;
; All follow docs/ABI.md section 4: arguments on the stack, si, di and bp
; kept, ds = es = ss, the direction flag clear.  The loops that run out of
; registers use bp, once their arguments are read.

	cpu	286
	bits	16
	section	.text
	global	_sha_block, _chacha_core, _xor_bytes, _poly_block
	global	_fe_add, _fe_sub, _fe_mul, _fe_swap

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

; ------------------------------------------------------------ SHA-256
;
; A 32-bit value being worked on is in dx:ax, dx the high word.

; rotate dx:ax right by %1, 1 to 15; %2 is the top %1 bits
%macro	rotr	2
	ror	ax,%1
	ror	dx,%1
	mov	bp,ax
	xor	bp,dx
	and	bp,%2
	xor	ax,bp
	xor	dx,bp
%endmacro

; shift dx:ax right by %1; %2 is 16 - %1
%macro	shr32	2
	shr	ax,%1
	mov	bp,dx
	shl	bp,%2
	or	ax,bp
	shr	dx,%1
%endmacro

%macro	load	1		; dx:ax = the long at %1
	mov	ax,[%1]
	mov	dx,[%1+2]
%endmacro

%macro	swapped	1		; the long at %1, rotated by 16
	mov	dx,[%1]
	mov	ax,[%1+2]
%endmacro

%macro	first	0		; cx:bx = dx:ax
	mov	bx,ax
	mov	cx,dx
%endmacro

%macro	more	0		; cx:bx ^= dx:ax
	xor	bx,ax
	xor	cx,dx
%endmacro

; sha_block(h, p): the compression of the 64 bytes at p into h[8].
; si is 4t; di points at the eight working variables a..h, which move down
; a long each round instead of being copied.
_sha_block:
	enter_
	mov	si,[bp+6]
	xor	di,di
.load:
	mov	dx,[si]
	mov	ax,[si+2]
	xchg	dl,dh
	xchg	al,ah
	mov	[shaw+di],ax
	mov	[shaw+di+2],dx
	add	si,4
	add	di,4
	cmp	di,64
	jb	.load
	mov	si,[bp+4]
	mov	di,shav+256
	mov	cx,16
	rep movsw
	push	bp
	mov	di,64
.sched:
	load	shaw-60+di	; s0 of w[t-15]
	rotr	7,0xfe00
	first
	swapped	shaw-60+di
	rotr	2,0xc000
	more
	load	shaw-60+di
	shr32	3,13
	more
	add	bx,[shaw-64+di]	; + w[t-16]
	adc	cx,[shaw-62+di]
	add	bx,[shaw-28+di]	; + w[t-7]
	adc	cx,[shaw-26+di]
	mov	[shaw+di],bx
	mov	[shaw+di+2],cx
	swapped	shaw-8+di	; s1 of w[t-2]
	rotr	1,0x8000
	first
	swapped	shaw-8+di
	rotr	3,0xe000
	more
	load	shaw-8+di
	shr32	10,6
	more
	add	[shaw+di],bx
	adc	[shaw+di+2],cx
	add	di,4
	cmp	di,256
	jnb	.rounds
	jmp	.sched
.rounds:
	mov	di,shav+256
	xor	si,si
.round:
	load	di+16		; S1 of e
	rotr	6,0xfc00
	first
	load	di+16
	rotr	11,0xffe0
	more
	swapped	di+16
	rotr	9,0xff80
	more
	mov	ax,[di+20]	; + Ch(e, f, g) = g ^ (e & (f ^ g))
	mov	dx,[di+22]
	xor	ax,[di+24]
	xor	dx,[di+26]
	and	ax,[di+16]
	and	dx,[di+18]
	xor	ax,[di+24]
	xor	dx,[di+26]
	add	bx,ax
	adc	cx,dx
	add	bx,[di+28]	; + h
	adc	cx,[di+30]
	add	bx,[shak+si]	; + K[t] + w[t]
	adc	cx,[shak+si+2]
	add	bx,[shaw+si]
	adc	cx,[shaw+si+2]
	add	[di+12],bx	; d + T1 is the next e
	adc	[di+14],cx
	mov	[di-4],bx	; and T1 begins the next a
	mov	[di-2],cx
	load	di		; S0 of a
	rotr	2,0xc000
	first
	load	di
	rotr	13,0xfff8
	more
	swapped	di
	rotr	6,0xfc00
	more
	mov	ax,[di]		; + Maj(a, b, c) = (a & b) | (c & (a | b))
	mov	dx,[di+2]
	or	ax,[di+4]
	or	dx,[di+6]
	and	ax,[di+8]
	and	dx,[di+10]
	mov	bp,[di]
	and	bp,[di+4]
	or	ax,bp
	mov	bp,[di+2]
	and	bp,[di+6]
	or	dx,bp
	add	bx,ax
	adc	cx,dx
	add	[di-4],bx
	adc	[di-2],cx
	sub	di,4
	add	si,4
	cmp	si,256
	jnb	.sum
	jmp	.round
.sum:
	pop	bp
	mov	bx,[bp+4]
	mov	ax,[shav+0]
	add	[bx+0],ax
	mov	ax,[shav+2]
	adc	[bx+2],ax
	mov	ax,[shav+4]
	add	[bx+4],ax
	mov	ax,[shav+6]
	adc	[bx+6],ax
	mov	ax,[shav+8]
	add	[bx+8],ax
	mov	ax,[shav+10]
	adc	[bx+10],ax
	mov	ax,[shav+12]
	add	[bx+12],ax
	mov	ax,[shav+14]
	adc	[bx+14],ax
	mov	ax,[shav+16]
	add	[bx+16],ax
	mov	ax,[shav+18]
	adc	[bx+18],ax
	mov	ax,[shav+20]
	add	[bx+20],ax
	mov	ax,[shav+22]
	adc	[bx+22],ax
	mov	ax,[shav+24]
	add	[bx+24],ax
	mov	ax,[shav+26]
	adc	[bx+26],ax
	mov	ax,[shav+28]
	add	[bx+28],ax
	mov	ax,[shav+30]
	adc	[bx+30],ax
	leave_
; ------------------------------------------------------------ ChaCha20

; a += b; d ^= a, rotated; c += d; b ^= c, rotated; twice: the arguments
; are the words' offsets in x.  The value in hand is ax:dx, ax the high
; word.  A rotation left by n < 16 rotates both words and then exchanges
; their low n bits.
%macro	quarter	4
	mov	ax,[chx+%1]
	mov	dx,[chx+%1+2]
	add	ax,[chx+%2]
	adc	dx,[chx+%2+2]
	mov	[chx+%1],ax
	mov	[chx+%1+2],dx
	xor	ax,[chx+%4]	; by 16: the words change places
	xor	dx,[chx+%4+2]
	mov	[chx+%4],dx
	mov	[chx+%4+2],ax
	add	dx,[chx+%3]
	adc	ax,[chx+%3+2]
	mov	[chx+%3],dx
	mov	[chx+%3+2],ax
	xor	dx,[chx+%2]	; by 12
	xor	ax,[chx+%2+2]
	ror	ax,4
	ror	dx,4
	mov	bx,ax
	xor	bx,dx
	and	bx,0x0fff
	xor	ax,bx
	xor	dx,bx
	mov	[chx+%2],dx
	mov	[chx+%2+2],ax
	add	dx,[chx+%1]
	adc	ax,[chx+%1+2]
	mov	[chx+%1],dx
	mov	[chx+%1+2],ax
	xor	dx,[chx+%4]	; by 8: bytes change places
	xor	ax,[chx+%4+2]
	xchg	al,ah
	xchg	dl,dh
	xchg	al,dl
	mov	[chx+%4],dx
	mov	[chx+%4+2],ax
	add	dx,[chx+%3]
	adc	ax,[chx+%3+2]
	mov	[chx+%3],dx
	mov	[chx+%3+2],ax
	xor	dx,[chx+%2]	; by 7
	xor	ax,[chx+%2+2]
	rol	ax,7
	rol	dx,7
	mov	bx,ax
	xor	bx,dx
	and	bx,0x007f
	xor	ax,bx
	xor	dx,bx
	mov	[chx+%2],dx
	mov	[chx+%2+2],ax
%endmacro

; chacha_core(out, in): the 20 rounds of in[16], plus in, to out[16].
_chacha_core:
	enter_
	mov	si,[bp+6]
	mov	di,chx
	mov	cx,32
	rep movsw
	mov	cx,10
.double:
	quarter	0,16,32,48
	quarter	4,20,36,52
	quarter	8,24,40,56
	quarter	12,28,44,60
	quarter	0,20,40,60
	quarter	4,24,44,48
	quarter	8,28,32,52
	quarter	12,16,36,56
	dec	cx
	jz	.add
	jmp	.double
.add:
	mov	si,[bp+6]
	mov	di,[bp+4]
	mov	ax,[chx+0]
	mov	dx,[chx+2]
	add	ax,[si+0]
	adc	dx,[si+2]
	mov	[di+0],ax
	mov	[di+2],dx
	mov	ax,[chx+4]
	mov	dx,[chx+6]
	add	ax,[si+4]
	adc	dx,[si+6]
	mov	[di+4],ax
	mov	[di+6],dx
	mov	ax,[chx+8]
	mov	dx,[chx+10]
	add	ax,[si+8]
	adc	dx,[si+10]
	mov	[di+8],ax
	mov	[di+10],dx
	mov	ax,[chx+12]
	mov	dx,[chx+14]
	add	ax,[si+12]
	adc	dx,[si+14]
	mov	[di+12],ax
	mov	[di+14],dx
	mov	ax,[chx+16]
	mov	dx,[chx+18]
	add	ax,[si+16]
	adc	dx,[si+18]
	mov	[di+16],ax
	mov	[di+18],dx
	mov	ax,[chx+20]
	mov	dx,[chx+22]
	add	ax,[si+20]
	adc	dx,[si+22]
	mov	[di+20],ax
	mov	[di+22],dx
	mov	ax,[chx+24]
	mov	dx,[chx+26]
	add	ax,[si+24]
	adc	dx,[si+26]
	mov	[di+24],ax
	mov	[di+26],dx
	mov	ax,[chx+28]
	mov	dx,[chx+30]
	add	ax,[si+28]
	adc	dx,[si+30]
	mov	[di+28],ax
	mov	[di+30],dx
	mov	ax,[chx+32]
	mov	dx,[chx+34]
	add	ax,[si+32]
	adc	dx,[si+34]
	mov	[di+32],ax
	mov	[di+34],dx
	mov	ax,[chx+36]
	mov	dx,[chx+38]
	add	ax,[si+36]
	adc	dx,[si+38]
	mov	[di+36],ax
	mov	[di+38],dx
	mov	ax,[chx+40]
	mov	dx,[chx+42]
	add	ax,[si+40]
	adc	dx,[si+42]
	mov	[di+40],ax
	mov	[di+42],dx
	mov	ax,[chx+44]
	mov	dx,[chx+46]
	add	ax,[si+44]
	adc	dx,[si+46]
	mov	[di+44],ax
	mov	[di+46],dx
	mov	ax,[chx+48]
	mov	dx,[chx+50]
	add	ax,[si+48]
	adc	dx,[si+50]
	mov	[di+48],ax
	mov	[di+50],dx
	mov	ax,[chx+52]
	mov	dx,[chx+54]
	add	ax,[si+52]
	adc	dx,[si+54]
	mov	[di+52],ax
	mov	[di+54],dx
	mov	ax,[chx+56]
	mov	dx,[chx+58]
	add	ax,[si+56]
	adc	dx,[si+58]
	mov	[di+56],ax
	mov	[di+58],dx
	mov	ax,[chx+60]
	mov	dx,[chx+62]
	add	ax,[si+60]
	adc	dx,[si+62]
	mov	[di+60],ax
	mov	[di+62],dx
	leave_

; xor_bytes(p, q, n): p[i] ^= q[i] for n bytes.
_xor_bytes:
	enter_
	mov	di,[bp+4]
	mov	si,[bp+6]
	mov	cx,[bp+8]
	shr	cx,1
	jz	.odd
.word:
	lodsw
	xor	[di],ax
	inc	di
	inc	di
	loop	.word
.odd:
	test	word [bp+8],1
	jz	.done
	mov	al,[si]
	xor	[di],al
.done:
	leave_

; ------------------------------------------------------------ products
;
; A column of a long multiplication is summed in bp:cx:bx.  si and di
; point at the numbers.

%macro	term	2		; add word %1 of one times word %2 of the other
	mov	ax,[si+%1]
	mul	word [di+%2]
	add	bx,ax
	adc	cx,dx
	adc	bp,0
%endmacro

%macro	column	1		; the column at offset %1 of the product is done
	mov	[prod+%1],bx
	mov	bx,cx
	mov	cx,bp
	xor	bp,bp
%endmacro

; ------------------------------------------------------------ Poly1305

; poly_block(st, m, hibit): h = (h + m + hibit * 2^128) * r, reduced
; modulo 2^130 - 5 only as far as keeps h under 2^132.  st is r[8], h[9].
_poly_block:
	enter_
	mov	bx,[bp+4]
	mov	si,[bp+6]
	mov	ax,[si]
	add	[bx+16],ax
	mov	ax,[si+2]
	adc	[bx+18],ax
	mov	ax,[si+4]
	adc	[bx+20],ax
	mov	ax,[si+6]
	adc	[bx+22],ax
	mov	ax,[si+8]
	adc	[bx+24],ax
	mov	ax,[si+10]
	adc	[bx+26],ax
	mov	ax,[si+12]
	adc	[bx+28],ax
	mov	ax,[si+14]
	adc	[bx+30],ax
	mov	ax,[bp+8]
	adc	[bx+32],ax
	mov	di,bx		; r
	lea	si,[bx+16]	; h
	push	bp
	xor	bx,bx
	xor	cx,cx
	xor	bp,bp
	term	0,0
	column	0
	term	0,2
	term	2,0
	column	2
	term	0,4
	term	2,2
	term	4,0
	column	4
	term	0,6
	term	2,4
	term	4,2
	term	6,0
	column	6
	term	0,8
	term	2,6
	term	4,4
	term	6,2
	term	8,0
	column	8
	term	0,10
	term	2,8
	term	4,6
	term	6,4
	term	8,2
	term	10,0
	column	10
	term	0,12
	term	2,10
	term	4,8
	term	6,6
	term	8,4
	term	10,2
	term	12,0
	column	12
	term	0,14
	term	2,12
	term	4,10
	term	6,8
	term	8,6
	term	10,4
	term	12,2
	term	14,0
	column	14
	term	2,14
	term	4,12
	term	6,10
	term	8,8
	term	10,6
	term	12,4
	term	14,2
	term	16,0
	column	16
	term	4,14
	term	6,12
	term	8,10
	term	10,8
	term	12,6
	term	14,4
	term	16,2
	column	18
	term	6,14
	term	8,12
	term	10,10
	term	12,8
	term	14,6
	term	16,4
	column	20
	term	8,14
	term	10,12
	term	12,10
	term	14,8
	term	16,6
	column	22
	term	10,14
	term	12,12
	term	14,10
	term	16,8
	column	24
	term	12,14
	term	14,12
	term	16,10
	column	26
	term	14,14
	term	16,12
	column	28
	term	16,14
	column	30
	pop	bp
	mov	di,si		; h
; with H the product's bits from 130 up, h = the low 130 bits + 4H + H;
; 4H is words 8 to 15 with the low two bits clear
	mov	ax,[prod+16]
	and	ax,0xfffc
	add	ax,[prod]
	mov	[di],ax
	mov	ax,[prod+18]
	adc	ax,[prod+2]
	mov	[di+2],ax
	mov	ax,[prod+20]
	adc	ax,[prod+4]
	mov	[di+4],ax
	mov	ax,[prod+22]
	adc	ax,[prod+6]
	mov	[di+6],ax
	mov	ax,[prod+24]
	adc	ax,[prod+8]
	mov	[di+8],ax
	mov	ax,[prod+26]
	adc	ax,[prod+10]
	mov	[di+10],ax
	mov	ax,[prod+28]
	adc	ax,[prod+12]
	mov	[di+12],ax
	mov	ax,[prod+30]
	adc	ax,[prod+14]
	mov	[di+14],ax
	sbb	dx,dx		; the carry, as 0 or -1
	mov	ax,[prod+16]
	and	ax,3
	sub	ax,dx
	mov	[di+16],ax
	shr	word [prod+30],1
	rcr	word [prod+28],1
	rcr	word [prod+26],1
	rcr	word [prod+24],1
	rcr	word [prod+22],1
	rcr	word [prod+20],1
	rcr	word [prod+18],1
	rcr	word [prod+16],1
	shr	word [prod+30],1
	rcr	word [prod+28],1
	rcr	word [prod+26],1
	rcr	word [prod+24],1
	rcr	word [prod+22],1
	rcr	word [prod+20],1
	rcr	word [prod+18],1
	rcr	word [prod+16],1
	mov	ax,[prod+16]
	add	[di],ax
	mov	ax,[prod+18]
	adc	[di+2],ax
	mov	ax,[prod+20]
	adc	[di+4],ax
	mov	ax,[prod+22]
	adc	[di+6],ax
	mov	ax,[prod+24]
	adc	[di+8],ax
	mov	ax,[prod+26]
	adc	[di+10],ax
	mov	ax,[prod+28]
	adc	[di+12],ax
	mov	ax,[prod+30]
	adc	[di+14],ax
	adc	word [di+16],0
	leave_
; ------------------------------------------------------------ GF(2^255-19)
;
; An element is 16 words, any value under 2^256 (x25519.c): 2^256 is 38.

; add ax to the element at di, and 38 more if that carries out of the top,
; which it can only do leaving a value too small to carry again
%macro	foldin	0
	add	[di],ax
	adc	word [di+2],0
	adc	word [di+4],0
	adc	word [di+6],0
	adc	word [di+8],0
	adc	word [di+10],0
	adc	word [di+12],0
	adc	word [di+14],0
	adc	word [di+16],0
	adc	word [di+18],0
	adc	word [di+20],0
	adc	word [di+22],0
	adc	word [di+24],0
	adc	word [di+26],0
	adc	word [di+28],0
	adc	word [di+30],0
	sbb	ax,ax
	and	ax,38
	add	[di],ax
%endmacro

%macro	addw	1
	mov	ax,[si+%1]
	adc	ax,[bx+%1]
	mov	[di+%1],ax
%endmacro

; fe_add(r, a, b)
_fe_add:
	enter_
	mov	di,[bp+4]
	mov	si,[bp+6]
	mov	bx,[bp+8]
	clc
	addw	0
	addw	2
	addw	4
	addw	6
	addw	8
	addw	10
	addw	12
	addw	14
	addw	16
	addw	18
	addw	20
	addw	22
	addw	24
	addw	26
	addw	28
	addw	30
	sbb	ax,ax
	and	ax,38
	foldin
	leave_

%macro	subw	1
	mov	ax,[si+%1]
	sbb	ax,[bx+%1]
	mov	[di+%1],ax
%endmacro

; fe_sub(r, a, b)
_fe_sub:
	enter_
	mov	di,[bp+4]
	mov	si,[bp+6]
	mov	bx,[bp+8]
	clc
	subw	0
	subw	2
	subw	4
	subw	6
	subw	8
	subw	10
	subw	12
	subw	14
	subw	16
	subw	18
	subw	20
	subw	22
	subw	24
	subw	26
	subw	28
	subw	30
	sbb	ax,ax		; a borrow added 2^256: take 38 off
	and	ax,38
	sub	[di],ax
	sbb	word [di+2],0
	sbb	word [di+4],0
	sbb	word [di+6],0
	sbb	word [di+8],0
	sbb	word [di+10],0
	sbb	word [di+12],0
	sbb	word [di+14],0
	sbb	word [di+16],0
	sbb	word [di+18],0
	sbb	word [di+20],0
	sbb	word [di+22],0
	sbb	word [di+24],0
	sbb	word [di+26],0
	sbb	word [di+28],0
	sbb	word [di+30],0
	sbb	ax,ax		; and again, which cannot borrow past word 0
	and	ax,38
	sub	[di],ax
	leave_

%macro	reduce	1		; r[i] = t[i] + 38 * t[16 + i] + carry, in cx
	mov	ax,[prod+32+%1]
	mul	si
	add	ax,[prod+%1]
	adc	dx,0
	add	ax,cx
	adc	dx,0
	mov	[di+%1],ax
	mov	cx,dx
%endmacro

; fe_mul(r, a, b); r may be a or b
_fe_mul:
	enter_
	mov	si,[bp+6]
	mov	di,[bp+8]
	push	bp
	xor	bx,bx
	xor	cx,cx
	xor	bp,bp
	term	0,0
	column	0
	term	0,2
	term	2,0
	column	2
	term	0,4
	term	2,2
	term	4,0
	column	4
	term	0,6
	term	2,4
	term	4,2
	term	6,0
	column	6
	term	0,8
	term	2,6
	term	4,4
	term	6,2
	term	8,0
	column	8
	term	0,10
	term	2,8
	term	4,6
	term	6,4
	term	8,2
	term	10,0
	column	10
	term	0,12
	term	2,10
	term	4,8
	term	6,6
	term	8,4
	term	10,2
	term	12,0
	column	12
	term	0,14
	term	2,12
	term	4,10
	term	6,8
	term	8,6
	term	10,4
	term	12,2
	term	14,0
	column	14
	term	0,16
	term	2,14
	term	4,12
	term	6,10
	term	8,8
	term	10,6
	term	12,4
	term	14,2
	term	16,0
	column	16
	term	0,18
	term	2,16
	term	4,14
	term	6,12
	term	8,10
	term	10,8
	term	12,6
	term	14,4
	term	16,2
	term	18,0
	column	18
	term	0,20
	term	2,18
	term	4,16
	term	6,14
	term	8,12
	term	10,10
	term	12,8
	term	14,6
	term	16,4
	term	18,2
	term	20,0
	column	20
	term	0,22
	term	2,20
	term	4,18
	term	6,16
	term	8,14
	term	10,12
	term	12,10
	term	14,8
	term	16,6
	term	18,4
	term	20,2
	term	22,0
	column	22
	term	0,24
	term	2,22
	term	4,20
	term	6,18
	term	8,16
	term	10,14
	term	12,12
	term	14,10
	term	16,8
	term	18,6
	term	20,4
	term	22,2
	term	24,0
	column	24
	term	0,26
	term	2,24
	term	4,22
	term	6,20
	term	8,18
	term	10,16
	term	12,14
	term	14,12
	term	16,10
	term	18,8
	term	20,6
	term	22,4
	term	24,2
	term	26,0
	column	26
	term	0,28
	term	2,26
	term	4,24
	term	6,22
	term	8,20
	term	10,18
	term	12,16
	term	14,14
	term	16,12
	term	18,10
	term	20,8
	term	22,6
	term	24,4
	term	26,2
	term	28,0
	column	28
	term	0,30
	term	2,28
	term	4,26
	term	6,24
	term	8,22
	term	10,20
	term	12,18
	term	14,16
	term	16,14
	term	18,12
	term	20,10
	term	22,8
	term	24,6
	term	26,4
	term	28,2
	term	30,0
	column	30
	term	2,30
	term	4,28
	term	6,26
	term	8,24
	term	10,22
	term	12,20
	term	14,18
	term	16,16
	term	18,14
	term	20,12
	term	22,10
	term	24,8
	term	26,6
	term	28,4
	term	30,2
	column	32
	term	4,30
	term	6,28
	term	8,26
	term	10,24
	term	12,22
	term	14,20
	term	16,18
	term	18,16
	term	20,14
	term	22,12
	term	24,10
	term	26,8
	term	28,6
	term	30,4
	column	34
	term	6,30
	term	8,28
	term	10,26
	term	12,24
	term	14,22
	term	16,20
	term	18,18
	term	20,16
	term	22,14
	term	24,12
	term	26,10
	term	28,8
	term	30,6
	column	36
	term	8,30
	term	10,28
	term	12,26
	term	14,24
	term	16,22
	term	18,20
	term	20,18
	term	22,16
	term	24,14
	term	26,12
	term	28,10
	term	30,8
	column	38
	term	10,30
	term	12,28
	term	14,26
	term	16,24
	term	18,22
	term	20,20
	term	22,18
	term	24,16
	term	26,14
	term	28,12
	term	30,10
	column	40
	term	12,30
	term	14,28
	term	16,26
	term	18,24
	term	20,22
	term	22,20
	term	24,18
	term	26,16
	term	28,14
	term	30,12
	column	42
	term	14,30
	term	16,28
	term	18,26
	term	20,24
	term	22,22
	term	24,20
	term	26,18
	term	28,16
	term	30,14
	column	44
	term	16,30
	term	18,28
	term	20,26
	term	22,24
	term	24,22
	term	26,20
	term	28,18
	term	30,16
	column	46
	term	18,30
	term	20,28
	term	22,26
	term	24,24
	term	26,22
	term	28,20
	term	30,18
	column	48
	term	20,30
	term	22,28
	term	24,26
	term	26,24
	term	28,22
	term	30,20
	column	50
	term	22,30
	term	24,28
	term	26,26
	term	28,24
	term	30,22
	column	52
	term	24,30
	term	26,28
	term	28,26
	term	30,24
	column	54
	term	26,30
	term	28,28
	term	30,26
	column	56
	term	28,30
	term	30,28
	column	58
	term	30,30
	column	60
	mov	[prod+62],bx
	pop	bp
	mov	di,[bp+4]
	mov	si,38
	xor	cx,cx
	reduce	0
	reduce	2
	reduce	4
	reduce	6
	reduce	8
	reduce	10
	reduce	12
	reduce	14
	reduce	16
	reduce	18
	reduce	20
	reduce	22
	reduce	24
	reduce	26
	reduce	28
	reduce	30
	mov	ax,cx		; at most 38: times 38 it is one word
	mul	si
	foldin
	leave_

%macro	swapw	1
	mov	ax,[si+%1]
	xor	ax,[di+%1]
	and	ax,dx
	xor	[si+%1],ax
	xor	[di+%1],ax
%endmacro

; fe_swap(a, b, bit): exchange them if bit is 1, in the same time either way
_fe_swap:
	enter_
	mov	si,[bp+4]
	mov	di,[bp+6]
	mov	dx,[bp+8]
	neg	dx
	swapw	0
	swapw	2
	swapw	4
	swapw	6
	swapw	8
	swapw	10
	swapw	12
	swapw	14
	swapw	16
	swapw	18
	swapw	20
	swapw	22
	swapw	24
	swapw	26
	swapw	28
	swapw	30
	leave_

	section	.data
shak:		; the round constants, low word first
	dw	0x2f98,0x428a, 0x4491,0x7137, 0xfbcf,0xb5c0, 0xdba5,0xe9b5
	dw	0xc25b,0x3956, 0x11f1,0x59f1, 0x82a4,0x923f, 0x5ed5,0xab1c
	dw	0xaa98,0xd807, 0x5b01,0x1283, 0x85be,0x2431, 0x7dc3,0x550c
	dw	0x5d74,0x72be, 0xb1fe,0x80de, 0x06a7,0x9bdc, 0xf174,0xc19b
	dw	0x69c1,0xe49b, 0x4786,0xefbe, 0x9dc6,0x0fc1, 0xa1cc,0x240c
	dw	0x2c6f,0x2de9, 0x84aa,0x4a74, 0xa9dc,0x5cb0, 0x88da,0x76f9
	dw	0x5152,0x983e, 0xc66d,0xa831, 0x27c8,0xb003, 0x7fc7,0xbf59
	dw	0x0bf3,0xc6e0, 0x9147,0xd5a7, 0x6351,0x06ca, 0x2967,0x1429
	dw	0x0a85,0x27b7, 0x2138,0x2e1b, 0x6dfc,0x4d2c, 0x0d13,0x5338
	dw	0x7354,0x650a, 0x0abb,0x766a, 0xc92e,0x81c2, 0x2c85,0x9272
	dw	0xe8a1,0xa2bf, 0x664b,0xa81a, 0x8b70,0xc24b, 0x51a3,0xc76c
	dw	0xe819,0xd192, 0x0624,0xd699, 0x3585,0xf40e, 0xa070,0x106a
	dw	0xc116,0x19a4, 0x6c08,0x1e37, 0x774c,0x2748, 0xbcb5,0x34b0
	dw	0x0cb3,0x391c, 0xaa4a,0x4ed8, 0xca4f,0x5b9c, 0x6ff3,0x682e
	dw	0x82ee,0x748f, 0x636f,0x78a5, 0x7814,0x84c8, 0x0208,0x8cc7
	dw	0xfffa,0x90be, 0x6ceb,0xa450, 0xa3f7,0xbef9, 0x78f2,0xc671
	section	.bss
shaw:	resb	256		; the message schedule
shav:	resb	288		; the working variables, sliding down
chx:	resb	64		; ChaCha20's state
prod:	resb	64		; a product before its reduction
