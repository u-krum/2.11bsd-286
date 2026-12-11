/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)kern_mman.c	1.3 (2.11BSD) 2000/2/20
 */

#include "param.h"
#include "../machine/seg.h"
#if defined(__amd64__)
#include <machine/reg.h>
#else
#include "../machine/reg.h"
#endif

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
 * registers, are the 286's descriptors in sys/ia16/vm286.c; there are no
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
#if defined(__amd64__)
	/*
	 * amd64: the argument is the absolute new break address (libc's
	 * brk passes it so); the data segment starts above the loaded
	 * image (u.u_tsize clicks at UTEXT). No estabur: vm64 tables are
	 * already established, expand() just maps more data pages.
	 */
	{
		unsigned long base = UTEXT + ((unsigned long)u.u_tsize << PGSHIFT);
		unsigned long addr = (unsigned long)u.u_ap[0];
		unsigned long sp64 = u.u_ar0[R6];	/* sp (u_int) truncates */
		int nn;
		if (addr < base)
			addr = base;
		if (sp64 != 0 && addr + SBRKGAP > sp64) {
			u.u_error = ENOMEM;
			return;
		}
		nn = (int)btoc(addr - base);
		if (nn < (int)u.u_dsize)
			nn = u.u_dsize;	/* fault-grown data (vm64_grow_data) */
		if (expand(nn, S_DATA)) {
			u.u_error = ENOMEM;
			return;
		}
		u.u_dsize = nn;
		return;
	}
#endif
	if (sp != 0 && (long)ctob((long)n) + SBRKGAP > (long)sp) {
		u.u_error = ENOMEM;
		return;
	}
	if (estabur(u.u_tsize, n, u.u_ssize, 1, RO))
		return;
	expand(n, S_DATA);
	/*
	 * 286 port: the core above the break is not cleared as it is
	 * given. It was cleared at exec, and has been the process's own
	 * since: the whole 64K data segment is there from the start, and a
	 * program can write above its break without a fault. The Bourne
	 * shell does, as a matter of course: it grows its stack past the
	 * break and counted on the PDP-11's fault to make it call sbrk
	 * (bin/sh/fault.c), so by the time it does, what it is asking for
	 * already holds its data. For the same reason fork() copies all
	 * of the segment (vm286.c, dscopy()).
	 */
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

#if defined(__amd64__)
	return (0);	/* amd64: trap64 calls vm64_grow_stack() directly */
#endif
	if (sp >= -ctob(u.u_ssize))
		return (0);
	si = (-sp + ctob(1) - 1) / ctob(1) + SINCR - u.u_ssize;
	if (u.u_dsize + u.u_ssize + si > DSEG_CLICKS)
		return (0);
	expand(u.u_ssize + si, S_STACK);
	u.u_ssize += si;
	return (1);
}
