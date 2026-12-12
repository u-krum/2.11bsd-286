/*
 * vm286.c - a process's memory on the 286: what the PDP-11 port did with
 * its page registers (pdp/mch_copy.s, mch_click.s, mch_xxx.s, and
 * kern_mman.c's estabur() and sureg()). The design is the earlier port's
 * (old-bsd-port/bsd/sys/i286/vm286.c), written again for this compiler.
 *
 * A process has two segments: its code, and its data with its stack at
 * the top (machparam.h, DSEG_CLICKS). Each is one descriptor over
 * contiguous core; the running process's are SEL_UCODE and SEL_UDATA in
 * the descriptor table, and SEL_UIDATA is its code as data, through which
 * the kernel reads and writes its text (the PDP-11's mfpi and mtpi). The
 * kernel reaches any other core through two windows, SEL_PHYS and
 * SEL_PHYS2, aimed per copy.
 *
 * The u area. The PDP-11 mapped the running process's u area at a fixed
 * kernel address by repointing kernel segment 6. Nothing a 286 C pointer
 * goes through can be repointed, so the running process's u area is at a
 * fixed place in the data segment (locore.asm) and a switch copies it: out
 * to the process's USIZE clicks at p_addr, and the next one's in. Only
 * what is live is copied: the user structure with the cross-segment shadow
 * state, and the kernel stack from the stack pointer up.
 *
 * All of this is in code segment 0 with locore.asm, and must be: a call
 * across segments keeps its return in the shadow state that uswitch() is
 * replacing.
 */

#include "param.h"
#include "../machine/seg.h"
#include "../machine/psl.h"
#include "../machine/reg.h"
#include "user.h"
#include "proc.h"
#include "text.h"
#include "map.h"
#include "vm.h"
#include "systm.h"
#include "buf.h"
#include "errno.h"
#include "machine.h"

/* The click address of the u area now in the data segment. */
memaddr	ucur;
#ifdef I8086
extern u16 user_cs[NCSEG];
extern u16 user_ds;
#endif

/* What of the u area is copied besides the live stack. */
#define	UFIXED	(U_XCALL + U_XCALLSIZE)

/* ------------------------------------------------------------ windows */

/* Kernel data to and from physical memory; n is less than 64K. */
#ifdef I8086
static
physcopy(buf, pa, n, out)
	caddr_t buf;
	long pa;
	u_int n;
	int out;
{
	u_int done, off, chunk;

	done = 0;
	while (done < n) {
		off = (u_int)(pa & 15L);
		chunk = n - done;
		if (off && chunk > 0x10000L - off)
			chunk = (u_int)(0x10000L - off);
		if (out)
			xcopy(kdsel(), (u16)(buf + done), (u16)(pa >> 4),
			    off, chunk);
		else
			xcopy((u16)(pa >> 4), off, kdsel(),
			    (u16)(buf + done), chunk);
		pa += chunk;
		done += chunk;
	}
}

kcopyout(from, pa, n)
	caddr_t from;
	long pa;
	u_int n;
{
	physcopy(from, pa, n, 1);
}

kcopyin(pa, to, n)
	long pa;
	caddr_t to;
	u_int n;
{
	physcopy(to, pa, n, 0);
}

dkcopyout(from, pa, n)
	caddr_t from;
	long pa;
	u_int n;
{
	physcopy(from, pa, n, 1);
}

dkcopyin(pa, to, n)
	long pa;
	caddr_t to;
	u_int n;
{
	physcopy(to, pa, n, 0);
}

copy(src, dst, count)
	memaddr src, dst;
	u_int count;
{
	register u_int n;
	long spa, dpa;

	while (count) {
		n = count > 512 ? 512 : count;
		spa = ctob((long)src);
		dpa = ctob((long)dst);
		xcopy((u16)(spa >> 4), (u16)(spa & 15L),
		    (u16)(dpa >> 4), (u16)(dpa & 15L), (u16)ctob(n));
		src += n;
		dst += n;
		count -= n;
	}
}

