; vfork(): the parent gets the child's process ID, the child 0. The kernel
; returns a process ID in ax to both, and dx 1 in the child
; (sys/kern_fork.c). The 286's vfork is fork: every process has its own
; data segment (sys/ia16/vm286.c), so the two cannot share one.

	cpu	286
	bits	16
	section	.text
	global	_vfork
	extern	cerror
_vfork:
	mov	ax,66
	int	0x80
	jc	.err
	test	dx,dx
	jz	.parent
	xor	ax,ax
.parent:
	ret
.err:
	jmp	cerror
