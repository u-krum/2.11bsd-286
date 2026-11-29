/*
 * 80286 machine declarations for the kernel: the descriptor table, the
 * trap frame and what the machine layer's assembly (locore.asm) and C
 * share.
 *
 * The kernel is several code segments and one data segment (docs/ABI.md
 * section 1). The loader gives image segment n the selector
 * SEL_SEG_BASE + 8*n, and ld -S has written those selectors into the
 * code; the kernel's own descriptor table keeps them where they are and
 * puts everything else around them:
 *
 *	0x00	null
 *	0x08	the running process's code, DPL 3	(USEL_CODE)
 *	0x10	its data and stack, DPL 3		(USEL_DATA)
 *	0x18..	the image's segments, as the loader made them
 *	0x58	the TSS: only its ring-0 stack is used
 *	0x60	PHYS, a window the kernel aims at any physical address
 *	0x68	PHYS2, a second one, for copies between two of them
 *	0x70	UIDATA, the running process's code seen as data
 *	0x78..	its code segments 1 to 3, DPL 3 (USEL_CSEG)
 *	0x90	DISK, a window for the disk's interrupt alone
 *	0x98	VGA, the screen's memory (vga.c)
 */
#ifndef _I286_MACHINE_H_
#define _I286_MACHINE_H_

typedef unsigned char u8;
typedef unsigned int u16;
typedef char s8;
typedef int s16;

#define SEL_UCODE	0x08
#define SEL_UDATA	0x10
#define SEL_SEG_BASE	0x18
#define IMGSEG_MAX	8		/* image segments the table has room for */
#define SEL_TSS		0x58
#define SEL_PHYS	0x60
#define SEL_PHYS2	0x68
#define SEL_UIDATA	0x70
#define SEL_UCODE1	0x78		/* ld.c's USEL_CODE1, without RPL */
#define SEL_DISK	0x90		/* a window for the disk's interrupt */
#define SEL_VGA		0x98		/* the screen */
#define NGDT		20		/* descriptors, 0x00 to 0x98 */

#define USEL_CODE	(SEL_UCODE | 3)	/* the same, as ring 3 loads them */
#define USEL_DATA	(SEL_UDATA | 3)
/* code segment n of a process, as ring 3 loads it */
#define USEL_CSEG(n)	((n) ? (SEL_UCODE1 + 8 * ((n) - 1)) | 3 : USEL_CODE)

/* access bytes */
#define ACC_KCODE	0x9a		/* present, DPL 0, code, readable */
#define ACC_KDATA	0x92		/* present, DPL 0, data, writable */
#define ACC_TSS		0x81		/* present, DPL 0, available 286 TSS */
#define ACC_INTGATE	0x86		/* present, DPL 0, interrupt gate */
#define ACC_TRAPGATE	0x87		/* present, DPL 0, trap gate */
#define ACC_UTRAPGATE	0xe7		/* present, DPL 3, trap gate */

/*
 * The trap frame locore.asm's isr_common builds, as word indexes from its
 * lowest address; machine/reg.h names them for the rest of the kernel.
 * SP and SS are there only when the trap came from ring 3.
 */
#define FRAME_BP	0
#define FRAME_DI	1
#define FRAME_SI	2
#define FRAME_ES	3
#define FRAME_DS	4
#define FRAME_DX	5
#define FRAME_CX	6
#define FRAME_BX	7
#define FRAME_AX	8
#define FRAME_VECTOR	9
#define FRAME_ERROR	10
#define FRAME_IP	11
#define FRAME_CS	12
#define FRAME_FLAGS	13
#define FRAME_SP	14
#define FRAME_SS	15

/*
 * The u area, in the data segment at a fixed place (locore.asm): the user
 * structure, the cross-segment shadow state (_xcall_depth and its
 * frames), and the kernel stack, USIZE clicks in all. Each process's own
 * copy is the same USIZE clicks of core at p_addr; vm286.c copies it in
 * and out at a switch.
 */
#define U_XCALL		1024		/* offset of the shadow state */
#define U_XCALLSIZE	(2 + 8 * 64)	/* its size: depth, 64 frames */
#define U_KSTACK	1600		/* offset of the kernel stack */
#define KSTACK_MAGIC	0x5aa5		/* at its bottom: trap() checks it */

extern u16 kdata_lo;			/* the data segment's physical base */
extern u8 kdata_hi;
extern char kstack[], kstack_top[];
extern int xcall_depth;

#endif
