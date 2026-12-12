/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)vm_text.c	1.2 (2.11BSD GTE) 11/26/94
 */

#include "param.h"
#include "../machine/seg.h"

#include "map.h"
#include "user.h"
#include "proc.h"
#include "text.h"
#include "inode.h"
#include "buf.h"
#include "uio.h"
#include "systm.h"
#include "kernel.h"

#define X_LOCK(xp) { \
	while ((xp)->x_flag & XLOCK) { \
		(xp)->x_flag |= XWANT; \
		sleep((caddr_t)(xp), PSWP); \
	} \
	(xp)->x_flag |= XLOCK; \
}
#define	XUNLOCK(xp) { \
	if ((xp)->x_flag & XWANT) \
		wakeup((caddr_t)(xp)); \
	(xp)->x_flag &= ~(XLOCK|XWANT); \
}
#define FREE_AT_HEAD(xp) { \
	(xp)->x_forw = xhead; \
	xhead = (xp); \
	(xp)->x_back = &xhead; \
	if (xtail == &xhead) \
		xtail = &(xp)->x_forw; \
	else \
		(xp)->x_forw->x_back = &(xp)->x_forw; \
}
#define FREE_AT_TAIL(xp) { \
	(xp)->x_back = xtail; \
	*xtail = (xp); \
	xtail = &(xp)->x_forw; \
	/* x_forw is NULL */ \
}
#define	ALLOC(xp) { \
	*((xp)->x_back) = (xp)->x_forw; \
	if ((xp)->x_forw) \
		(xp)->x_forw->x_back = (xp)->x_back; \
	else \
		xtail = (xp)->x_back; \
	(xp)->x_forw = NULL; \
	(xp)->x_back = NULL; \
}

/*
 * We place free text table entries on a free list.
 * All text images are treated as "sticky,"
 * and are placed on the free list (as an LRU cache) when unused.
 * They may be reclaimed from the free list until reused.
 * Files marked sticky are locked into the table, and are never freed.
 */
struct	text *xhead, **xtail;		/* text table free list */
#ifdef UCB_METER
struct	xstats xstats;			/* cache statistics */
#endif

/*
 * initialize text table
 */
xinit()
{
	register struct text *xp;

	xtail = &xhead;
	for (xp = text; xp < textNTEXT; xp++)
		FREE_AT_TAIL(xp);
}

/*
 * Decrement loaded reference count of text object.  If not sticky and
 * count of zero, attach to LRU cache, at the head if traced or the
 * inode has a hard link count of zero, otherwise at the tail.
 */
xfree()
{
	register struct text *xp;

	if ((xp = u.u_procp->p_textp) == NULL)
		return;
#ifdef UCB_METER
	xstats.free++;
#endif
	X_LOCK(xp);
	/*
	 * Don't add the following test to the "if" below:
	 *
	 *	(xp->x_iptr->i_mode & ISVTX) == 0
	 *
	 * all text under 2.10 is sticky in an LRU cache.  Putting the
	 * above test in makes sticky text objects ``gluey'' and nearly
	 * impossible to flush from memory.
	 */
	if (--xp->x_count == 0) {
		if (xp->x_flag & XTRC || xp->x_iptr->i_nlink == 0) {
			xp->x_flag &= ~XLOCK;
			xuntext(xp);
			FREE_AT_HEAD(xp);
		} else {
#ifdef UCB_METER
			if (xp->x_flag & XWRIT) {
				xstats.free_cacheswap++;
				xp->x_flag |= XUNUSED;
			}
			xstats.free_cache++;
#endif
			--xp->x_ccount;
			FREE_AT_TAIL(xp);
		}
	} else {
		--xp->x_ccount;
#ifdef UCB_METER
		xstats.free_inuse++;
#endif
	}
	XUNLOCK(xp);
	u.u_procp->p_textp = NULL;
}

