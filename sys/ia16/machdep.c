/*
 * machdep.c - the machine-dependent parts of 2.11BSD's startup, clock,
 * reboot and signals, from pdp/machdep.c and machdep2.c.
 */

#include "param.h"
#include "../machine/psl.h"
#include "../machine/reg.h"
#include "../machine/seg.h"
#include "systm.h"
#include "user.h"
#include "proc.h"
#include "map.h"
#include "buf.h"
#include "file.h"
#include "inode.h"
#include "text.h"
#include "mount.h"
#include "namei.h"
#include "callout.h"
#include "reboot.h"
#include "conf.h"
#include "kernel.h"
#include "signalvar.h"
#include "vm.h"
#include "machine.h"

size_t	physmem;		/* clicks of core, to the top of the highest */
#ifdef I8086
int	cputype = 8086;
#else
int	cputype = 286;
#endif
dev_t	bootdev = NODEV;
caddr_t	bootcsr;
int	boothowto = RB_DFLTROOT;
#ifdef I8086
char	version[] = "2.11BSD for the 8086/8088 (real mode development)\n";
#else
char	version[] = "2.11BSD for the 80286 (development)\n";
#endif
char	regloc[] = { R0, R1, R2, R3, R4, R5, R6, R7, RPS };

/*
 * What the PDP-11 mapped in from outside its 64K kernel data, the 286
 * has in its data segment, the name cache and the mount table's extensions;
 * all but the buffers' data, which is outside here too (seg.h).
 */
#define	NNAMECACHE	64
static struct namecache name_cache[NNAMECACHE];
static struct xmount mount_ext[NMOUNT];

static char bufwin[MAXBSIZE];		/* the buffer window */
static struct buf *winbp;		/* whose data is in it */
int	winheld;			/* and it is mapped in */

/*
 * The core outside the kernel: conventional memory below its load address,
 * above the BIOS's data (the boot sector and the loader have finished with
 * it, and cninit() has read the boot sector's console byte); conventional
 * memory above its data segment, which ld loads last; and up to 4MB of
 * extended memory, the most a click address reaches.
 */
#define	LOWBOT		(0x1000L >> 6)	/* the first unit above the BIOS's */
#define	KERNCLICK	(0x10000L >> 6)	/* where the kernel is: ld's -l */
#define	LOWTOP		(0xa0000L >> 6)	/* the display adapters' hole */
#define	EXTCLICK	(0x100000L >> 6)
#define	MAXCLICK	0xffc0L

long	ata_size();
long	kvtophys();
#ifdef I8086
extern	char	end[];	/* ld's _end: the data segment's end offset */
#endif

static
cmos(reg)
	int reg;
{
	outb(0x70, reg);
	return (inb(0x71));
}

