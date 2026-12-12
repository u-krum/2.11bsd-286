; Real-mode loader for the B286EXE image format.

	cpu	8086
	bits	16
	org	0

IMAGE		equ	0x6000
MAXSEG		equ	16
HDRSIZE		equ	336

start:
	cli
	cld
	mov	ax,cs
	mov	ds,ax
	mov	es,ax
	mov	ss,ax
	mov	sp,0x7c00

	mov	ax,IMAGE
	mov	ds,ax
	mov	di,imagehdr
	xor	si,si
	mov	cx,HDRSIZE
	rep	movsb
	mov	ax,cs
	mov	ds,ax

	mov	ax,[imagehdr]
	cmp	ax,0x3242
	jne	fail
	mov	ax,[imagehdr+2]
	cmp	ax,0x3638
	jne	fail
	mov	cx,[imagehdr+10]
	test	cx,cx
	jz	fail
	cmp	cx,MAXSEG
	ja	fail
	mov	[nseg],cx
	mov	word [rec],16
	xor	bx,bx
	mov	[idx],bx

.segment:
	mov	bx,[rec]
	mov	ax,[imagehdr+bx+4]
	cmp	word [imagehdr+bx+6],0
	ja	fail
	mov	[segsize],ax
	mov	ax,[imagehdr+bx+8]
	cmp	word [imagehdr+bx+10],0
	ja	fail
	mov	[filesz],ax

	mov	ax,[imagehdr+bx+16]
	mov	dx,[imagehdr+bx+18]
	mov	cl,4
	shr	ax,cl
	mov	cl,12
	shl	dx,cl
	or	ax,dx
	mov	es,ax

	test	word [imagehdr+bx+2],2
	jnz	.notdata
	mov	ax,[imagehdr+bx+16]
	mov	[datalo],ax
	mov	ax,[imagehdr+bx+18]
	mov	[datahi],ax
	mov	ax,es
	mov	[dataseg],ax
.notdata:
	mov	cx,[filesz]
	jcxz	.nocopy
	mov	ax,[imagehdr+bx+12]
	mov	dx,[imagehdr+bx+14]
	mov	si,ax
	and	si,15
	jnz	fail
	mov	cl,4
	shr	ax,cl
	mov	cl,12
	shl	dx,cl
	or	ax,dx
	add	ax,IMAGE
	mov	cx,[filesz]		; again: the shifts took cl
	mov	ds,ax
	xor	si,si
	xor	di,di
	rep	movsb
	mov	ax,cs
	mov	ds,ax
.nocopy:
	mov	ax,[segsize]
	sub	ax,[filesz]
	jz	.next
	mov	cx,ax
	xor	ax,ax
	mov	di,[filesz]
	shr	cx,1
	rep	stosw
	jnc	.next
	stosb				; an odd length's last byte

.next:
	add	word [rec],20
	inc	word [idx]
	mov	ax,[idx]
	cmp	ax,[nseg]
	jb	.segment

	mov	bx,[imagehdr+12]
	mov	ax,20
	mul	bx
	add	ax,32
	mov	bx,ax
	mov	ax,[imagehdr+bx]
	mov	dx,[imagehdr+bx+2]
	mov	cl,4
	shr	ax,cl
	mov	cl,12
	shl	dx,cl
	or	ax,dx
	mov	[entryjmp+3],ax
	mov	ax,[imagehdr+14]
	mov	[entryjmp+1],ax

	mov	ax,[dataseg]
	test	ax,ax
	jz	fail
	mov	bx,[datalo]
	mov	dx,[datahi]
	mov	ds,ax
	mov	es,ax
	mov	ss,ax
	xor	sp,sp
entryjmp:
	jmp	0:0

fail:
	mov	al,'?'
	out	0xe9,al
	mov	al,0x7f
	out	0xf4,al
.halt:
	cli
	hlt
	jmp	.halt

imagehdr:	times	HDRSIZE db 0
nseg:		dw	0
idx:		dw	0
rec:		dw	0
segsize:	dw	0
filesz:		dw	0
dataseg:	dw	0
datalo:		dw	0
datahi:		dw	0
