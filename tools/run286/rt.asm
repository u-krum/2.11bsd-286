; run286's runtime: what a test program needs around compiled C.
;
; _start must be the first code in the image (link.ld puts this file
; first): the boot sector jumps to TEXTSEG:0.  cret is the shared
; epilogue of docs/ABI.md section 4.  out(c) writes a byte to QEMU's
; debug console and exit(n) ends the run through QEMU's isa-debug-exit
; device, which makes QEMU exit with status 2n+1.

	cpu	286
	bits	16

	section	.text
	global	_start, cret, _out, _exit
	extern	_main

_start:
	call	_main
	push	ax
	call	_exit

cret:
	lea	sp,[bp-4]
	pop	di
	pop	si
	pop	bp
	ret

_out:
	push	bp
	mov	bp,sp
	mov	al,[bp+4]
	out	0xe9,al
	pop	bp
	ret

_exit:
	push	bp
	mov	bp,sp
	mov	al,[bp+4]
	out	0xf4,al
.hang:	cli
	hlt
	jmp	.hang