clear(addr, count)
	memaddr addr;
	u_int count;
{
	register u_int n;

	while (count) {
		long pa;

		n = count > 512 ? 512 : count;
		pa = ctob((long)addr);
		xzero((u16)(pa >> 4), (u16)(pa & 15L), (u16)ctob(n));
		addr += n;
		count -= n;
	}
}
#else
kcopyout(from, pa, n)
	caddr_t from;
	long pa;
	u_int n;
{
	if (n == 0)
		return;
	window(SEL_PHYS2, pa);
	xcopy(kdsel(), (u16)from, SEL_PHYS2, 0, n);
}

kcopyin(pa, to, n)
	long pa;
	caddr_t to;
	u_int n;
{
	if (n == 0)
		return;
	window(SEL_PHYS, pa);
	xcopy(SEL_PHYS, 0, kdsel(), (u16)to, n);
}

/*
 * The disk's, which its interrupt makes, and so through a window of their
 * own: it may come between another copy's aiming and its end, and the
 * interrupted copy's segment registers are loaded again from the table
 * afterwards.  Both are called with interrupts off.
 */
dkcopyout(from, pa, n)
	caddr_t from;
	long pa;
	u_int n;
{
	window(SEL_DISK, pa);
	xcopy(kdsel(), (u16)from, SEL_DISK, 0, n);
}

dkcopyin(pa, to, n)
	long pa;
	caddr_t to;
	u_int n;
{
	window(SEL_DISK, pa);
	xcopy(SEL_DISK, 0, kdsel(), (u16)to, n);
}

/*
 * copy(src, dst, count): count clicks of core, as pdp/mch_click.s. Never
 * overlapping: expand() never moves anything on the 286.
 */
copy(src, dst, count)
	memaddr src, dst;
	u_int count;
{
	register u_int n;

	while (count) {
		n = count > 512 ? 512 : count;		/* 32K at a time */
		window(SEL_PHYS, ctob((long)src));
		window(SEL_PHYS2, ctob((long)dst));
		xcopy(SEL_PHYS, 0, SEL_PHYS2, 0, ctob(n));
		src += n;
		dst += n;
		count -= n;
	}
}

/* clear(addr, count): count clicks of core to zero. */
clear(addr, count)
	memaddr addr;
	u_int count;
{
	register u_int n;

	while (count) {
		n = count > 512 ? 512 : count;
		window(SEL_PHYS2, ctob((long)addr));
		xzero(SEL_PHYS2, 0, ctob(n));
		addr += n;
		count -= n;
	}
}
#endif

/* ------------------------------------------------ the running process */

/*
 * The data segment is 64K, so any address in it is good; only a transfer
 * that would run off its end is a fault.
 */
static
uspan(addr, len)
	caddr_t addr;
	u_int len;
{
	return ((u_int)addr + len < (u_int)addr && (u_int)addr + len != 0);
}

copyin(from, to, len)
	caddr_t from, to;
	u_int len;
{
	if (uspan(from, len) || u.u_segd[USEG_DATA].sd_access == 0)
		return (EFAULT);
	if (len)
#ifdef I8086
		xcopy(user_ds, (u16)from, kdsel(), (u16)to, len);
#else
		xcopy(SEL_UDATA, (u16)from, kdsel(), (u16)to, len);
#endif
	return (0);
}

copyout(from, to, len)
	caddr_t from, to;
	u_int len;
{
	if (uspan(to, len) || u.u_segd[USEG_DATA].sd_access == 0)
		return (EFAULT);
	if (len)
#ifdef I8086
		xcopy(kdsel(), (u16)from, user_ds, (u16)to, len);
#else
		xcopy(kdsel(), (u16)from, SEL_UDATA, (u16)to, len);
#endif
	return (0);
}

/* The text, through SEL_UIDATA, which is as long as the code segment. */
static
ispan(addr, len)
	caddr_t addr;
	u_int len;
{
	register u_int lim;

	if (u.u_segd[USEG_CSEG(u.u_uiseg)].sd_access == 0)
		return (1);
	lim = u.u_segd[USEG_CSEG(u.u_uiseg)].sd_limit;
	if ((u_int)addr > lim)
		return (1);
	if (len && (u_int)addr + len - 1 > lim)
		return (1);
	return (0);
}