/*
 * Attach to a shared text segment.  If there is no shared text, just
 * return.  If there is, hook up to it.  If it is not available from
 * core or swap, it has to be read in from the inode (ip); the written
 * bit is set to force it to be written out as appropriate.  If it is
 * not available from core, a swap has to be done to get it back.
 */
xalloc(ip, ep, op)
	struct exec *ep;
	register struct inode *ip;
	struct ovlhdr *op;
{
	register int n;
	register struct text *xp;
	register u_int	count;
	off_t	offset;
	size_t ts;

	if (ep->a_text == 0)
		return;
#ifdef UCB_METER
	xstats.alloc++;
#endif
	while ((xp = ip->i_text) != NULL) {
		if (xp->x_flag&XLOCK) {
			/*
			 * Wait for text to be unlocked,
			 * then start over (may have changed state).
			 */
			xwait(xp);
			continue;
		}
		X_LOCK(xp);
		if (xp->x_back) {
			ALLOC(xp);
#ifdef UCB_METER
			xstats.alloc_cachehit++;
			xp->x_flag &= ~XUNUSED;
#endif
		}
#ifdef UCB_METER
		else
			xstats.alloc_inuse++;
#endif
		xp->x_count++;
		u.u_procp->p_textp = xp;
#ifdef I8086
		/* swapped out, as all its other users are: back it comes */
		if ((xp->x_flag & XOUT) && !xinwait(xp)) {
			xp->x_count--;
			u.u_procp->p_textp = NULL;
			XUNLOCK(xp);
			swkill(u.u_procp, "xalloc");
			return;
		}
#endif
		if (!xp->x_caddr && !xp->x_ccount)
			xexpand(xp);
		else
			++xp->x_ccount;
		XUNLOCK(xp);
		return;
	}
	xp = xhead;
	if (xp == NULL) {
		tablefull("text");
		psignal(u.u_procp, SIGKILL);
		return;
	}
	ALLOC(xp);
	if (xp->x_iptr) {
#ifdef UCB_METER
		xstats.alloc_cacheflush++;
		if (xp->x_flag & XUNUSED)
			xstats.alloc_unused++;
#endif
		xuntext(xp);
	}
	xp->x_flag = XLOAD|XLOCK;
	/*
	 * 286 port: the text is a_text and, in a 0431 file, the code
	 * segments after it (op), each from a click boundary; getxfile()
	 * has put their sizes in u.u_csize.
	 */
	ts = segclicks(ep->a_text);
	for (n = 0; n < NCSEG - 1; n++)
		ts += u.u_csize[n];
	xp->x_size = ts;
	/*
	 * 286 port: there is no swap device, so no swap copy of the text;
	 * its file is the copy. A text stays in core while it is cached,
	 * and xuncore() forgets it, not swaps it, to free that core.
	 * (The 8086, which swaps, keeps a text in core while it is used:
	 * vm_swap.c.)
	 */
	xp->x_daddr = 0;
	xp->x_count = 1;
	xp->x_ccount = 0;
	xp->x_iptr = ip;
	ip->i_flag |= ITEXT;
	ip->i_text = xp;
	ip->i_count++;
	u.u_procp->p_textp = xp;
	xexpand(xp);
	if (xp->x_caddr == 0) {
		/*
		 * 286 port: no core for it, and the process killed
		 * (xexpand()); the text is forgotten, not loaded into
		 * nowhere and left in the cache.
		 */
		u.u_procp->p_textp = NULL;
		xp->x_count = 0;
		xuntext(xp);
		xp->x_flag = 0;
		FREE_AT_HEAD(xp);
		return;
	}
	estabur(ts, (u_int)0, (u_int)0, 0, RW);
	offset = op ? sizeof(struct xexec) : sizeof(struct exec);
	u.u_procp->p_flag |= SLOCK;
	u.u_error = rdwri(UIO_READ, ip, (caddr_t)0, ep->a_text & ~1,
			offset, UIO_USERISPACE, IO_UNIT, (int *)0);
	offset += ep->a_text;
	for (n = 1; op && n < NCSEG && u.u_csize[n - 1] && !u.u_error; n++) {
		/* aim the writes at segment n (vm286.c) */
		u.u_uiseg = n;
		sureg();
		u.u_error = rdwri(UIO_READ, ip, (caddr_t)0, op->ov_siz[n - 1],
		    offset, UIO_USERISPACE, IO_UNIT, (int *)0);
		u.u_uiseg = 0;
		sureg();
		offset += op->ov_siz[n - 1];
	}

