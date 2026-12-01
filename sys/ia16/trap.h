/*
 * trap.h - the processor exceptions trap.c takes, by vector: the 286's
 * <machine/trap.h>.  Programs' Makefiles name it among their dependencies.
 */
#ifndef _I286_TRAP_H_
#define	_I286_TRAP_H_

#define	T_DIVIDE	0
#define	T_DEBUG		1
#define	T_NMI		2
#define	T_BREAKPOINT	3
#define	T_OVERFLOW	4
#define	T_BOUND		5
#define	T_INVALOP	6
#define	T_NOCOPROC	7
#define	T_DOUBLEFAULT	8
#define	T_COPROCOVER	9
#define	T_INVALTSS	10
#define	T_SEGNOTPRES	11
#define	T_STACKFAULT	12
#define	T_PROTECTION	13
#define	T_COPROC	16

#endif