copyiin(from, to, len)
	caddr_t from, to;
	u_int len;
{
	if (ispan(from, len))
		return (EFAULT);
	if (len)
#ifdef I8086
		xcopy(user_cs[u.u_uiseg], (u16)from, kdsel(), (u16)to, len);
#else
		xcopy(SEL_UIDATA, (u16)from, kdsel(), (u16)to, len);
#endif
	return (0);
}

copyiout(from, to, len)
	caddr_t from, to;
	u_int len;
{
	if (ispan(to, len))
		return (EFAULT);
	if (len)
#ifdef I8086
		xcopy(kdsel(), (u16)from, user_cs[u.u_uiseg], (u16)to, len);
#else
		xcopy(kdsel(), (u16)from, SEL_UIDATA, (u16)to, len);
#endif
	return (0);
}

fubyte(addr)
	caddr_t addr;
{
	u_char c;

	if (copyin(addr, (caddr_t)&c, 1))
		return (-1);
	return (c);
}

fuword(addr)
	caddr_t addr;
{
	int w;

	if (copyin(addr, (caddr_t)&w, 2))
		return (-1);
	return (w);
}

subyte(addr, v)
	caddr_t addr;
	int v;
{
	char c;

	c = v;
	return (copyout((caddr_t)&c, addr, 1) ? -1 : 0);
}

suword(addr, v)
	caddr_t addr;
	int v;
{
	return (copyout((caddr_t)&v, addr, 2) ? -1 : 0);
}

fuibyte(addr)
	caddr_t addr;
{
	u_char c;

	if (copyiin(addr, (caddr_t)&c, 1))
		return (-1);
	return (c);
}

fuiword(addr)
	caddr_t addr;
{
	int w;

	if (copyiin(addr, (caddr_t)&w, 2))
		return (-1);
	return (w);
}

suibyte(addr, v)
	caddr_t addr;
	int v;
{
	char c;

	c = v;
	return (copyiout((caddr_t)&c, addr, 1) ? -1 : 0);
}

suiword(addr, v)
	caddr_t addr;
	int v;
{
	return (copyiout((caddr_t)&v, addr, 2) ? -1 : 0);
}

/* The PDP-11's odd-address copies: the 286 copies at any alignment. */
vcopyin(from, to, len)
	caddr_t from, to;
	u_int len;
{
	return (copyin(from, to, len));
}

vcopyout(from, to, len)
	caddr_t from, to;
	u_int len;
{
	return (copyout(from, to, len));
}

/*
 * copyinstr(from, to, max, &copied) and copyoutstr: a string and its null,
 * as pdp/mch_copy.s: 0, EFAULT, or ENOENT if it does not fit in max.
 */
copyinstr(from, to, max, copied)
	caddr_t from, to;
	u_int max, *copied;
{
	register u_int n;
	register int c;

	for (n = 0; n < max; n++) {
		if ((c = fubyte(from + n)) < 0) {
			if (copied)
				*copied = n;
			return (EFAULT);
		}
		to[n] = c;
		if (c == 0) {
			if (copied)
				*copied = n + 1;
			return (0);
		}
	}
	if (copied)
		*copied = n;
	return (ENOENT);
}

copyoutstr(from, to, max, copied)
	caddr_t from, to;
	u_int max, *copied;
{
	register u_int n;

	for (n = 0; n < max; n++) {
		if (subyte(to + n, from[n]) < 0) {
			if (copied)
				*copied = n;
			return (EFAULT);
		}
		if (from[n] == 0) {
			if (copied)
				*copied = n + 1;
			return (0);
		}
	}
	if (copied)
		*copied = n;
	return (ENOENT);
}

/* -------------------------------------------------------- descriptors */

