/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)clist.h	1.1 (2.10BSD Berkeley) 12/1/86
 */

/*
 * Raw structures for the character list routines.
 */
struct cblock {
	struct cblock *c_next;
	char	c_info[CBSIZE];
};
#if defined(KERNEL) && !defined(SUPERVISOR)
/*
 * 286: the clists are in the shared data segment. The PDP-11's UCB_CLIST
 * moved them out and mapped them through kernel segment 5.
 */
extern struct cblock cfree[];
int	nclist;
struct	cblock *cfreelist;
int	cfreecount;
#endif
