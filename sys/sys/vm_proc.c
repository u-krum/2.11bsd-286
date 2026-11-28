/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)vm_proc.c	1.2 (2.11BSD GTE) 12/24/92
 */

#include "param.h"
#include "user.h"
#include "proc.h"
#include "text.h"
#include "map.h"
#include "kernel.h"

/*
 * Change the size of the data+stack regions of the process.
 * If the size is shrinking, it's easy -- just release the extra core.
 * If it's growing, and there is core, just allocate it and copy the
 * image, taking care to reset registers to account for the fact that
 * the system's stack has moved.  If there is no core, arrange for the
 * process to be swapped out after adjusting the size requirement -- when
 * it comes in, enough core will be allocated.  After the expansion, the
 * caller will take care of copying the user's stack towards or away from
 * the data area.  The data and stack segments are separated from each
 * other.  The second argument to expand specifies which to change.  The
 * stack segment will not have to be copied again after expansion.
 */
expand(newsize,segment)
	int newsize, segment;
{
	register struct proc *p;

	/*
	 * 286 port: a process's data and stack are the bottom and the top
	 * of one 64K segment of core (machine/machparam.h), given to it the
	 * first time it needs one and kept until it exits. So growing or
	 * shrinking either never moves anything: it is a size, and where the
	 * stack's part starts. The caller has checked the sizes (estabur())
	 * and clears what is new.
	 */
	p = u.u_procp;
	if (p->p_daddr == 0 && dsalloc_proc(p))
		return;
	if (segment == S_DATA)
		p->p_dsize = newsize;
	else {
		p->p_ssize = newsize;
		p->p_saddr = p->p_daddr + DSEG_CLICKS - newsize;
	}
	sureg();
}