startup()
{
	memaddr lowclick;
	register int i;
#ifndef I8086
	long ext, top;
#endif

	printf("\n%s", version);

	/* past the 64K the data segment's descriptor reaches */
#ifdef I8086
	/* ld packs the kernel's segments: free core starts at _end, the
	 * end of the data segment (its offset in it), not past a 64K slot. */
	lowclick = (memaddr)((kvtophys((caddr_t)0) +
	    (long)(u_int)end + 63) >> 6);
	lowclick = coreround(lowclick);
	mfree(coremap, (size_t)(KERNCLICK - LOWBOT), (memaddr)LOWBOT);
	mfree(coremap, (size_t)(LOWTOP - lowclick), lowclick);
	maxmem = (KERNCLICK - LOWBOT) + (LOWTOP - lowclick);
	physmem = LOWTOP;
	clear((memaddr)LOWBOT, (u_int)(KERNCLICK - LOWBOT));
	clear(lowclick, (u_int)(LOWTOP - lowclick));
	printf("mem: %D KB conventional\n", (long)maxmem / 16);
#else
	lowclick = (memaddr)((kvtophys((caddr_t)0) + 0x10000L + 63) >> 6);
	lowclick = coreround(lowclick);
	mfree(coremap, (size_t)(KERNCLICK - LOWBOT), (memaddr)LOWBOT);
	mfree(coremap, (size_t)(LOWTOP - lowclick), lowclick);
	maxmem = (KERNCLICK - LOWBOT) + (LOWTOP - lowclick);
	physmem = LOWTOP;
	ext = (long)cmos(0x30) | ((long)cmos(0x31) << 8);	/* KB */
	if (ext) {
		top = EXTCLICK + ext * 16;
		if (top > MAXCLICK)
			top = MAXCLICK;
		top &= ~(long)(CORECLICKS - 1);	/* whole units (machparam.h) */
		clear((memaddr)EXTCLICK, (u_int)(top - EXTCLICK));
		mfree(coremap, (size_t)(top - EXTCLICK), (memaddr)EXTCLICK);
		maxmem += (size_t)(top - EXTCLICK);
		physmem = top;
	}
	clear((memaddr)LOWBOT, (u_int)(KERNCLICK - LOWBOT));
	clear(lowclick, (u_int)(LOWTOP - lowclick));
	printf("mem: %D KB conventional, %D KB extended\n",
	    ((KERNCLICK - LOWBOT) + (LOWTOP - lowclick)) / 16, ext);
#endif
	if (ata_init())
		printf("hd0: IDE disk, %D sectors\n", ata_size());

	procNPROC = proc + nproc;
	textNTEXT = text + ntext;
	inodeNINODE = inode + ninode;
	fileNFILE = file + nfile;

	if ((bufclick = malloc(coremap, (size_t)(nbuf * btoc(MAXBSIZE)))) == 0)
		panic("buffers");
	namecache = name_cache;
	nchsize = NNAMECACHE;
	if (nchsize > ninode * 11 / 10)
		nchsize = ninode * 11 / 10;
	for (i = 0; i < NMOUNT; i++)
		mount[i].m_extern = &mount_ext[i];

	loginit();

	/* the callouts */
	callfree = callout;
	for (i = 1; i < ncallout; i++)
		callout[i-1].c_next = &callout[i];
}

/* The first C: the tables, the console, then 2.11BSD's main(). */
bsd_main()
{
	*(int *)kstack = KSTACK_MAGIC;
	pm_init();
	if (sizeof(struct user) > U_XCALL)	/* machine.h's u area layout */
		panic("u area");
	cninit();
	(void) spl0();
	main();
}

/* The 8253 at hz, on IRQ 0. */
clkstart()
{
	pit_init(hz);
	pic_enable(0);
}

/*
 * The time of day from the AT's clock, which keeps Greenwich time (as
 * QEMU's does unless told otherwise, and as 4.4BSD on the PC assumed);
 * 0 if it is not running.
 */
static
bcd(reg)
	int reg;
{
	register int v;

	v = cmos(reg);
	if ((cmos(0x0b) & 4) == 0)
		v = (v >> 4) * 10 + (v & 15);
	return (v);
}

time_t
toyclk()
{
	static char mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
	register int i, y;
	int sec, min, hour, day, mon, year;
	long days;
	time_t t;

	for (i = 0; i < 10000 && (cmos(0x0a) & 0x80); i++)
		;
	sec = bcd(0x00);
	min = bcd(0x02);
	hour = bcd(0x04);
	day = bcd(0x07);
	mon = bcd(0x08);
	year = bcd(0x09);
	if (mon < 1 || mon > 12 || day < 1 || day > 31)
		return (0);
	year += year < 70 ? 2000 : 1900;
	days = 0;
	for (y = 1970; y < year; y++)
		days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ?
		    366 : 365;
	for (i = 0; i < mon - 1; i++) {
		days += mdays[i];
		if (i == 1 && year % 4 == 0 &&
		    (year % 100 != 0 || year % 400 == 0))
			days++;
	}
	days += day - 1;
	t = days * 86400L + hour * 3600L + min * 60L + sec;
	return (t);
}

/*
 * Reboot or halt, as pdp/machdep2.c's boot(): write out what is dirty
 * unless told not to, then stop, or reset the machine through the
 * keyboard controller. Halting under QEMU ends it (isa-debug-exit).
 */
