/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)vm_swap.c	1.3 (2.11BSD GTE) 3/10/93
 */

#include "param.h"
#include "../machine/seg.h"

#include "user.h"
#include "proc.h"
#include "text.h"
#include "map.h"
#include "buf.h"
#include "systm.h"
#include "vm.h"
#include "kernel.h"

#ifdef I8086
/*
 * 8086 port: 640K holds only a few of the 64K data segments every process
 * has (machine/machparam.h's DSEG_CLICKS), so when core runs out another
 * process is swapped out to make room, as on the PDP-11.  What goes out is
 * the whole data segment, not p_dsize and p_ssize of it: real mode has no
 * faults to grow the stack by, so its true size is not known; and the u
 * area.  The data segment may come back anywhere: everything in it is an
 * offset, and sureg() and userframe() (trap.c) give the process the new
 * paragraph.
 *
 * A text cannot move: a code segment's paragraph is kept in the data
 * segment, by setjmp() (libc) and by the cross-segment frames of a program
 * of several (ld).  So when the last of its users in core goes out, it goes
 * out too (vm_text.c's xout()), and comes back to the same core with the
 * first to come in (xin()), swapping out what has been put there meanwhile
 * (xevict()).  x_ccount counts its users in core, as on the PDP-11.
 */
swapin(p)
	register struct proc *p;
{
	memaddr d, ua;

	/* the text first: it must have its own core back */
	if (p->p_textp && !xswapin(p->p_textp))
		return (0);	/* sched() will make room */
	if ((d = malloctop(coremap, DSEG_CLICKS)) == NULL ||
	    (ua = malloctop(coremap, USIZE)) == NULL) {
		if (d)
			mfree(coremap, DSEG_CLICKS, d);
		if (p->p_textp)
			xswapout(p->p_textp);
		return (0);
	}
	p->p_flag |= SLOCK;
	swap(p->p_daddr, d, DSEG_CLICKS, B_READ);
	mfree(swapmap, ctod(DSEG_CLICKS), p->p_daddr);
	swap(p->p_addr, ua, USIZE, B_READ);
	mfree(swapmap, ctod(USIZE), p->p_addr);
	p->p_daddr = d;
	p->p_saddr = d + DSEG_CLICKS - p->p_ssize;
	p->p_addr = ua;
	p->p_flag &= ~SLOCK;
	p->p_flag |= SLOAD;
	if (p->p_stat == SRUN)
		setrq(p);
	p->p_time = 0;
#ifdef UCB_METER
	cnt.v_swpin++;
#endif
	return (1);
}

/*
 * The arguments other than p are the PDP-11's, and unused.  The process
 * swapping p out (another, which may be any that wanted core: coretake())
 * is locked in meanwhile: swapped out half way, with p half swapped out
 * and its text locked (xout()), it could not come back for want of the
 * core that finishing would free.
 */
swapout(p, freecore, odata, ostack)
	register struct proc *p;
	int freecore;
	u_int odata, ostack;
{
	memaddr d, ua;
	int locked;

	if ((d = malloc(swapmap, ctod(DSEG_CLICKS))) == NULL ||
	    (ua = malloc(swapmap, ctod(USIZE))) == NULL)
		panic("out of swap space");
	locked = u.u_procp->p_flag & SLOCK;
	u.u_procp->p_flag |= SLOCK;
	p->p_flag |= SLOCK;
	swap(d, p->p_daddr, DSEG_CLICKS, B_WRITE);
	swap(ua, p->p_addr, USIZE, B_WRITE);
	if (freecore == X_FREECORE) {
		mfree(coremap, DSEG_CLICKS, p->p_daddr);
		mfree(coremap, USIZE, p->p_addr);
	}
	p->p_daddr = d;
	p->p_saddr = 0;
	p->p_addr = ua;
	p->p_flag &= ~(SLOAD|SLOCK);
	p->p_time = 0;
	if (p->p_textp)
		xswapout(p->p_textp);
	if (!locked)
		u.u_procp->p_flag &= ~SLOCK;
#ifdef UCB_METER
	cnt.v_swpout++;
#endif
	if (runout) {
		runout = 0;
		wakeup((caddr_t)&runout);
	}
}

/*
 * Whether process p may be swapped out now: loaded, a data segment of
 * its own, not the running process nor one being swapped or locked in,
 * nor in a vfork, and its text not being loaded.
 */
