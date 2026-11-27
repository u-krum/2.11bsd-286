; Boot sector for run286: load a small-model program and run it.
;
; The floppy image is this sector, then the program's code, then its
; initialized data, each a whole number of sectors.  run286.py patches
; their sector counts into ntext and ndata below.
;
; Real mode stands in for the 286's protected mode here: the code is the
; same 16-bit code, and the ABI's model (docs/ABI.md section 1) is two
; segments, code at TEXTSEG:0 and data at DATASEG:0, with SS = DS = ES.
; The data segment is zeroed first, which is the BSS, and the stack
; starts at its top.

	cpu	286
	bits	16
	org	0x7c00

TEXTSEG	equ	0x1000
DATASEG	equ	0x2000
SPT	equ	18		; 1.44M floppy: sectors per track
HEADS	equ	2

start:
	cli
	cld			; docs/ABI.md: the direction flag is clear
	xor	ax,ax
	mov	ds,ax
	mov	ss,ax
	mov	sp,0x7c00
	sti
	mov	[drive],dl

	mov	ax,DATASEG	; zero the whole data segment
	mov	es,ax
	xor	di,di
	mov	cx,0x8000
	xor	ax,ax
	rep	stosw

	mov	si,1		; the code starts at LBA 1
	mov	ax,TEXTSEG
	mov	es,ax
	mov	cx,[ntext]
	call	load
	mov	ax,DATASEG
	mov	es,ax
	mov	cx,[ndata]
	call	load

	mov	ax,DATASEG
	mov	ds,ax
	mov	es,ax
	cli
	mov	ss,ax
	xor	sp,sp		; the first push lands at 0xfffe
	sti
	jmp	TEXTSEG:0

; Read cx sectors starting at LBA si into es:0 onward, one at a time.
load:
	jcxz	.done
.next:
	push	cx
	mov	ax,si
	xor	dx,dx
	mov	bx,SPT
	div	bx		; ax = track, dx = sector - 1
	mov	cl,dl
	inc	cl
	xor	dx,dx
	mov	bx,HEADS
	div	bx		; ax = cylinder, dx = head
	mov	ch,al
	mov	dh,dl
	mov	dl,[drive]
	xor	bx,bx
	mov	ax,0x0201
	int	0x13
	jc	.fail
	mov	ax,es
	add	ax,512/16
	mov	es,ax
	inc	si
	pop	cx
	loop	.next
.done:
	ret
.fail:
	mov	al,'!'
	out	0xe9,al
	mov	al,0x7f		; QEMU exits with 255
	out	0xf4,al
	hlt

drive:	db	0

	times	0x1fa-($-$$) db 0
ntext:	dw	0		; offset 0x1fa
ndata:	dw	0		; offset 0x1fc
	dw	0xaa55
