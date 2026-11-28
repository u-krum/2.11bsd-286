/*
 * 80286 FLAGS, in the place of the PDP-11's processor status word.
 *
 * The PDP-11's PSW carries the current and previous mode and the interrupt
 * priority; a 286's FLAGS carries neither. Which ring a trap came from is
 * the RPL of the saved CS, and interrupts are either on (IF) or off. So the
 * "ps" the port hands to code that asks USERMODE(ps) or BASEPRI(ps) -
 * hardclock(), trap() - is FLAGS with PSL_CURMOD set when the trap came
 * from ring 3 (pm286.c builds it). Bit 15 is always 0 in a 286's FLAGS.
 */
#ifndef _I286_PSL_H_
#define _I286_PSL_H_

#define	PSL_C		0x0001		/* carry */
#define	PSL_PF		0x0004		/* parity */
#define	PSL_AF		0x0010		/* auxiliary carry */
#define	PSL_Z		0x0040		/* zero */
#define	PSL_N		0x0080		/* negative (sign) */
#define	PSL_T		0x0100		/* trace */
#define	PSL_I		0x0200		/* interrupts enabled */
#define	PSL_D		0x0400		/* string direction */
#define	PSL_V		0x0800		/* overflow */
#define	PSL_IOPL	0x3000		/* I/O privilege level */
#define	PSL_NT		0x4000		/* nested task */
#define	PSL_CURMOD	0x8000		/* port: the trap came from ring 3 */
#define	PSL_ALLCC	(PSL_C|PSL_PF|PSL_AF|PSL_Z|PSL_N|PSL_V)

#define	PSL_USERSET	(PSL_I)			/* always set in user mode */
#define	PSL_USERCLR	(PSL_IOPL|PSL_NT|PSL_CURMOD)	/* never set there */

#define	USERMODE(ps)	((ps) & PSL_CURMOD)
#define	BASEPRI(ps)	((ps) & PSL_I)

#endif
