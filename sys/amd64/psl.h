/*
 * amd64 FLAGS (rflags), in the place of the PDP-11's processor status
 * word. There is no previous-mode/current-mode or IPL: ring is the CS
 * RPL, and interrupts are either on (IF) or off. The "ps" handed to
 * USERMODE(ps)/BASEPRI(ps) users (hardclock, trap) is rflags with
 * PSL_CURMOD set when the trap came from ring 3 (trap.c builds it),
 * exactly as ia16/psl.h does with the 286 FLAGS.
 */
#ifndef _AMD64_PSL_H_
#define _AMD64_PSL_H_

#define	PSL_C		0x000001	/* carry */
#define	PSL_PF		0x000004	/* parity */
#define	PSL_AF		0x000010	/* auxiliary carry */
#define	PSL_Z		0x000040	/* zero */
#define	PSL_N		0x000080	/* negative (sign) */
#define	PSL_T		0x000100	/* trace */
#define	PSL_I		0x000200	/* interrupts enabled */
#define	PSL_D		0x000400	/* string direction */
#define	PSL_V		0x000800	/* overflow */
#define	PSL_IOPL	0x003000	/* I/O privilege level */
#define	PSL_NT		0x004000	/* nested task */
#define	PSL_RF		0x010000	/* resume flag */
#define	PSL_VM		0x020000	/* virtual-8086 mode */
#define	PSL_CURMOD	0x80000000	/* port: the trap came from ring 3 */
#define	PSL_ALLCC	(PSL_C|PSL_PF|PSL_AF|PSL_Z|PSL_N|PSL_V)

#define	PSL_USERSET	(PSL_I)			/* always set in user mode */
#define	PSL_USERCLR	(PSL_IOPL|PSL_NT|PSL_CURMOD|PSL_VM)

#define	USERMODE(ps)	((ps) & PSL_CURMOD)
#define	BASEPRI(ps)	((ps) & PSL_I)

#endif
