/*
 * crt0.S - amd64 userland entry and machine routines: _start (the
 * ELF loader's stack: argc, argv[], 0, envp[], 0), the syscall gate
 * (__syscall6 and fork), setjmp/longjmp (jmp_buf = 8 longs: rbx rbp
 * r12 r13 r14 r15 rsp rip, matching the kernel's label_t), and the
 * signal trampoline sigaction installs (kern_sig2 sigaction's
 * sigtramp argument; sendsig enters here with the catcher in rax
 * and its frame at rsp: signum, code, scp, sigcontext).
 */

	.text
	.globl	_start
_start:
	leaq fxsave_area(%rip), %rax	/* init FPU/SSE state (else #UD) */
	fxsave (%rax)
	fxrstor (%rax)
	movq (%rsp), %rdi		/* argc */
	leaq 8(%rsp), %rsi		/* argv */
	leaq 16(%rsp,%rdi,8), %rdx	/* envp = &argv[argc+2] */
	movq %rdx, environ(%rip)
	movq (%rsi), %rax
	movq %rax, __progname(%rip)
	andq $-16, %rsp
	call main
	movq %rax, %rdi
	call exit			/* libc exit: flush stdio, then _exit */
	movl $1, %eax			/* SYS_exit (unreachable fallback) */
	syscall
1:	hlt
	jmp 1b

/*
 * __syscall6(nr, a1, a2, a3, a4, a5, a6): returns the kernel's rax
 * (-errno on error, docs/AMD64.md SS3). Args arrive SysV (rdi=nr,
 * rsi=a1, rdx=a2, rcx=a3, r8=a4, r9=a5, stack a6); the kernel wants
 * rax=nr, rdi=a1, rsi=a2, rdx=a3, r10=a4, r8=a5, r9=a6.
 */
	.globl	__syscall6
__syscall6:
	movq %rdi, %rax
	movq %rsi, %rdi
	movq %rdx, %rsi
	movq %rcx, %rdx
	movq %r8, %r10
	movq %r9, %r8
	movq 8(%rsp), %r9
	syscall
	ret

/*
 * fork(): the kernel returns the pid in rax in both processes and
 * r_val2 (1 child, 0 parent) in rdx -- the 2.11BSD fork convention
 * (kernfork.c). Child gets 0. Errors (-errno) become -1/errno.
 */
	.globl	fork
fork:
	movl $2, %eax
	syscall
	testq %rdx, %rdx
	jne 1f			/* child */
	cmpq $-4095, %rax
	jae 2f			/* error */
	ret
1:	xorl %eax, %eax
	ret
2:	negl %eax
	movl %eax, errno(%rip)
	movl $-1, %eax
	ret

/*
 * pipe(fds): r_val1 (read fd) in rax, r_val2 (write fd) in rdx
 * (sys_pipe.c's convention, like fork's).
 */
	.globl	pipe
pipe:
	movl $42, %eax
	syscall
	cmpq $-4095, %rax
	jae 1f
	movl %eax, (%rdi)
	movl %edx, 4(%rdi)
	xorl %eax, %eax
	ret
1:	negl %eax
	movl %eax, errno(%rip)
	movl $-1, %eax
	ret

/*
 * setjmp(env) / longjmp(env, val): env[0..5] = rbx rbp r12 r13 r14
 * r15, env[6] = rsp (as after the call's ret), env[7] = return rip.
 */
	.globl	setjmp
setjmp:
	movq %rbx, 0(%rdi)
	movq %rbp, 8(%rdi)
	movq %r12, 16(%rdi)
	movq %r13, 24(%rdi)
	movq %r14, 32(%rdi)
	movq %r15, 40(%rdi)
	leaq 8(%rsp), %rax
	movq %rax, 48(%rdi)
	movq (%rsp), %rax
	movq %rax, 56(%rdi)
	xorl %eax, %eax
	ret

	.globl	longjmp
longjmp:
	movq %rsi, %rax
	testq %rax, %rax
	jne 1f
	movl $1, %eax
1:	movq 0(%rdi), %rbx
	movq 8(%rdi), %rbp
	movq 16(%rdi), %r12
	movq 24(%rdi), %r13
	movq 32(%rdi), %r14
	movq 40(%rdi), %r15
	movq 48(%rdi), %rsp
	jmp *56(%rdi)

/*
 * sigtramp: entered by sendsig with the catcher in rax and the
 * sigframe at rsp (signum, code, scp, sigcontext). Calls the
 * catcher(signo, code, scp) and sigreturns on its return.
 */
	.globl	sigtramp
sigtramp:
	movq %rax, %r11		/* catcher */
	movq (%rsp), %rdi	/* signo */
	movq 8(%rsp), %rsi	/* code */
	movq 16(%rsp), %rdx	/* scp */
	leaq .Lsigret(%rip), %rax
	pushq %rax
	jmp *%r11
.Lsigret:
	movq 16(%rsp), %rdi	/* scp */
	movl $103, %eax		/* SYS_sigreturn */
	syscall
	movl $1, %eax		/* sigreturn failed: exit(1) instead */
	movl $1, %edi
	syscall
1:	hlt
	jmp 1b

/* sigreturn(scp) as a plain callable: the trampoline uses the
 * syscall directly; libc's sigreturn() wrapper is in libc.c. */

	.data
	.globl	environ
environ:
	.quad 0
	.globl	__progname
__progname:
	.quad 0
	.align 16
fxsave_area:
	.space 512
