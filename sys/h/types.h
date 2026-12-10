/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.
 * The Berkeley software License Agreement specifies the terms and conditions
 * for redistribution.
 *
 *	@(#)types.h	1.4.1 (2.11BSD) 2000/2/28
 */

#ifndef _TYPES_
#define	_TYPES_

/*
 * Basic system types and major/minor device constructing/busting macros.
 */

/* major part of a device */
#define	major(x)	((int)(((int)(x)>>8)&0377))

/* minor part of a device */
#define	minor(x)	((int)((x)&0377))

/* make a device number */
#define	makedev(x,y)	((dev_t)(((x)<<8) | (y)))

typedef	unsigned char	u_char;
typedef	unsigned short	u_short;
typedef	unsigned int	u_int;
typedef unsigned long	u_long;		/* see this! unsigned longs at last! */
typedef	unsigned short	ushort;		/* sys III compat */

/*
 * long is 32 bits: two 16-bit words, low word at the lower address (the
 * PDP-11 stores the high word first), 2-byte aligned, returned in dx:ax.
 * u32 and s32 name that width explicitly for machine-dependent code.
 * On amd64 (LP64) long is 64 bits, so u32/s32 are unsigned int/int:
 * they name the fixed on-disk 32-bit width there (docs/AMD64.md).
 */
#if defined(__amd64__)
typedef	unsigned int	u32;
typedef	int		s32;
#else
typedef	unsigned long	u32;
typedef	long		s32;
#endif

#ifdef pdp11
typedef	struct	_physadr { short r[1]; } *physadr;
typedef	struct	label_t	{
	int	val[8];			/* regs 2-7, __ovno and super SP */
} label_t;
#endif
/*
 * 286: setjmp-style kernel code saves the three callee-saved registers,
 * stack pointer and return address; CS, the active cross-call depth and
 * the shadow frame below it are needed because a resume may land in
 * another code segment, through a stub (sys/ia16/locore.asm).
 * amd64: the SysV callee-saved set (docs/AMD64.md), 64-bit slots.
 */
#if defined(__amd64__)
typedef	struct	label_t	{
	unsigned long	val[8];	/* rbx, rbp, r12, r13, r14, r15, rsp, rip */
} label_t;
#else
typedef	struct	label_t	{
	int	val[11];	/* bp, sp, ip, si, di, cs, depth, frame[4] */
} label_t;
#endif
typedef	struct	_quad { long val[2]; } quad;
/* daddr_t is the on-disk block-number width: iget/iput copy whole
 * address arrays between dinode (s32) and inode, and indirect blocks
 * hold s32 entries, so the in-memory type must match (amd64 found
 * this the hard way: long packed two block numbers per slot). */
#if defined(__amd64__)
typedef	s32	daddr_t;
#else
typedef	long	daddr_t;
#endif
typedef	char *	caddr_t;
typedef	u_short	ino_t;
typedef	long	swblk_t;
#if defined(__amd64__)
typedef	unsigned long	size_t;
typedef	long		ssize_t;
#else
typedef	u_int	size_t;
typedef	int	ssize_t;
#endif
typedef	long	time_t;
#if defined(__amd64__)
typedef	int	dev_t;	/* major<<8 | minor needs more than a short */
#else
typedef	short	dev_t;
#endif
typedef	long	off_t;
typedef	u_short	uid_t;
typedef	u_short	gid_t;
typedef	int	pid_t;
typedef	u_short	mode_t;

#define	NBBY	8		/* number of bits in a byte */

#ifndef howmany
#define	howmany(x, y)	(((x)+((y)-1))/(y))
#endif

#include <sys/select.h>

typedef char	bool_t;		/* boolean */
#if defined(__amd64__)
typedef unsigned long	memaddr;	/* page frame number (click) */
#else
typedef u_int	memaddr;	/* core or swap address */
#endif

#endif
