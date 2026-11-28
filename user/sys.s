; sys.s - the system calls the boot programs use, by docs/ABI.md section
; 8: the number in ax, the arguments where the caller pushed them (at sp+2
; in the kernel's view, above this stub's return address), and carry set
; with the error number in ax on failure. What 2.11BSD's libc/pdp/sys
; does, for the 286.

	cpu	286
	bits	16
	section	.text
	extern	_errno

	global	_exit, _read, _write, _open, _close, _wait4, _execv
	global	_execve, _getpid, _dup, _sync, _reboot, _fork, _ioctl
	global	_chdir, _mknod, _unlink, _link, _kill, _getppid, _sbrk
	global	_pipe, _gettimeofday, _sigaction, _sigprocmask
	global	cerror

_exit:	mov	ax,1
	int	0x80
	jmp	_exit
_fork:	mov	ax,2
	int	0x80
	jc	cerror
	test	dx,dx			; 1 in the child (kern_fork.c)
	jz	.parent
	xor	ax,ax
.parent:
	ret
_read:	mov	ax,3
	jmp	syscall
_write:	mov	ax,4
	jmp	syscall
_open:	mov	ax,5
	jmp	syscall
_close:	mov	ax,6
	jmp	syscall
_wait4:	mov	ax,7
	jmp	syscall
_link:	mov	ax,9
	jmp	syscall
_unlink:	mov	ax,10
	jmp	syscall
_execv:	mov	ax,11
	jmp	syscall
_chdir:	mov	ax,12
	jmp	syscall
_mknod:	mov	ax,14
	jmp	syscall
_sbrk:	mov	ax,69
	jmp	syscall
_getpid:	mov	ax,20
	jmp	syscall
_kill:	mov	ax,37
	jmp	syscall
_sync:	mov	ax,36
	jmp	syscall
_getppid:	mov	ax,27
	jmp	syscall
_dup:	mov	ax,41
	jmp	syscall
_ioctl:	mov	ax,54
	jmp	syscall
_reboot:	mov	ax,55
	jmp	syscall
_execve:	mov	ax,59
	jmp	syscall

; pipe(fds): the two descriptors come back in ax and dx.
_pipe:	mov	ax,42
	int	0x80
	jc	cerror
	mov	bx,sp
	mov	bx,[bx+2]
	mov	[bx],ax
	mov	[bx+2],dx
	xor	ax,ax
	ret
_gettimeofday:	mov	ax,116
	jmp	syscall
_sigprocmask:	mov	ax,32
	jmp	syscall

; sigaction(sig, act, oact): the kernel's takes the trampoline first
; (sys/kern_sig2.c), which sendsig() starts a handler through.
_sigaction:
	mov	bx,sp
	push	word [bx+6]
	push	word [bx+4]
	push	word [bx+2]
	push	sigtramp
	push	word [bx]		; where the kernel expects a return
	mov	ax,31
	int	0x80
	jc	.err
	add	sp,10
	ret
.err:
	add	sp,10
	jmp	cerror

; A handler's start (sys/i286/machdep.c, sendsig): ax is the handler and
; the stack is its arguments, signum, code and scp, above the saved
; context; afterwards sigreturn(scp) puts the context back.
sigtramp:
	call	ax
	mov	bx,sp
	push	word [bx+4]
	push	ax
	mov	ax,103
	int	0x80
.hang:
	jmp	.hang

; The common path: the stub's caller's return address is at sp, so the
; arguments are where the kernel looks.
syscall:
	int	0x80
	jc	cerror
	ret
cerror:
	mov	[_errno],ax
	mov	ax,-1
	mov	dx,-1
	ret
