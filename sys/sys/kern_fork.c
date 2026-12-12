/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)kern_fork.c	1.6 (2.11BSD) 1999/8/11
 */

#include "param.h"
#include "../machine/reg.h"
#include "../machine/seg.h"

#include "systm.h"
#include "map.h"
#include "user.h"
#include "proc.h"
#include "inode.h"
#include "acct.h"
#include "file.h"
#include "vm.h"
#include "buf.h"
#include "text.h"
#include "kernel.h"
#ifdef QUOTA
#include "quota.h"
#endif

/* 286 port: systm.h's, defined here (BUG-35). */
int	mpid;			/* generic for unique process id's */
static	int forkpid;		/* newproc()'s child, for fork1() */

/*
 * fork --
 *	fork system call
 */
fork()
{
	fork1(0);
}

/*
 * vfork --
 *	vfork system call, fast version of fork
 */
vfork()
{
	/*
	 * 286 port: vfork lends the child the parent's core, which the PDP-11
	 * did by handing over its page registers; a 286 process's core is a
	 * segment it keeps (vm286.c), so vfork is fork.
	 */
	fork1(0);
}

fork1(isvfork)
{
	register int a;
	register struct proc *p1, *p2;

	a = 0;
	if (u.u_uid != 0) {
		for (p1 = allproc; p1; p1 = p1->p_nxt)
			if (p1->p_uid == u.u_uid)
				a++;
		for (p1 = zombproc; p1; p1 = p1->p_nxt)
			if (p1->p_uid == u.u_uid)
				a++;
	}
	/*
	 * Disallow if
	 *  No processes at all;
	 *  not su and too many procs owned; or
	 *  not su and would take last slot.
	 */
	p2 = freeproc;
	if (p2==NULL)
		tablefull("proc");
	if (p2==NULL || (u.u_uid!=0 && (p2->p_nxt == NULL || a>MAXUPRC))) {
		u.u_error = EAGAIN;
		goto out;
	}
	p1 = u.u_procp;
	if ((a = newproc(isvfork)) < 0) {	/* 286 port: no core */
		u.u_error = ENOMEM;
		goto out;
	}
	if (a) {
		u.u_r.r_val1 = p1->p_pid;
#ifndef pdp11
		u.u_r.r_val2 = 1;  /* child */
#endif
		u.u_start = time.tv_sec;
		/* set forked but preserve suid/gid state */
		u.u_acflag = AFORK | (u.u_acflag & ASUGID); 
		bzero(&u.u_ru, sizeof(u.u_ru));
		bzero(&u.u_cru, sizeof(u.u_cru));
		return;
	}
	/*
	 * 286 port: the child newproc() made, which need not be p2: getting
	 * its core may sleep on the 8086 (vm_swap.c), and another fork
	 * take p2 meanwhile.
	 */
	u.u_r.r_val1 = forkpid;

out:
#ifdef pdp11			/* see libc/pdp/sys/fork.s */
	u.u_ar0[R7] += NBPW;
#else
	u.u_r.r_val2 = 0;
#endif
}

/*
 * newproc --
 *	Create a new process -- the internal version of system call fork.
 *	It returns 1 in the new process, 0 in the old.
 */
