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
	orl $0x20, %eax
	movl %eax, %cr4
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
	leaq boot_stack_top(%rip), %rsp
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
longjmp:
	movq %rsi, %rax		/* return value */
	testq %rax, %rax
	jnz 2f
	movl $1, %eax
2:	movq 0(%rdi), %rbx
	movq 8(%rdi), %rbp
	movq 16(%rdi), %r12
	movq 24(%rdi), %r13
	movq 32(%rdi), %r14
	movq 40(%rdi), %r15
	movq 48(%rdi), %rsp
	jmp *56(%rdi)

	.section .data
	.globl bootinfo_ptr
bootinfo_ptr: .quad 0

	.section .bss
	.align 4096
pml4:	.space 4096
pdpt:	.space 4096
pd:	.space 16384
	.align 16
	.space 32768
boot_stack_top:

	.section .rodata
	.align 8
gdt:
	.quad 0
	.quad 0x00AF9A000000FFFF	/* kernel code 64 (SEL_KCODE 0x08) */
	.quad 0x00AF93000000FFFF	/* kernel data (SEL_KDATA 0x10) */
	.quad 0x00AFFA000000FFFF	/* user code 64 (SEL_UCODE 0x18) */
	.quad 0x00AFF300000000FFFF	/* user data (SEL_UDATA 0x20) */
	.quad 0, 0			/* TSS placeholder (SEL_TSS 0x28) */
gdt_end:
gdtdesc:
	.word gdt_end - gdt - 1
	.long gdt