/*
 * Set up the prototype descriptors for text, data and stack sizes nt, nd
 * and ns (clicks), as kern_mman.c's estabur(). With a text the code
 * segment is it; without one, the code is the bottom of the data segment
 * (0407, and process 1's icode). The PDP-11's sep and xrw decided how
 * text and data shared 64K, and whether the text was writable; on the 286
 * they never share, and only the kernel writes text, through SEL_UIDATA.
 */
estabur(nt, nd, ns, sep, xrw)
	u_int nt, nd, ns;
	int sep, xrw;
{
	register struct segd *sd;
	register int n;
	u_int c0;

	/* nt is all the text; what is not in segments 1 up is segment 0's */
	c0 = nt;
	if (nt)
		for (n = 1; n < NCSEG; n++) {
			if (u.u_csize[n - 1] >= c0 ||
			    u.u_csize[n - 1] > DSEG_CLICKS) {
				u.u_error = ENOMEM;
				return (-1);
			}
			c0 -= u.u_csize[n - 1];
		}
	if (c0 > DSEG_CLICKS || nd + ns > DSEG_CLICKS) {
		u.u_error = ENOMEM;
		return (-1);
	}
	if (nt + DSEG_CLICKS + USIZE > maxmem) {
		u.u_error = ENOMEM;
		return (-1);
	}
	if (nt) {
		u.u_segd[USEG_CODE].sd_limit = ctob(c0) - 1;
		u.u_segd[USEG_CODE].sd_access = SD_UCODE;
		u.u_segd[USEG_CODE].sd_resv = 1;	/* the text */
	} else {
		u.u_segd[USEG_CODE].sd_limit = 0xffff;
		u.u_segd[USEG_CODE].sd_access = SD_UCODE;
		u.u_segd[USEG_CODE].sd_resv = 0;	/* the data segment */
	}
	for (n = 1; n < NCSEG; n++) {
		sd = &u.u_segd[USEG_CSEG(n)];
		if (nt && u.u_csize[n - 1]) {
			sd->sd_limit = ctob(u.u_csize[n - 1]) - 1;
			sd->sd_access = SD_UCODE;
		} else {
			sd->sd_limit = 0;
			sd->sd_access = 0;
		}
	}
	u.u_segd[USEG_DATA].sd_limit = 0xffff;
	u.u_segd[USEG_DATA].sd_access = SD_UDATA;
	sureg();
	return (0);
}

/*
 * Load the running process's descriptors from its prototypes, with the
 * bases of its text's and data segment's core wherever they are now, as
 * the PDP-11's sureg() added them to its page registers.
 */
sureg()
{
	register struct proc *p;
	register struct segd *sd;
	memaddr t;
	long cpa, dpa;
	register int n;
	memaddr at;

	p = u.u_procp;
#ifdef I8086
	/* a text being loaded with no data segment (kern_exec.c) */
	if (p && p->p_daddr == 0 && u.u_segd[USEG_CODE].sd_resv &&
	    p->p_textp && p->p_textp->x_caddr) {
		sd = &u.u_segd[USEG_CODE];
		t = p->p_textp->x_caddr;
		gdt_user(ctob((long)t), sd->sd_limit, sd->sd_access, 0L, 0);
		goto cseg;
	}
#endif
	if (p == NULL || p->p_daddr == 0) {
		gdt_user(0L, 0, 0, 0L, 0);
		for (n = 1; n < NCSEG; n++)
			gdt_cseg(n, 0L, 0, 0);
		return;
	}
	sd = &u.u_segd[USEG_CODE];
	t = p->p_daddr;
	if (sd->sd_resv && p->p_textp && p->p_textp->x_caddr)
		t = p->p_textp->x_caddr;
	cpa = ctob((long)t);
	dpa = ctob((long)p->p_daddr);
	gdt_user(cpa, sd->sd_limit, sd->sd_access, dpa,
	    u.u_segd[USEG_DATA].sd_limit);
#ifdef I8086
cseg:
#endif
	/*
	 * the further code segments follow segment 0 in the text's core; on
	 * the 8086 each is where xexpand() (vm_text.c) found room for it
	 */
	at = t;
	for (n = 1; n < NCSEG; n++) {
#ifdef I8086
		/* each in core of its own (vm_text.c's xexpand()) */
		if (u.u_segd[USEG_CODE].sd_resv && p->p_textp)
			at = p->p_textp->x_saddr[n - 1];
		else
#endif
		at += (sd->sd_limit >> 6) + 1;
		sd = &u.u_segd[USEG_CSEG(n)];
		if (sd->sd_access == 0) {
			gdt_cseg(n, 0L, 0, 0);
			continue;
		}
		cpa = ctob((long)at);
		gdt_cseg(n, cpa, sd->sd_limit, sd->sd_access);
		if (u.u_uiseg == n)
			gdt_uidata(cpa, sd->sd_limit);
	}
}

