/*
 * amd64 kernel entry: Multiboot2 header, 32-bit entry stub, identity
 * page tables, long mode, then 64-bit C (bsd_main64 in early64.c).
 *
 * The boot sequence is the Phase 0.1 probe's, proven under GRUB/QEMU
 * q35 (tools/probe64, docs/AMD64.md §7), generalized here: four-level
 * identity map 0..4GB with 2MB leaves (LM is four-level: CR3 -> PML4
 * -> PDPT -> PD; a three-level map faults with reserved-bit errors
 * at high MMIO). Table addressing is register-only — absolute-symbol
 * stores assembled to garbage in the probe. ebx (the Multiboot2 info
 * pointer) is preserved across the 32-bit stub and saved for C.
 *
 * GDT layout (machine.h): 0 null, 8 kcode64, 0x10 kdata, 0x18 ucode,
 * 0x20 udata, 0x28 TSS (two slots; filled by Phase 2 trap work).
 * The IDT is left empty (limit 0) here: interrupts stay off until
 * trap.c installs gates; any delivery before that triple-faults,
 * which the serial banner distinguishes from a hang.
 */
	.section .multiboot2, "a"
	.align 8
mb2_start:
	.long 0xE85250D6
	.long 0
	.long mb2_end - mb2_start
	.long -(0xE85250D6 + (mb2_end - mb2_start))
	/* No framebuffer request tag: GRUB i386-pc aborts on it in
	 * QEMU stdvga (probe 0.2). The kernel takes the mode GRUB set. */
	.short 0
	.short 0
	.long 8
mb2_end:

	.section .text.boot, "ax"
	.code32
	.globl _start
_start:
	cli
	leal pml4, %edi
	movl $6144, %ecx		/* (4096 + 4096 + 4*4096) / 4 */
	xorl %eax, %eax
	cld
	rep stosl
	leal pml4, %edi
	leal pdpt, %eax
	orl $0x03, %eax
	movl %eax, (%edi)
	leal pdpt, %edi
	leal pd, %edx
	xorl %esi, %esi
pdpt_loop:
	movl %edx, %eax
	orl $0x03, %eax
	movl %eax, (%edi)
	addl $8, %edi
	movl %esi, %eax
	shll $30, %eax
	orl $0x83, %eax
	movl $512, %ebp
pd_loop:
	movl %eax, (%edx)
	movl $0, 4(%edx)
	addl $0x200000, %eax
	addl $8, %edx
	decl %ebp
	jnz pd_loop
	incl %esi
	cmpl $4, %esi
	jne pdpt_loop
	movl %cr4, %eax
	orl $0x220, %eax	/* CR4.PAE|OSFXSR: paging + SSE in ring 3 */
	movl %eax, %cr4
	movl %cr0, %eax
	andl $0xfffffff3, %eax	/* clear CR0.EM|TS (GRUB leaves EM set: #UD) */
	movl %eax, %cr0
	fninit			/* SSE state is #UD until FPU/MXCSR init */
	leal pml4, %eax
	movl %eax, %cr3
	movl $0xC0000080, %ecx
	rdmsr
	orl $0x100, %eax
	wrmsr
	movl %cr0, %eax
	orl $0x80000001, %eax
	movl %eax, %cr0
	lgdt gdtdesc
	pushl $0x08
	pushl $long_entry
	retfl
	.code64
long_entry:
	movq $0x10, %rax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movq amd64_kstack_top_ptr(%rip), %rsp	/* uarea kernel stack (machdep.c) */
	movq %rbx, bootinfo_ptr(%rip)
	movq bootinfo_ptr(%rip), %rdi
	call bsd_main64
1:	hlt
	jmp 1b

/*
 * setjmp(label_t *) / longjmp(label_t *, int): SysV callee-saved set.
 * label_t.val[] = {rbx, rbp, r12, r13, r14, r15, rsp, rip}
 * (sys/h/types.h, amd64 branch; offsets in 8-byte slots).
 */
	.section .text.boot, "ax"
	.code64
	.globl setjmp
setjmp:
	movq %rbx, 0(%rdi)
	movq %rbp, 8(%rdi)
	movq %r12, 16(%rdi)
	movq %r13, 24(%rdi)
	movq %r14, 32(%rdi)
	movq %r15, 40(%rdi)
	leaq 8(%rsp), %rax	/* rsp as the caller sees it after ret */
	movq %rax, 48(%rdi)
	movq (%rsp), %rax	/* return rip */
	movq %rax, 56(%rdi)
	xorl %eax, %eax
	ret

	.globl longjmp
