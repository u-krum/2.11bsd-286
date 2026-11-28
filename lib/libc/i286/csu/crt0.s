; crt0.s - a 286 program's start: what 2.11BSD's pdp/csu/crt0.s does.
;
; exec (sys/kern_exec.c) leaves the stack as argc, argv[0..argc-1], 0,
; envp[...], 0, then the strings, with DS = ES = SS the program's data
; segment. main(argc, argv, envp) is called, and its return is exit's
; argument.

	cpu	286
	bits	16
	section	.text
	global	start
	extern	_main, _exit, _strrchr
start:				; no _: that would be C's start()
	mov	bx,sp
	mov	ax,[bx]			; argc
	lea	cx,[bx+2]		; argv
	mov	dx,ax
	inc	dx
	shl	dx,1
	add	dx,cx			; envp: past argv's null
	mov	[_environ],dx
	mov	bx,cx
	mov	bx,[bx]			; argv[0], or 0
	mov	[___progname],bx
	test	bx,bx
	jz	.call
	push	ax
	push	cx
	push	dx
	push	word '/'
	push	bx
	call	_strrchr		; __progname: past argv[0]'s last /
	add	sp,4
	test	ax,ax
	jz	.noslash
	inc	ax
	mov	[___progname],ax
.noslash:
	pop	dx
	pop	cx
	pop	ax
.call:
	push	dx
	push	cx
	push	ax
	call	_main
	add	sp,6
	push	ax
	call	_exit
.hang:
	jmp	.hang

; A call through the pointer in bx, made here in code segment 0, where it
; means what it says: for modules assembled with as -m (cc286 -M) in
; other segments (docs/OBJECT.md section 5).
	global	___icall
___icall:
	jmp	bx

; The common C epilogue (docs/ABI.md section 4), which every function
; c1 compiles jumps to.
	global	cret
cret:
	lea	sp,[bp-4]
	pop	di
	pop	si
	pop	bp
	ret

	section	.data
	global	_environ, ___progname
	; The program's name, for 4.4BSD's err() and getopt(): upstream keeps
	; it at address 0, so that no object's address is a null pointer
	; and a program reading through one finds argv[0].
___progname:
	dw	0
_environ:
	dw	0
