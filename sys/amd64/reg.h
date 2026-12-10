/*
 * Where a trap left the registers, as indexes from u.u_ar0, which
 * points at the frame locore.S's stubs built (low address first):
 *
 *	r15 r14 r13 r12 r11 r10 r9 r8 rbp rdi rsi rdx rcx rbx rax
 *	vector error rip cs rflags rsp ss
 *
 * The last two (rsp, ss) are present only for a trap from ring 3,
 * which is the only kind whose registers anyone asks for. The PDP-11
 * names are kept for the shared code that uses them - R0 carries a
 * system call's number and result, R6 the stack pointer, R7 the PC -
 * and the amd64 names are added. Syscall arguments arrive in
 * rdi rsi rdx r10 r8 r9 (docs/AMD64.md), read back through these.
 */
#ifndef _AMD64_REG_H_
#define _AMD64_REG_H_

#define	RR15	0
#define	RR14	1
#define	RR13	2
#define	RR12	3
#define	RR11	4
#define	RR10	5
#define	RR9	6
#define	RR8	7
#define	RBP	8
#define	RDI	9
#define	RSI	10
#define	RDX	11
#define	RCX	12
#define	RBX	13
#define	RAX	14
#define	RVEC	15
#define	RERR	16
#define	RIP	17
#define	RCS	18
#define	RFL	19
#define	RSP	20
#define	RSS	21

#define	R0	RAX		/* syscall number, and result */
#define	R1	RDX		/* second result */
#define	R2	RBX
#define	R3	RCX		/* 4th syscall argument arrives here in SysV
				 * calls; the syscall ABI puts arg4 in r10 */
#define	R4	RSI
#define	R5	RBP		/* frame pointer */
#define	R6	RSP		/* stack pointer */
#define	R7	RIP		/* program counter */
#define	PC	RIP
#define	RPS	RFL

struct reg {
	unsigned long r15, r14, r13, r12, r11, r10, r9, r8;
	unsigned long rbp, rdi, rsi, rdx, rcx, rbx, rax;
	unsigned long r_vec, r_err, r_rip, r_cs, r_rflags, r_rsp, r_ss;
};

#endif
