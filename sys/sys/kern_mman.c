/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)kern_mman.c	1.3 (2.11BSD) 2000/2/20
 */

#include "param.h"
#include "../machine/seg.h"
#include "../machine/reg.h"

#include "user.h"
#include "proc.h"
#include "vm.h"
#include "text.h"
#include "systm.h"

/*
 * 286 port: the data segment is the bottom of the process's 64K segment
 * and the stack its top (machine/machparam.h), so the break may go up to
 * a little below the stack pointer and nothing moves. The text is never in
 * the data's addresses: a 0411 text is a segment of its own, and a 0407
 * one counts as data. estabur() and sureg(), the PDP-11's prototype page
 * registers, are the 286's descriptors in sys/i286/vm286.c; there are no
 * overlays, so no choverlay().
 */
#define	SBRKGAP	256		/* bytes kept between the break and sp */

sbrk()
{
	struct a {
		char	*nsiz;
	};
	register int n, d;
	u_int sp;

	/* set n to new data size */
	n = btoc((u_int)((struct a *)u.u_ap)->nsiz);
	if (n < 0)
		n = 0;
	sp = u.u_ar0[R6];
	if (sp != 0 && (long)ctob((long)n) + SBRKGAP > (long)sp) {
		u.u_error = ENOMEM;
		return;
	}
	if (estabur(u.u_tsize, n, u.u_ssize, 1, RO))
		return;
	expand(n, S_DATA);
	/* set d to (new - old) */
	d = n - u.u_dsize;
	if (d > 0)
		clear(u.u_procp->p_daddr + u.u_dsize, d);
	u.u_dsize = n;
}

/*
 * grow the stack to include the SP
 * true return if successful.
 *
 * 286 port: the stack's part of the segment is always there; this only
 * keeps u_ssize, which a core dump writes, up with where sp has been.
 */
grow(sp)
	register unsigned sp;
{
	register int si;

	if (sp >= -ctob(u.u_ssize))
		return (0);
	si = (-sp + ctob(1) - 1) / ctob(1) + SINCR - u.u_ssize;
	if (u.u_dsize + u.u_ssize + si > DSEG_CLICKS)
		return (0);
	expand(u.u_ssize + si, S_STACK);
	u.u_ssize += si;
	return (1);
}
