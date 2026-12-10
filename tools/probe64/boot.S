/* Phase 0 probe boot: Multiboot2 header, 32-bit entry, build identity
 * page tables (2MB pages, 0..512MB), enter long mode, jump to kmain64.
 * Freestanding GAS. Linked at 2MB (link.ld). */
	.section .multiboot2, "a"
	.align 8
mb2_start:
	.long 0xE85250D6		/* magic */
	.long 0			/* architecture: i386 */
	.long mb2_end - mb2_start	/* header length */
	.long -(0xE85250D6 + (mb2_end - mb2_start)) /* checksum */
	/* NOTE (0.2 finding): framebuffer request tag (type 5) makes
	 * GRUB i386-pc 2.12 abort with "unsupported tag: 0x8" in QEMU
	 * stdvga. Omitted; GRUB-set modes only (see docs/AMD64.md). */
	/* End tag */
	.short 0
	.short 0
	.long 8
mb2_end:

	.section .text.boot, "ax"
	.code32
	.globl _start
_start:
	cli
	/* Zero PML4+PDPT+4 PDs (24576 bytes). All table addressing via
	 * registers: absolute-symbol stores are the bug this avoids.
	 * Identity-map 0..4GB so MMIO BARs (e.g. AHCI at 0xFExxxxxx)
	 * are reachable. ebx (multiboot info) preserved throughout.
	 * Long mode is FOUR-level: CR3->PML4[0]->PDPT[0..3]->PD leaves. */
	leal pml4, %edi
	movl $6144, %ecx
	xorl %eax, %eax
	cld
	rep stosl
	/* PML4[0] -> PDPT */
	leal pml4, %edi
	leal pdpt, %eax
	orl $0x03, %eax
	movl %eax, (%edi)
	leal pdpt, %edi		/* walking PDPT ptr */
	leal pd, %edx		/* walking PD ptr */
	xorl %esi, %esi		/* table index 0..3 */
pdpt_loop:
	movl %edx, %eax
	orl $0x03, %eax
	movl %eax, (%edi)
	addl $8, %edi
	movl %esi, %eax
	shll $30, %eax		/* phys base = idx * 1GB (PDPT entry spans 1GB) */
	orl $0x83, %eax		/* +present+rw+PS; stepping by 2MB keeps low bits */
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
	/* CR4.PAE */
	movl %cr4, %eax
	orl $0x20, %eax
	movl %eax, %cr4
	/* CR3 = PML4 */
	leal pml4, %eax
	movl %eax, %cr3
	/* EFER.LME */
	movl $0xC0000080, %ecx
	rdmsr
	orl $0x100, %eax	/* LME */
	wrmsr
	/* CR0.PG + PE */
	movl %cr0, %eax
	orl $0x80000001, %eax
	movl %eax, %cr0
	lgdt gdtdesc
	/* far jump to 64-bit: push selector, push offset */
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
	movq %rbx, bootinfo_ptr(%rip)	/* ebx = multiboot2 info phys */
	call kmain64
1:	hlt
	jmp 1b

	.section .data
	.globl bootinfo_ptr
bootinfo_ptr: .quad 0

	.section .bss
	.align 4096
pml4:	.space 4096
pdpt:	.space 4096
pd:	.space 16384		/* 4 x 512 entries x 8 bytes */
	.align 16
	.space 16384
boot_stack_top:

	.section .rodata
	.align 8
gdt:
	.quad 0					/* null */
	.quad 0x00AF9A000000FFFF			/* 64-bit code, L=1 */
	.quad 0x00AF93000000FFFF			/* data */
gdt_end:
gdtdesc:
	.word gdt_end - gdt - 1
	.long gdt