/* --------------------------------------------------- a process's core */

/*
 * Give process p its data segment: DSEG_CLICKS of core it keeps from its
 * first exec to its exit. 1, and ENOMEM, if there is none.
 */
dsalloc_proc(p)
	register struct proc *p;
{
	memaddr a;

	a = coreget(DSEG_CLICKS);
	if (a == 0) {
		u.u_error = ENOMEM;
		return (1);
	}
	p->p_daddr = a;
	p->p_saddr = a + DSEG_CLICKS - p->p_ssize;
	return (0);
}

dsfree(p)
	register struct proc *p;
{
	if (p->p_daddr) {
		mfree(coremap, DSEG_CLICKS, p->p_daddr);
		p->p_daddr = 0;
		p->p_saddr = 0;
	}
}

/*
 * Copy the parent's data segment to a child's: all of it. What is above
 * the break is the process's own, and the Bourne shell keeps live data
 * there (kern_mman.c, sbrk()), so the gap between the break and the
 * stack is not free space.
 */
dscopy(from, to)
	struct proc *from;
	memaddr to;
{
	copy(from->p_daddr, to, DSEG_CLICKS);
}

/* -------------------------------------------------------------- u area */

/*
 * Save the running u area to its home at click addr: the fixed part, and
 * the kernel stack from sp up.
 */
usave(addr, sp)
	memaddr addr;
	u_int sp;
{
	long pa;

	pa = ctob((long)addr);
	kcopyout((caddr_t)&u, pa, UFIXED);
	kcopyout((caddr_t)sp, pa + (sp - (u_int)&u), (u_int)kstack_top - sp);
}

/*
 * Bring in the u area at click addr, to resume the label env in it, after
 * saving the one that is running (unless its process has exited, and its
 * home is free core). longjmp calls this with interrupts off, on a stack
 * of its own; sp is where the running one's live stack starts.
 */
uswitch(addr, sp, env)
	memaddr addr;
	u_int sp;
	label_t *env;
{
	long pa;
	u_int esp;

	if (ucur && u.u_procp && u.u_procp->p_stat != SZOMB)
		usave(ucur, sp);
	pa = ctob((long)addr);
	kcopyin(pa, (caddr_t)&u, UFIXED);
	esp = env->val[1];
	kcopyin(pa + (esp - (u_int)&u), (caddr_t)esp,
	    (u_int)kstack_top - esp);
	ucur = addr;
}

/* ----------------------------------------------------------- the rest */

/*
 * addupc(pc, prof, ticks): add ticks to the profile buffer's counter for
 * pc, as pdp/mch_xxx.s.
 */
addupc(pc, pr, ticks)
	caddr_t pc;
	register struct uprof *pr;
	int ticks;
{
	u_int off;
	long idx;
	int w;
	caddr_t a;

	if ((u_int)pc < pr->pr_off)
		return;
	off = (u_int)pc - pr->pr_off;
	idx = ((long)off * pr->pr_scale) >> 16;
	idx &= ~1L;
	if (idx >= pr->pr_size)
		return;
	a = (caddr_t)pr->pr_base + (u_int)idx;
	w = fuword(a);
	if (w == -1 && fubyte(a) < 0) {
		pr->pr_scale = 0;
		return;
	}
	(void) suword(a, w + ticks);
}