swappable(p)
	register struct proc *p;
{
	if (p == u.u_procp || p->p_stat == SZOMB || p->p_stat == SIDL ||
	    p->p_daddr == 0 ||
	    (p->p_flag & (SSYS|SLOCK|SULOCK|SLOAD|SVFORK|SVFPRNT)) != SLOAD)
		return (0);
	if (p->p_textp && p->p_textp->x_flag & XLOCK)
		return (0);
	return (1);
}

/*
 * Swap out what is in the n clicks of core at a, for a text coming back to
 * them (vm_text.c's xin()): the data segments and u areas there.  The
 * running process's u area moves instead (it is only its home while it
 * runs).  0 if something there cannot go: a process locked in, or one just
 * swapped in (so that two cannot keep swapping each other out), and what
 * is not a process's (an exec's arguments) is found by the caller.
 */
xevict(a, n)
	memaddr a;
	size_t n;
{
	register struct proc *p;
	memaddr e, ua;
	int s;

	e = a + n;
	for (p = allproc; p; p = p->p_nxt) {
		if ((p->p_flag & SLOAD) == 0 || p->p_stat == SZOMB)
			continue;
		if (p == u.u_procp && p->p_daddr == 0 &&
		    p->p_addr < e && a < p->p_addr + USIZE) {
			if ((ua = malloctop(coremap, USIZE)) == NULL)
				return (0);
			if (ua < e && a < ua + USIZE) {
				mfree(coremap, USIZE, ua);
				return (0);
			}
			mfree(coremap, USIZE, p->p_addr);
			p->p_addr = ua;
			continue;
		}
		if (!(p->p_daddr && p->p_daddr < e &&
		    a < p->p_daddr + DSEG_CLICKS) &&
		    !(p->p_addr < e && a < p->p_addr + USIZE))
			continue;
		if (!swappable(p) || p->p_stat == SRUN && p->p_time < 1)
			return (0);
		s = splhigh();
		p->p_flag &= ~SLOAD;
		if (p->p_stat == SRUN)
			remrq(p);
		splx(s);
		swapout(p, X_FREECORE, X_OLDSIZE, X_OLDSIZE);
	}
	return (1);
}

/*
 * Free core by swapping out one process other than the running one: one
 * asleep interruptibly or stopped, the longest so first; failing that,
 * one waiting to run or in a short sleep (a disk's: nothing is moving to
 * or from its data segment then, physio() and xalloc() lock the process
 * in for that), the one that has been in core longest.  0 if there is
 * none to swap.
 */
swapsome()
{
	register struct proc *rp, *p;
	int best, pri, s;

	p = NULL;
	best = -1;
	for (rp = allproc; rp != NULL; rp = rp->p_nxt) {
		if (!swappable(rp))
			continue;
		if (rp->p_stat == SSLEEP && (rp->p_flag & P_SINTR) ||
		    rp->p_stat == SSTOP)
			pri = 1000 + (rp->p_slptime > 1000 ? 1000 :
			    rp->p_slptime);
		else if (rp->p_stat == SRUN || rp->p_stat == SSLEEP)
			pri = rp->p_time;
		else
			continue;
		if (pri > best) {
			best = pri;
			p = rp;
		}
	}
	if (p == NULL)
		return (0);
	s = splhigh();
	p->p_flag &= ~SLOAD;
	if (p->p_stat == SRUN)
		remrq(p);
	splx(s);
	swapout(p, X_FREECORE, X_OLDSIZE, X_OLDSIZE);
	return (1);
}

/*
 * n clicks of core, swapping other processes out for it if need be, and
 * at the last forgetting the unused texts kept in core (vm_text.c); 0 if
 * there is none to be had now.  A text's core comes from the bottom of
 * core in whole 4K units (subr_rmap.c's mallocal()), anything else's from
 * the top by the click (malloctop()).
 */
static memaddr
coretake(n, text)
	size_t n;
	int text;
{
	memaddr a;
	int flushed;

	flushed = 0;
	for (;;) {
		a = text ? mallocal(coremap, n) : malloctop(coremap, n);
		if (a != NULL)
			return (a);
		if (swapsome())
			continue;
		if (flushed++)
			return (0);
		xuncore((size_t)0xffff);	/* all of them */
	}
}

memaddr
coretry(n)
	size_t n;
{
	return (coretake(n, 0));
}

/*
 * coretake(), but when none can go now (the others are being swapped, or
 * locked in for I/O), wait a second for that to change, for a while;
 * then 0.
 */
static memaddr
corewait(n, text)
	size_t n;
	int text;
{
	memaddr a;
	int tries;

	for (tries = 0; (a = coretake(n, text)) == NULL; tries++) {
		if (tries >= 10)
			return (0);
		sleep((caddr_t)&lbolt, PSWP);
	}
	return (a);
}