static	int waittime = -1;

boot(dev, howto)
	register dev_t dev;
	register int howto;
{
	register struct fs *fp;

	/*
	 * Force the root filesystem's superblock to be updated,
	 * so the date will be as current as possible after
	 * rebooting.
	 */
	if (fp = getfs(rootdev))
		fp->fs_fmod = 1;
	if ((howto&RB_NOSYNC)==0 && waittime < 0 && bfreelist[0].b_forw) {
		waittime = 0;
		printf("syncing disks... ");
		(void) _splnet();
		/*
		 * Release inodes held by texts before update.
		 */
		xumount(NODEV);
		sync();
		{ register struct buf *bp;
		  int iter, nbusy;

		  for (iter = 0; iter < 20; iter++) {
			nbusy = 0;
			for (bp = &buf[nbuf]; --bp >= buf; )
				if (bp->b_flags & B_BUSY)
					nbusy++;
			if (nbusy == 0)
				break;
			printf("%d ", nbusy);
			delay(10 * iter);
		  }
		}
		printf("done\n");
	}
	(void) _splhigh();
	{
		register int *sp;

		/* how deep any process's kernel stack has been */
		for (sp = (int *)kstack + 1; sp < (int *)kstack_top; sp++)
			if (*sp)
				break;
		printf("kernel stack: %d of %d bytes used\n",
		    (int)(kstack_top - (char *)sp), (int)(kstack_top - kstack));
	}
	if (howto & RB_HALT) {
		printf("halted\n");
		debug_exit(0);
	}
	printf("rebooting\n");
	outb(0x64, 0xfe);		/* the 8042 pulses reset */
	cpu_halt();
}

/* About ms milliseconds, with the clock running. */
delay(ms)
	int ms;
{
	register int t;

	t = lbolt;
	ms = ms * hz / 1000 + 1;
	while (ms > 0) {
		cpu_idle();
		if (lbolt != t) {
			t = lbolt;
			ms--;
		}
	}
}

/* Nothing to run: wait for an interrupt. */
idle()
{
	noproc = 1;
	cpu_idle();
}

/*
 * The FP-11's state at a switch. The 286 port's floating point is the
 * helpers' state in each program's own data segment (docs/ABI.md section
 * 8), so a switch has nothing to save; sendsig() saves it for a handler.
 */
savfp(fp)
	struct fps *fp;
{
}

restfp(fp)
	struct fps *fp;
{
}

/*
 * Send an interrupt to process, as pdp/machdep.c's sendsig(): a signal
 * frame on the user's stack (or its signal stack), the handler's address
 * in AX, and the process resumed at the trampoline its C library gave
 * sigaction (u_pcb.pcb_sigc), which calls the handler and then
 * sigreturn.
 *
 * The floating-point helpers' state is in the program's data, where
 * u.u_fpoff says; it goes at the top of the frame, so the handler may
 * use floating point (docs/ABI.md section 8). A program without the
 * helpers gets the shorter frame.
 */