	u.u_procp->p_flag &= ~SLOCK;
	xp->x_flag |= XWRIT;
	xp->x_flag &= ~XLOAD;
}

/*
 * Assure core for text segment.  If there isn't enough room to get process
 * in core, swap self out.  x_ccount must be 0.  Text must be locked to keep
 * someone else from freeing it in the meantime.   Don't change the locking,
 * it's correct.
 */
xexpand(xp)
	register struct text *xp;
{
	/*
	 * 286 port: with no swap device a text out of core is out of the
	 * text table too (xuncore()), so this is always a new load; and with
	 * no core for it, the process is killed rather than swapped out.
	 */
	if ((xp->x_flag & XLOAD) == 0)
		panic("xexpand");
#ifdef I8086
	/*
	 * 8086 port: each code segment where it fits, as no segment needs
	 * another beside it: the thunks between them (ld's thunk86a) find
	 * one another's in the table getxfile() writes (kern_exec.c).  So no
	 * piece of core bigger than 64K is needed, however many segments.
	 */
	{
		register int n;
		size_t s0;

		s0 = xp->x_size;
		for (n = 0; n < NCSEG - 1; n++) {
			xp->x_ssize[n] = u.u_csize[n];
			xp->x_saddr[n] = 0;
			s0 -= u.u_csize[n];
		}
		if ((xp->x_caddr = xcoreget(s0)) != NULL) {
			for (n = 0; n < NCSEG - 1; n++)
				if (xp->x_ssize[n] && (xp->x_saddr[n] =
				    xcoreget(xp->x_ssize[n])) == NULL)
					break;
			if (n == NCSEG - 1) {
				xp->x_ccount++;
				XUNLOCK(xp);
				return;
			}
			xcorefree(xp);
		}
	}
#else
	if ((xp->x_caddr = coreget(xp->x_size)) != NULL) {
		xp->x_ccount++;
		XUNLOCK(xp);
		return;
	}
#endif
	XUNLOCK(xp);
	swkill(u.u_procp, "xexpand");
}

/*
 * Lock and unlock a text segment from swapping
 */
xlock(xp)
	register struct text *xp;
{

	X_LOCK(xp);
}

/*
 * Wait for xp to be unlocked if it is currently locked.
 */
xwait(xp)
register struct text *xp;
{

	X_LOCK(xp);
	XUNLOCK(xp);
}

xunlock(xp)
register struct text *xp;
{

	XUNLOCK(xp);
}

#ifdef I8086
/*
 * 8086 port: piece i of a text's core, segment 0 and then segments 1 up,
 * each in core of its own (xexpand()): its address at *ap and its size,
 * 0 if there is no such segment.
 */
static size_t
xpiece(xp, i, ap)
	register struct text *xp;
	int i;
	memaddr *ap;
{
	register int n;
	size_t s;

	if (i == 0) {
		s = xp->x_size;
		for (n = 0; n < NCSEG - 1; n++)
			s -= xp->x_ssize[n];
		*ap = xp->x_caddr;
		return (s);
	}
	*ap = xp->x_saddr[i - 1];
	return (*ap ? xp->x_ssize[i - 1] : 0);
}

/*
 * the blocks of a text's swap copy: its pieces, each as the whole 4K units
 * it has of core (the disk moves whole blocks)
 */
