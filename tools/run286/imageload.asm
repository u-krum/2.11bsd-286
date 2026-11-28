; B286EXE stage 2: copy every payload, build one GDT descriptor per image
; segment, and enter protected mode at the image's entry.

	cpu	286
	bits	16
	org	0

IMAGE		equ	0x5000
SEL_SEG_BASE	equ	0x18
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

	; Copy the bounded image header/record array out of the source image
	; before segment loads change DS and ES.
	push	ds
	mov	ax,IMAGE
	mov	ds,ax
	mov	di,imagehdr
	xor	si,si
	mov	cx,HDRSIZE
	rep	movsb
	pop	ds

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

	; GDT entry 3+n, matching selector SEL_SEG_BASE+8*n.
	mov	ax,[idx]
	shl	ax,3
	add	ax,gdt_start + 8*3
	mov	di,ax
	mov	ax,[segsize]
	dec	ax
	test	word [imagehdr+bx+2],2
	jz	.data_desc
	mov	word [di],ax
	mov	byte [di+5],0x9a
	jmp	.desc_base
.data_desc:
	mov	word [di],0xffff
	mov	byte [di+5],0x92
	mov	ax,SEL_SEG_BASE
	mov	cx,[idx]
	shl	cx,3
	add	ax,cx
	mov	[dataselector],ax
	mov	ax,[imagehdr+bx+16]
	mov	[datalo],ax
	mov	ax,[imagehdr+bx+18]
	mov	[datahi],ax
.desc_base:
	mov	ax,[imagehdr+bx+16]
	mov	[di+2],ax
	mov	al,[imagehdr+bx+18]
	mov	[di+4],al
	mov	word [di+6],0

	; Set the destination segment even for a bss-only segment.
	mov	ax,[imagehdr+bx+16]
	mov	dx,[imagehdr+bx+18]
	shr	ax,4
	shl	dx,12
	or	ax,dx
	mov	es,ax
	mov	cx,[filesz]
	jcxz	.nocopy
	; A payload offset is sector aligned. Convert it to real-mode
	; paragraphs.
	mov	ax,[imagehdr+bx+12]
	mov	dx,[imagehdr+bx+14]
	mov	si,ax
	and	si,15
	jz	.aligned
	jmp	fail
.aligned:
	shr	ax,4
	shl	dx,12
	or	ax,dx
	add	ax,IMAGE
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
	mov	dx,ax
	shr	dx,1
	mov	cx,dx
	xor	ax,ax
	xor	di,di
	mov	di,[filesz]
	rep	stosw

.next:
	add	word [rec],20
	inc	word [idx]
	mov	ax,[idx]
	cmp	ax,[nseg]
	jb	.segment

	mov	ax,[imagehdr+12]
	shl	ax,3
	add	ax,SEL_SEG_BASE
	mov	[entryjmp+3],ax
	mov	ax,[imagehdr+14]
	mov	[entryjmp+1],ax
	mov	ax,[nseg]
	shl	ax,3
	add	ax,8*3-1
	mov	[gdt_ptr],ax

	; Descriptor 1, selector 0x08, is the table itself as data, so that
	; the kernel can copy the image's descriptors into a table of its own.
	mov	[gdt_start+8],ax
	mov	ax,[gdt_ptr+2]
	mov	[gdt_start+8+2],ax
	mov	al,[gdt_ptr+4]
	mov	[gdt_start+8+4],al
	mov	byte [gdt_start+8+5],0x92
	mov	word [gdt_start+8+6],0

	; The AT 8042 path is the proven A20 sequence.  Port 0x92 is a
	; second compatible path, with reset bit 0 forced off.
	call	kbc_wait
	mov	al,0xd1
	out	0x64,al
	call	kbc_wait
	mov	al,0xdf
	out	0x60,al
	call	kbc_wait
	in	al,0x92
	or	al,2
	and	al,0xfe
	out	0x92,al

	cli
	lgdt	[gdt_ptr]
	smsw	ax
	or	ax,1
	lmsw	ax
	mov	ax,[dataselector]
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
.halt:	cli
	hlt
	jmp	.halt

kbc_wait:
	xor	cx,cx
.poll:
	in	al,0x64
	test	al,2
	loopnz	.poll
	ret

	align	8
gdt_start:
	times	8*3 db 0
	times	8*MAXSEG db 0
gdt_end:
gdt_ptr:
	dw	0
	dd	0x08000 + gdt_start

imagehdr:	times	HDRSIZE db 0
nseg:		dw	0
idx:		dw	0
rec:		dw	0
segsize:	dw	0
filesz:		dw	0
dataselector:	dw	0
datalo:		dw	0
datahi:		dw	0