memaddr
coreget(n)
	size_t n;
{
	return (corewait(n, 0));
}

/* a text's core: vm_text.c, which frees it with mfree() of coreround(n) */
memaddr
xcoreget(n)
	size_t n;
{
	return (corewait(n, 1));
}
#else
memaddr
coreget(n)
	size_t n;
{
	return (malloc(coremap, n));
}

/*
 * Swap a process in.
 * Allocate data and possible text separately.  It would be better
 * to do largest first.  Text, data, stack and u. are allocated in
 * that order, as that is likely to be in order of size.
 */
swapin(p)
	register struct proc *p;
{
	register struct text *xp;
	register memaddr x = NULL;
	memaddr a[3];

	/* Malloc the text segment first, as it tends to be largest. */
	xp = p->p_textp;
	if (xp) {
		xlock(xp);
		if (!xp->x_caddr && !xp->x_ccount) {
			x = malloc(coremap, xp->x_size);
			if (!x) {
				xunlock(xp);
				return(0);
			}
		}
	}
	if (malloc3(coremap, p->p_dsize, p->p_ssize, USIZE, a) == NULL) {
		if (x)
			mfree(coremap, xp->x_size, x);
		if (xp)
			xunlock(xp);
		return(0);
	}
	if (xp) {
		if (x) {
			xp->x_caddr = x;
			if ((xp->x_flag & XLOAD) == 0)
				swap(xp->x_daddr, x, xp->x_size, B_READ);
		}
		xp->x_ccount++;
		xunlock(xp);
	}
	if (p->p_dsize) {
		swap(p->p_daddr, a[0], p->p_dsize, B_READ);
		mfree(swapmap, ctod(p->p_dsize), p->p_daddr);
	}
	if (p->p_ssize) {
		swap(p->p_saddr, a[1], p->p_ssize, B_READ);
		mfree(swapmap, ctod(p->p_ssize), p->p_saddr);
	}
	swap(p->p_addr, a[2], USIZE, B_READ);
	mfree(swapmap, ctod(USIZE), p->p_addr);
	p->p_daddr = a[0];
	p->p_saddr = a[1];
	p->p_addr = a[2];
	if (p->p_stat == SRUN)
		setrq(p);
	p->p_flag |= SLOAD;
	p->p_time = 0;
#ifdef UCB_METER
	cnt.v_swpin++;
#endif
	return(1);
}

/*
 * Swap out process p.
 * odata and ostack are the old data size and the stack size
 * of the process, and are supplied during core expansion swaps.
 * The freecore flag causes its core to be freed -- it may be
 * off when called to create an image for a child process
 * in newproc.
 *
 * panic: out of swap space
 */
swapout(p, freecore, odata, ostack)
	register struct proc *p;
	int freecore;
	register u_int odata, ostack;
{
	memaddr a[3];

	if (odata == (u_int)X_OLDSIZE)
		odata = p->p_dsize;
	if (ostack == (u_int)X_OLDSIZE)
		ostack = p->p_ssize;
	if (malloc3(swapmap, ctod(p->p_dsize), ctod(p->p_ssize),
	    ctod(USIZE), a) == NULL)
		panic("out of swap space");
	p->p_flag |= SLOCK;
	if (p->p_textp)
		xccdec(p->p_textp);
	if (odata) {
		swap(a[0], p->p_daddr, odata, B_WRITE);
		if (freecore == X_FREECORE)
			mfree(coremap, odata, p->p_daddr);
	}
	if (ostack) {
		swap(a[1], p->p_saddr, ostack, B_WRITE);
		if (freecore == X_FREECORE)
			mfree(coremap, ostack, p->p_saddr);
	}
	/* A 286 u area is copied by uswitch(); never point segment 6 at it. */
	if (p == u.u_procp)
		u.u_ru.ru_nswap++;
	swap(a[2], p->p_addr, USIZE, B_WRITE);
	if (freecore == X_FREECORE)
		mfree(coremap, USIZE, p->p_addr);
	p->p_daddr = a[0];
	p->p_saddr = a[1];
	p->p_addr = a[2];
	p->p_flag &= ~(SLOAD|SLOCK);
	p->p_time = 0;

#ifdef UCB_METER
	cnt.v_swpout++;
#endif

	if (runout) {
		runout = 0;
		wakeup((caddr_t)&runout);
	}
}
#endif /* I8086 */