sendsig(p, sig, mask)
	int (*p)();
	int sig;
	long mask;
{
	struct sigframe {
		int	sf_signum;
		int	sf_code;
		struct	sigcontext *sf_scp;
		struct	sigcontext sf_sc;
		struct	fps sf_fp;
	};
	struct sigframe sf;
	register struct sigcontext *scp = &sf.sf_sc;
	register int *regs;
	int oonstack;
	u_int len;
	caddr_t n;

	regs = u.u_ar0;
	len = sizeof(sf);
	if (u.u_fpoff == 0)
		len -= sizeof(sf.sf_fp);
	oonstack = u.u_sigstk.ss_flags & SA_ONSTACK;
	if ((u.u_psflags & SAS_ALTSTACK) &&
	    !(u.u_sigstk.ss_flags & SA_ONSTACK) &&
	    (u.u_sigonstack & sigmask(sig))) {
		n = u.u_sigstk.ss_base + u.u_sigstk.ss_size - len;
		u.u_sigstk.ss_flags |= SA_ONSTACK;
	} else
		n = (caddr_t)regs[RSP] - len;
	if (!(u.u_sigstk.ss_flags & SA_ONSTACK) &&
	    (u_int)n < (u_int)ctob(u.u_dsize)) {
		/* the stack is gone: stop the process in its tracks */
		fatalsig(SIGILL);
		return;
	}
	sf.sf_signum = sig;
	if (sig == SIGILL || sig == SIGFPE) {
		sf.sf_code = u.u_code;
		u.u_code = 0;
	} else
		sf.sf_code = 0;
	sf.sf_scp = (struct sigcontext *)(n + 6);
	scp->sc_onstack = oonstack;
	scp->sc_mask = mask;
	scp->sc_sp = regs[RSP];
	scp->sc_bp = regs[RBP];
	scp->sc_si = regs[RSI];
	scp->sc_di = regs[RDI];
	scp->sc_bx = regs[RBX];
	scp->sc_dx = regs[RDX];
	scp->sc_cx = regs[RCX];
	scp->sc_ax = regs[RAX];
	scp->sc_ip = regs[RIP];
	scp->sc_cs = regs[RCS];
	scp->sc_flags = regs[RFL];
	scp->sc_fpstate = 0;
	if (u.u_fpoff) {
		scp->sc_fpstate = n + (sizeof(sf) - sizeof(sf.sf_fp));
		if (copyin((caddr_t)u.u_fpoff, (caddr_t)&sf.sf_fp,
		    sizeof(sf.sf_fp))) {
			fatalsig(SIGILL);
			return;
		}
	}
	if (copyout((caddr_t)&sf, n, len)) {
		fatalsig(SIGILL);
		return;
	}
	regs[RAX] = (int)p;
	regs[RSP] = (int)n;
	regs[RIP] = (int)u.u_pcb.pcb_sigc;
	execcs();	/* the trampoline and handlers are in code segment 0 */
	regs[RFL] &= ~PSL_T;
}

/*
 * The end of a handler: the context sendsig() saved, checked so that it
 * cannot give the process privilege.
 */
sigreturn()
{
	struct a {
		struct sigcontext *scp;
	};
	struct sigcontext sc;
	struct fps fp;
	register struct sigcontext *scp = &sc;
	register int *regs = u.u_ar0;

	u.u_error = copyin((caddr_t)((struct a *)u.u_ap)->scp, (caddr_t)scp,
	    sizeof(*scp));
	if (u.u_error)
		return;
	if ((scp->sc_flags & PSL_USERCLR) != 0) {
		u.u_error = EINVAL;
		return;
	}
	if (scp->sc_fpstate && u.u_fpoff) {
		u.u_error = copyin((caddr_t)scp->sc_fpstate, (caddr_t)&fp,
		    sizeof(fp));
		if (u.u_error == 0)
			u.u_error = copyout((caddr_t)&fp, (caddr_t)u.u_fpoff,
			    sizeof(fp));
		if (u.u_error)
			return;
	}
	u.u_error = EJUSTRETURN;
	if (scp->sc_onstack & SA_ONSTACK)
		u.u_sigstk.ss_flags |= SA_ONSTACK;
	else
		u.u_sigstk.ss_flags &= ~SA_ONSTACK;
	u.u_procp->p_sigmask = scp->sc_mask & ~sigcantmask;
	regs[RSP] = scp->sc_sp;
	regs[RBP] = scp->sc_bp;
	regs[RSI] = scp->sc_si;
	regs[RDI] = scp->sc_di;
	regs[RBX] = scp->sc_bx;
	regs[RDX] = scp->sc_dx;
	regs[RCX] = scp->sc_cx;
	regs[RAX] = scp->sc_ax;
	regs[RIP] = scp->sc_ip;
	regs[RCS] = scp->sc_cs;	/* userret() keeps it only if it is ours */
	regs[RFL] = scp->sc_flags;
}

/*
 * The machine-dependent system calls, pdp/kern_pdp.c's. ucall and phys
 * gave a PDP-11 program the kernel's routines and the I/O page; the 286
 * configures its devices in the kernel, so both refuse, and nostk, which
 * gave up the stack for a 64K data space, cannot be had with the stack in
 * the data segment.
 */