newproc(isvfork)
	int isvfork;
{
	register struct proc *rpp, *rip;
	register int n;
	static int pidchecked = 0;
	struct file *fp;
	int a1, s;
	memaddr a[3];

	/*
	 * 286 port: the core first - the child's u area and, if the parent
	 * has one, its data segment (machine/machparam.h) - so that when there
	 * is none nothing else has been done; fork fails with ENOMEM, where
	 * the PDP-11 swapped the parent out to make the child.
	 *
	 * The 8086 swaps other processes out for it first (vm_swap.c's
	 * coretry()); failing that, when there is core enough but in pieces
	 * smaller than the 64K data segment, it does as the PDP-11 did and
	 * makes the child on swap, a copy of the parent's data segment and
	 * u area for sched() to bring in.  Only the u area, to build the
	 * child's in, must be had in core.
	 */
	if ((a[2] = coreget(USIZE)) == NULL)
		return (-1);
	a[0] = 0;
#ifdef I8086
	a1 = 0;
	a[1] = 0;
	if (u.u_procp->p_daddr &&
	    (a[0] = coretry(DSEG_CLICKS)) == NULL &&
	    ((a[1] = malloc(swapmap, ctod(DSEG_CLICKS))) == NULL ||
	    (a1 = malloc(swapmap, ctod(USIZE))) == NULL)) {
		if (a[1])
			mfree(swapmap, ctod(DSEG_CLICKS), a[1]);
		mfree(coremap, USIZE, a[2]);
		return (-1);
	}
#else
	if (u.u_procp->p_daddr &&
	    (a[0] = coreget(DSEG_CLICKS)) == NULL) {
		mfree(coremap, USIZE, a[2]);
		return (-1);
	}
#endif

	/*
	 * First, just locate a slot for a process
	 * and copy the useful info from this process into it.
	 * The panic "cannot happen" because fork has already
	 * checked for the existence of a slot.
	 *
	 * 286 port: unless getting the core above slept (the 8086's
	 * coreget()) and other forks took the last ones meanwhile.
	 */
	if (freeproc == NULL) {
		if (a[0])
			mfree(coremap, DSEG_CLICKS, a[0]);
#ifdef I8086
		if (a1) {
			mfree(swapmap, ctod(DSEG_CLICKS), a[1]);
			mfree(swapmap, ctod(USIZE), a1);
		}
#endif
		mfree(coremap, USIZE, a[2]);
		return (-1);
	}
	mpid++;
retry:
	if (mpid >= 30000) {
		mpid = 100;
		pidchecked = 0;
	}
	if (mpid >= pidchecked) {
		int doingzomb = 0;

		pidchecked = 30000;
		/*
		 * Scan the proc table to check whether this pid
		 * is in use.  Remember the lowest pid that's greater
		 * than mpid, so we can avoid checking for a while.
		 */
		rpp = allproc;
again:
		for (; rpp != NULL; rpp = rpp->p_nxt) {
			if (rpp->p_pid == mpid || rpp->p_pgrp == mpid) {
				mpid++;
				if (mpid >= pidchecked)
					goto retry;
			}
			if (rpp->p_pid > mpid && pidchecked > rpp->p_pid)
				pidchecked = rpp->p_pid;
			if (rpp->p_pgrp > mpid && pidchecked > rpp->p_pgrp)
				pidchecked = rpp->p_pgrp;
		}
		if (!doingzomb) {
			doingzomb = 1;
			rpp = zombproc;
			goto again;
		}
	}
	if ((rpp = freeproc) == NULL)
		panic("no procs");

	freeproc = rpp->p_nxt;			/* off freeproc */

	/*
	 * Make a proc table entry for the new process.
	 */
	rip = u.u_procp;
#ifdef QUOTA
	QUOTAMAP();
	u.u_quota->q_cnt++;
	QUOTAUNMAP();
#endif
	rpp->p_stat = SIDL;
	rpp->p_realtimer.it_value = 0;
	rpp->p_flag = SLOAD;
	rpp->p_uid = rip->p_uid;
	rpp->p_pgrp = rip->p_pgrp;
	rpp->p_nice = rip->p_nice;
	rpp->p_textp = rip->p_textp;
	rpp->p_pid = mpid;
	rpp->p_ppid = rip->p_pid;
	rpp->p_pptr = rip;
	rpp->p_time = 0;
	rpp->p_cpu = 0;
	rpp->p_sigmask = rip->p_sigmask;
	rpp->p_sigcatch = rip->p_sigcatch;
	rpp->p_sigignore = rip->p_sigignore;
	/* take along any pending signals like stops? */
#ifdef UCB_METER
	if (isvfork) {
		forkstat.cntvfork++;
		forkstat.sizvfork += rip->p_dsize + rip->p_ssize;
	} else {
		forkstat.cntfork++;
		forkstat.sizfork += rip->p_dsize + rip->p_ssize;
	}
#endif
	rpp->p_wchan = 0;
	rpp->p_slptime = 0;
	{
	struct proc **hash = &pidhash[PIDHASH(rpp->p_pid)];

	rpp->p_hash = *hash;
	*hash = rpp;
	}
	/*
	 * some shuffling here -- in most UNIX kernels, the allproc assign
	 * is done after grabbing the struct off of the freeproc list.  We
	 * wait so that if the clock interrupts us and vmtotal walks allproc
	 * the text pointer isn't garbage.
	 */
	rpp->p_nxt = allproc;			/* onto allproc */
	rpp->p_nxt->p_prev = &rpp->p_nxt;	/*   (allproc is never NULL) */
	rpp->p_prev = &allproc;
	allproc = rpp;

	/*
	 * Increase reference counts on shared objects.
	 */
	for (n = 0; n <= u.u_lastfile; n++) {
		fp = u.u_ofile[n];
		if (fp == NULL)
			continue;
		fp->f_count++;
	}
	if ((rip->p_textp != NULL) && !isvfork) {
		rip->p_textp->x_count++;
		rip->p_textp->x_ccount++;
	}
	u.u_cdir->i_count++;
	if (u.u_rdir)
		u.u_rdir->i_count++;

	/*
	 * When the longjmp is executed for the new process,
	 * here's where it will resume.
	 */
	if (setjmp(&u.u_ssave)) {
		sureg();
		return(1);
	}

	rpp->p_dsize = rip->p_dsize;
	rpp->p_ssize = rip->p_ssize;
	rpp->p_daddr = rip->p_daddr;
	rpp->p_saddr = rip->p_saddr;

	/*
	 * Partially simulate the environment of the new process so that
	 * when it is actually created (by copying) it will look right.
	 *
	 * 286 port: the u area that is copied is the live one in the data
	 * segment, not the parent's home at p_addr, which is only up to date
	 * while the parent is switched out (vm286.c).
	 */
	u.u_procp = rpp;
	rpp->p_addr = a[2];
	usave(rpp->p_addr, curstack());
	u.u_procp = rip;
	if (a[0]) {
		rpp->p_daddr = a[0];
		rpp->p_saddr = a[0] + DSEG_CLICKS - rpp->p_ssize;
		dscopy(rip, a[0]);
	}
#ifdef I8086
	else if (a1) {
		/*
		 * The child on swap (above): the parent is locked in while
		 * its data segment is written, and the child is SIDL, which
		 * nothing swaps.  x_ccount counts the users of a text in
		 * core (vm_swap.c), which the child is not.
		 */
		rip->p_flag |= SLOCK;
		swap(a[1], rip->p_daddr, DSEG_CLICKS, B_WRITE);
		swap(a1, a[2], USIZE, B_WRITE);
		rip->p_flag &= ~SLOCK;
		mfree(coremap, USIZE, a[2]);
		rpp->p_daddr = a[1];
		rpp->p_saddr = 0;
		rpp->p_addr = a1;
		rpp->p_flag &= ~SLOAD;
		if (rpp->p_textp)
			rpp->p_textp->x_ccount--;
	}
#endif
	s = splhigh();
	rpp->p_stat = SRUN;
#ifdef I8086
	if (rpp->p_flag & SLOAD)
		setrq(rpp);
	else if (runout) {
		runout = 0;
		wakeup((caddr_t)&runout);
	}
#else
	setrq(rpp);
#endif
	splx(s);
	rpp->p_flag |= SSWAP;
	forkpid = rpp->p_pid;
	return(0);
}