longjmp:	/* longjmp(addr_frame, env) (kern_synch.c/kern_fork.c):
		 * cross-process, first switch u areas (vm64_uswitch
		 * copies the target's u + stack into the fixed area),
		 * then restore env. setjmp returns 1. */
	movq ucur(%rip), %rax
	cmpq %rdi, %rax
	je 1f
	movq %rsi, %rbx		/* env, callee-saved across the calls */
	movq %rdi, %r12		/* target frame, also callee-saved */
	movq %rsp, %rsi		/* sp */
	call vm64_uswitch_save	/* (addr=rdi unused, sp=rsi) */
	movq vm64_tmpstack_top(%rip), %rsp	/* temp stack: the load
						 * overwrites the live one */
	movq %r12, %rdi
	movq %rbx, %rsi
	call vm64_uswitch_load	/* (addr=rdi, env=rsi) */
	movq %rbx, %rsi
1:	movq 0(%rsi), %rbx
	movq 8(%rsi), %rbp
	movq 16(%rsi), %r12
	movq 24(%rsi), %r13
	movq 32(%rsi), %r14
	movq 40(%rsi), %r15
	movq 48(%rsi), %rsp
	movl $1, %eax
	jmp *56(%rsi)


/*
 * Trap/interrupt stubs. Every vector joins trap_common with the stack
 * normalized to: [vec][err][rip][cs][rflags]([rsp][ss]) and registers
 * pushed in rax..r15 order, so the frame matches machine/reg.h slot
 * order (r15 lowest). trap64(struct reg *frame) in trap.c.
 */
	.section .text.boot, "ax"
	.code64
	.macro VEC_NOERR name, num
	.globl \name
\name:
	pushq $0
	pushq $\num
	jmp trap_common
	.endm
	.macro VEC_ERR name, num
	.globl \name
\name:
	pushq $\num
	jmp trap_common
	.endm

	VEC_NOERR vec0, 0
	VEC_NOERR vec1, 1
	VEC_NOERR vec2, 2
	VEC_NOERR vec3, 3
	VEC_NOERR vec4, 4
	VEC_NOERR vec5, 5
	VEC_NOERR vec6, 6
	VEC_NOERR vec7, 7
	VEC_ERR   vec8, 8
	VEC_NOERR vec9, 9
	VEC_ERR   vec10, 10
	VEC_ERR   vec11, 11
	VEC_ERR   vec12, 12
	VEC_ERR   vec13, 13
	VEC_ERR   vec14, 14
	VEC_NOERR vec15, 15
	VEC_NOERR vec16, 16
	VEC_ERR   vec17, 17
	VEC_NOERR vec18, 18
	VEC_NOERR vec19, 19
	VEC_NOERR vec20, 20
	VEC_ERR   vec21, 21
	VEC_NOERR vec22, 22
	VEC_NOERR vec23, 23
	VEC_NOERR vec24, 24
	VEC_NOERR vec25, 25
	VEC_NOERR vec26, 26
	VEC_NOERR vec27, 27
	VEC_NOERR vec28, 28
	VEC_ERR   vec29, 29
	VEC_ERR   vec30, 30
	VEC_NOERR vec31, 31

	VEC_NOERR vecirq0, 32
	VEC_NOERR vecirq1, 33
	VEC_NOERR vecirq2, 34
	VEC_NOERR vecirq3, 35
	VEC_NOERR vecirq4, 36
	VEC_NOERR vecirq5, 37
	VEC_NOERR vecirq6, 38
	VEC_NOERR vecirq7, 39
	VEC_NOERR vecirq8, 40
	VEC_NOERR vecirq9, 41
	VEC_NOERR vecirq10, 42
	VEC_NOERR vecirq11, 43
	VEC_NOERR vecirq12, 44
	VEC_NOERR vecirq13, 45
	VEC_NOERR vecirq14, 46
	VEC_NOERR vecirq15, 47
	VEC_NOERR vecbad, 255

	.globl trap_common
trap_common:
	/* Ring-3 origin (cs at rsp+24, the low byte): swapgs to the
	 * per-CPU kernel GS, as syscall_entry does. The flag lives in
	 * trap_swapgs (not on the stack: the reg frame layout trap64
	 * reads must not shift); single CPU + IF-off gate makes a
	 * plain variable safe. Kernel code reached from
	 * trap64/exit1/swtch dereferences %gs (per-CPU stack),
	 * which is wrong without this. */
	testb $3, 24(%rsp)
	je 1f
	swapgs
	movl $1, trap_swapgs(%rip)
	jmp 2f
1:
	movl $0, trap_swapgs(%rip)
2:
	pushq %rax
	pushq %rbx
	pushq %rcx
	pushq %rdx
	pushq %rsi
	pushq %rdi
	pushq %rbp
	pushq %r8
	pushq %r9
	pushq %r10
	pushq %r11
	pushq %r12
	pushq %r13
	pushq %r14
	pushq %r15
	movq %rsp, %rdi		/* struct reg *frame */
	movq %rsp, %rbp
	andq $-16, %rsp		/* SysV entry alignment */
	call trap64
	movq %rbp, %rsp
	popq %r15
	popq %r14
	popq %r13
	popq %r12
	popq %r11
	popq %r10
	popq %r9
	popq %r8
	popq %rbp
	popq %rdi
	popq %rsi
	popq %rdx
	popq %rcx
	popq %rbx
	popq %rax
	cmpl $0, trap_swapgs(%rip)
	je 2f
	swapgs