ucall()
{
	u.u_error = EINVAL;
}

phys()
{
	u.u_error = EINVAL;
}

nostk()
{
	u.u_error = EINVAL;
}

/* Lock the process in core: the 286 never swaps, so only noted. */
lock()
{
	struct a {
		int	flag;
	};

	if (!suser())
		return;
	if (((struct a *)u.u_ap)->flag)
		u.u_procp->p_flag |= SULOCK;
	else
		u.u_procp->p_flag &= ~SULOCK;
}

/* fetch the word at iaddr from user I-space */
fetchi()
{
	struct a {
		caddr_t iaddr;
	};

	u.u_error = copyiin(((struct a *)u.u_ap)->iaddr,
	    (caddr_t)&u.u_r.r_val1, NBPW);
}

/* the floating point error registers after the last exception */
fperr()
{
	u.u_r.r_val1 = (int)u.u_fperr.f_fec;
	u.u_r.r_val2 = (int)u.u_fperr.f_fea;
}

cpu_sysctl(name, namelen, oldp, oldlenp, newp, newlen)
	int *name;
	u_int namelen;
	caddr_t oldp;
	size_t *oldlenp;
	caddr_t newp;
	size_t newlen;
{
	return (EOPNOTSUPP);
}

/* ------------------------------------------------- pdp/mch_xxx.s's C */

clrbuf(bp)
	register struct buf *bp;
{
	if (winbp == bp)
		bzero(bufwin, MAXBSIZE);
	else
		clear((memaddr)(bp->b_phys >> 6), (u_int)btoc(MAXBSIZE));
	bp->b_resid = 0;
}

/* ----------------------------------------- the buffer window (seg.h) */

/* What the window holds goes home, and the window is free. */
static
winflush()
{
	if (winbp) {
		kcopyout(bufwin, winbp->b_phys, MAXBSIZE);
		winbp = 0;
	}
}

caddr_t
bufmapin(bp)
	register struct buf *bp;
{
	if (winheld && winbp != bp) {
		winheld = 0;
		panic("mapin");
	}
	if (winbp != bp) {
		winflush();
		kcopyin(bp->b_phys, bufwin, MAXBSIZE);
		winbp = bp;
	}
	winheld = 1;
	return (bufwin);
}

/*
 * I/O on bp is about to start, or its data is wanted at home: the window
 * gives it up, writing it back first unless it is to be read over.
 */
bunmap(bp)
	register struct buf *bp;
{
	if (winbp != bp)
		return;
	if (bp->b_flags & B_READ)
		winbp = 0;
	else
		winflush();
	winheld = 0;
}

/* bp is to hold something else: the window forgets it. */
bufdrop(bp)
	struct buf *bp;
{
	if (winbp == bp) {
		winbp = 0;
		winheld = 0;
	}
}

/* One buffer's data to another's, neither of them mapped. */
bufcopy(from, to)
	register struct buf *from, *to;
{
	if (winbp == from)
		winflush();
	bufdrop(to);
	copy((memaddr)(from->b_phys >> 6), (memaddr)(to->b_phys >> 6),
	    (u_int)btoc(MAXBSIZE));
}

noop()
{
}

/*
 * scanc(size, str, table, mask): the number of bytes left in str,
 * counting the first whose entry in table has a bit of mask; 0 if none.
 */
scanc(size, cp, table, mask)
	register u_int size;
	register u_char *cp;
	u_char *table;
	int mask;
{
	while (size) {
		if (table[*cp++] & mask)
			break;
		size--;
	}
	return (size);
}

/* Every attribute VNOVAL: nothing to change (inode.h). */
vattr_null(vap)
	register struct vattr *vap;
{
	vap->va_mode = VNOVAL;
	vap->va_uid = VNOVAL;
	vap->va_gid = VNOVAL;
	vap->va_size = VNOVAL;
	vap->va_atime = VNOVAL;
	vap->va_mtime = VNOVAL;
	vap->va_flags = VNOVAL;
	vap->va_vaflags = 0;
}
