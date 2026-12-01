/*
 * Where a trap left the user's registers, as indexes from u.u_ar0, which
 * points at the frame start286.asm's isr_common saved (machine.h's FRAME_*):
 *
 *	bp di si es ds dx cx bx ax  vector error  ip cs flags  sp ss
 *
 * The last two are there only for a trap from ring 3, which is the only
 * kind whose registers anyone asks for. The PDP-11 names are kept for the
 * code that uses them - R0 and R1 carry a system call's results, R5 is the
 * frame pointer, R6 the stack pointer, R7 the PC - and the 286's own are
 * added.
 */
#ifndef _I286_REG_H_
#define _I286_REG_H_

#define	RBP	0
#define	RDI	1
#define	RSI	2
#define	RES	3
#define	RDS	4
#define	RDX	5
#define	RCX	6
#define	RBX	7
#define	RAX	8
#define	RIP	11
#define	RCS	12
#define	RFL	13
#define	RSP	14
#define	RSS	15

#define	R0	RAX		/* result, and the system call number */
#define	R1	RDX		/* second result */
#define	R2	RBX
#define	R3	RCX
#define	R4	RSI
#define	R5	RBP		/* frame pointer */
#define	R6	RSP		/* stack pointer */
#define	R7	RIP		/* program counter */
#define	PC	RIP
#define	RPS	RFL

#endif