xswblocks(xp)
	register struct text *xp;
{
	register int i, n;
	memaddr a;

	for (i = n = 0; i < NCSEG; i++)
		n += ctod(coreround(xpiece(xp, i, &a)));
	return (n);
}

/*
 * 8086 port: the end of the core of a text that is swapped out and is to
 * come back to it that overlaps the n clicks at a, or 0: where mallocal()
 * must not put another text, so that it can always come back.  (Data, u
 * areas and buffers may be there meanwhile: they can be swapped out, or
 * go, to let it in: xin().)
 */
memaddr
xresv(a, n)
	memaddr a;
	size_t n;
{
	register struct text *xp;
	register int i;
	memaddr b, e;
	size_t s;

	for (xp = text; xp < textNTEXT; xp++) {
		if ((xp->x_flag & XOUT) == 0 || xp->x_iptr == NULL)
			continue;
		for (i = 0; i < NCSEG; i++) {
			if ((s = xpiece(xp, i, &b)) == 0)
				continue;
			e = b + coreround(s);
			if (b < a + n && a < e)
				return (e);
		}
	}
	return (0);
}

/*
 * 8086 port: swap out text xp, whose users are all swapped out (none in
 * core: x_ccount is 0).  Its core is freed but kept as its own: it comes
 * back there (xin()), since its users' data segments hold its segments'
 * paragraphs (vm_swap.c).  The copy on swap is written the first time and
 * kept with the text.  A text being traced, which may be written, stays.
 * The caller has it locked.
 */
static
xout(xp)
	register struct text *xp;
{
	register int i;
	memaddr a;
	size_t s;
	int b;

	if (xp->x_flag & (XTRC|XOUT|XLOAD))
		return;
	if (xp->x_daddr == 0) {
		if ((b = malloc(swapmap, xswblocks(xp))) == 0)
			return;		/* no room on swap: it stays */
		xp->x_daddr = b;
		for (i = 0; i < NCSEG; i++)
			if ((s = coreround(xpiece(xp, i, &a))) != 0) {
				swap(b, a, s, B_WRITE);
				b += ctod(s);
			}
	}
	for (i = 0; i < NCSEG; i++)
		if ((s = xpiece(xp, i, &a)) != 0)
			mfree(coremap, coreround(s), a);
	xp->x_flag |= XOUT;
}

/*
 * 8086 port: bring text xp back to its core, swapping out whatever is
 * there that can be (vm_swap.c's xevict()); 0 if it cannot come now.
 * The caller has it locked.
 */
static
xin(xp)
	register struct text *xp;
{
	register int i, j;
	memaddr a;
	size_t s;
	int b;

	for (i = 0; i < NCSEG; i++) {
		if ((s = xpiece(xp, i, &a)) == 0)
			continue;
		s = coreround(s);
		if (mallocat(coremap, a, s) == NULL &&
		    (!xevict(a, s) || mallocat(coremap, a, s) == NULL)) {
			for (j = 0; j < i; j++)
				if ((s = xpiece(xp, j, &a)) != 0)
					mfree(coremap, coreround(s), a);
			return (0);
		}
	}
	b = xp->x_daddr;
	for (i = 0; i < NCSEG; i++)
		if ((s = coreround(xpiece(xp, i, &a))) != 0) {
			swap(b, a, s, B_READ);
			b += ctod(s);
		}
	xp->x_flag &= ~XOUT;
	return (1);
}

/* xin() for an exec: waiting a second for it, for a while */
static
xinwait(xp)
	register struct text *xp;
{
	register int tries;

	for (tries = 0; !xin(xp); tries++) {
		if (tries >= 10)
			return (0);
		sleep((caddr_t)&lbolt, PSWP);
	}
	return (1);
}

/*
 * 8086 port: for vm_swap.c, process p's text as p comes into core (1, or
 * 0 if it cannot come now), and as it goes out.
 */
