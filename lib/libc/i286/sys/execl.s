; The exec family that builds execve's arguments, as pdp/sys/execl.s,
; execle.s and execv.s:
;	execl(name, arg0, ..., 0)		the arguments are argv
;	execle(name, arg0, ..., 0, envp)
;	execv(name, argv)			the environment is environ
; If execve returns, it failed.

	cpu	286
	bits	16
	section	.text
	global	_execl, _execle, _execv
	extern	cerror, _environ

_execl:
	mov	bx,sp
	push	word [_environ]
	lea	ax,[bx+4]
	push	ax
	push	word [bx+2]
	jmp	exec

_execle:
	mov	bx,sp
	add	bx,4
.find:
	cmp	word [bx],0
	lea	bx,[bx+2]
	jne	.find
	mov	ax,[bx]			; envp, after argv's 0
	mov	bx,sp
	push	ax
	lea	ax,[bx+4]
	push	ax
	push	word [bx+2]
	jmp	exec

_execv:
	mov	bx,sp
	push	word [_environ]
	push	word [bx+4]
	push	word [bx+2]

exec:
	push	ax			; where the kernel expects a return address
	mov	ax,59
	int	0x80
	add	sp,8
	jmp	cerror