2:
	addq $16, %rsp		/* skip vec+err slots; iretq wants rip on top */
	iretq
/*
 * System call entry (STAR/LSTAR, set up in pm_init64): the CPU puts
 * the return rip in rcx and rflags in r11, loads CS/SS from STAR and
 * clears IF (SFMASK). Number in rax, args rdi rsi rdx r10 r8 r9
 * (docs/AMD64.md SS3). GS swaps to the per-CPU area (amd64_cpu0:
 * kstack at offset 0, saved user rsp at 8); the frame built matches
 * machine/reg.h exactly, vec=250 marks the syscall.
 */
	.globl syscall_entry
syscall_entry:
	swapgs
	movq %rsp, %gs:8		/* user rsp */
	movq %gs:0, %rsp		/* kernel stack top */
	pushq $0x23			/* ss: SEL_UDATA|3 */
	pushq %gs:8			/* rsp */
	pushq %r11			/* rflags */
	pushq $0x2b			/* cs: SEL_UCODE|3 */
	pushq %rcx			/* rip */
	pushq $0			/* err */
	pushq $250			/* vec: syscall */
	pushq %rax
	pushq %rbx
	pushq %rcx
	pushq %rdx
	pushq %rsi
	pushq %rdi
	pushq %rbp
	pushq %r8
	pushq %r9
	pushq %r10
	pushq %r11
	pushq %r12
	pushq %r13
	pushq %r14
	pushq %r15
	movq %rsp, %rdi
	call syscall64			/* top is 16-aligned, 22 pushes = 176B */
	popq %r15
	popq %r14
	popq %r13
	popq %r12
	popq %r11
	popq %r10
	popq %r9
	popq %r8
	popq %rbp
	popq %rdi
	popq %rsi
	popq %rdx
	popq %rcx
	popq %rbx
	popq %rax
	movq 16(%rsp), %rcx		/* rip (slot 17) */
	movq 32(%rsp), %r11		/* rflags (slot 19) */
	movq 40(%rsp), %r10		/* user rsp (slot 20); r10 is a dead
					 * arg register here, rdx is not
					 * (fork's r_val2 rides in rdx) */
	movq %r10, %rsp
	swapgs
	sysretq


	.section .data
	.globl bootinfo_ptr
bootinfo_ptr: .quad 0
	.globl trap_swapgs
trap_swapgs: .long 0	/* trap_common set it when it swapgs'd */

	.section .bss
	.align 4096
pml4:	.space 4096
pdpt:	.space 4096
pd:	.space 16384
	.align 16
	.space 32768
	.globl boot_stack_top
boot_stack_top:

	.section .data
	.align 8
	.globl gdt
gdt:
	.quad 0
	.quad 0x00AF9A000000FFFF	/* kernel code 64 (SEL_KCODE 0x08) */
	.quad 0x00AF93000000FFFF	/* kernel data (SEL_KDATA 0x10) */
	.quad 0			/* unused (sysret SS lands here never) */
	.quad 0x00AFF3000000FFFF	/* user data (SEL_UDATA 0x20) */
	.quad 0x00AFFA000000FFFF	/* user code 64 (SEL_UCODE 0x28) */
	.quad 0, 0			/* TSS placeholder (SEL_TSS 0x30) */
gdt_end:
gdtdesc:
	.word gdt_end - gdt - 1
	.long gdt

/*
 * Process 1's first program (ia16/locore.asm's icode): exec
 * /sbin/init by the syscall convention (docs/AMD64.md SS3: number in
 * rax, args rdi rsi rdx), and exit if that fails. main() copies it
 * verbatim to UTEXT (init_main.c), so all references are RIP-relative
 * and argv[0] is built at runtime from its own address.
 */
	.section .data
	.align 8
	.globl icode, szicode
icode:
	leaq icargv(%rip), %rsi	/* argv array on the stack-free path below */
	leaq icinit(%rip), %rdi
	leaq icinit(%rip), %rax
	movq %rax, (%rsi)	/* argv[0] = path */
	leaq icdash(%rip), %rax
	movq %rax, 8(%rsi)	/* argv[1] = "-" (howto=0: autoboot/multiuser) */
	xorl %edx, %edx
	movl $59, %eax		/* SYS_execve */
	syscall
	movl $1, %eax		/* SYS_exit */
	movl $1, %edi
	syscall
1:	hlt
	jmp 1b
icinit:	.asciz "/sbin/init"
icdash:	.asciz "-"
	.align 8
icargv:	.quad 0, 0, 0		/* argv[0], argv[1] filled in above, argv[2] = NULL */
szicode:	.long . - icode