xswapin(xp)
	register struct text *xp;
{
	X_LOCK(xp);
	if ((xp->x_flag & XOUT) && !xin(xp)) {
		XUNLOCK(xp);
		return (0);
	}
	xp->x_ccount++;
	XUNLOCK(xp);
	return (1);
}

xswapout(xp)
	register struct text *xp;
{
	X_LOCK(xp);
	if (xp->x_ccount && --xp->x_ccount == 0 && xp->x_count)
		xout(xp);
	XUNLOCK(xp);
}
#endif

/*
 * Free a text's core: on the 8086 its code segments' pieces, each in
 * whole 4K units (xexpand()), unless it is swapped out (xout()).
 */
xcorefree(xp)
	register struct text *xp;
{
#ifdef I8086
	register int i;
	memaddr a;
	size_t s;

	if ((xp->x_flag & XOUT) == 0)
		for (i = 0; i < NCSEG; i++)
			if ((s = xpiece(xp, i, &a)) != 0)
				mfree(coremap, coreround(s), a);
	for (i = 0; i < NCSEG - 1; i++)
		xp->x_saddr[i] = 0;
	xp->x_flag &= ~XOUT;
#else
	mfree(coremap, xp->x_size, xp->x_caddr);
#endif
	xp->x_caddr = NULL;
}

/*
 * Decrement the in-core usage count of a shared text segment.
 * When it drops to zero, free the core space.  Write the swap
 * copy of the text if as yet unwritten.
 */
xccdec(xp)
	register struct text *xp;
{
	if (!xp->x_ccount)
		return;
	X_LOCK(xp);
	if (--xp->x_ccount == 0) {
		/* 286 port: no swap copy to write */
		xp->x_flag &= ~XWRIT;
		xcorefree(xp);
	}
	XUNLOCK(xp);
}

/*
 * Free the swap image of all unused saved-text text segments which are from
 * device dev (used by umount system call).  If dev is NODEV, do all devices
 * (used when rebooting or malloc of swapmap failed).
 */
xumount(dev)
	register dev_t dev;
{
	register struct text *xp;

	for (xp = text; xp < textNTEXT; xp++) 
		if (xp->x_iptr != NULL &&
		    (dev == xp->x_iptr->i_dev || dev == NODEV))
			xuntext(xp);
}

/*
 * Remove text image from the text table.
 * the use count must be zero.
 */
xuntext(xp)
	register struct text *xp;
{
	register struct inode *ip;

	X_LOCK(xp);
	if (xp->x_count == 0) {
		ip = xp->x_iptr;
		xp->x_iptr = NULL;
#ifdef I8086
		if (xp->x_daddr)	/* the swap copy: xout() */
			mfree(swapmap, xswblocks(xp), xp->x_daddr);
		xp->x_daddr = 0;
#else
		if (xp->x_daddr)	/* 286 port: none (xalloc()) */
			mfree(swapmap, ctod(xp->x_size), xp->x_daddr);
#endif
		if (xp->x_caddr)
			xcorefree(xp);
		ip->i_flag &= ~ITEXT;
		ip->i_text = NULL;
		irele(ip);
	}
	XUNLOCK(xp);
}

/*
 * Free up "size" core; if swap copy of text has not yet been written,
 * do so.
 */
xuncore(size)
	register size_t size;
{
	register struct text *xp, *nxp;
	size_t freed;

	/*
	 * 286 port: an unused text's core is its only copy in the system
	 * (xalloc()), so it is forgotten, and read from its file again by
	 * the next exec, rather than swapped out.
	 */
	for (xp = xhead; xp; xp = nxp) {
		nxp = xp->x_forw;
		if (!xp->x_iptr || xp->x_ccount || !xp->x_caddr ||
		    xp->x_count || (xp->x_flag & XLOCK))
			continue;
		freed = xp->x_size;
		xuntext(xp);
		if (freed >= size)
			return;
	}
}
