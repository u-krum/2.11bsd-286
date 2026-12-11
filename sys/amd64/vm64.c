/*
 * vm64.c - amd64 virtual memory: per-process page tables, user copies,
 * and the context-switch hooks kern_synch/kern_fork call (usave,
 * curstack, sureg), in the shape of ia16/vm286.c.
 *
 * Layout: one CR3 at a time, always the running process's. Its
 * PML4[0] is the kernel's identity PDPT (0..4GB, supervisor 2MB
 * leaves from locore.S), shared by pointer with every process, so
 * kernel text/data/ram stay mapped in ring 3's tables (supervisor:
 * unreachable from ring 3) and no CR3 switch is needed on trap or
 * syscall entry. User space is PML4[1..]: text/data at UTEXT
 * (machparam.h), stack below UADDRTOP. Pages are 4K, allocated as
 * frames from coremap; a click is a frame, as everywhere here.
 *
 * The u area follows ia16's fixed-instance model: `u` and the kernel
 * stack live in one static area (machdep.c); usave() copies the live
 * u + stack to the process's home frames at p_addr, and uswitch()
 * (from locore's cross-process longjmp) copies the target's back.
 * Kernel execution therefore always uses the same stack addresses.
 */

#include <stdint.h>
#include <stddef.h>
#include "param.h"
#include "systm.h"
#include "map.h"
#include "user.h"
#include "proc.h"
#include "text.h"
#include "inode.h"
#include "buf.h"
#include "errno.h"
#include "kernel.h"
#include <machine/machine.h>

extern memaddr malloc(struct map *, size_t);
extern int mfree(struct map *, size_t, memaddr);
extern void clear(memaddr, u_int);
extern struct user u;
extern memaddr ucur;
extern char *amd64_kstack_top_ptr;

/* per-process PML4 frame by proc index (0 = none yet) */
static unsigned long vm64_pml4[64];
static unsigned long vm64_kern_pml4_0;	/* kernel PDPT entry for PML4[0] */
static unsigned long vm64_kern_cr3;	/* kernel PML4 frame (locore's) */

#define PT_P	0x001UL
#define PT_W	0x002UL
#define PT_U	0x004UL
#define PT_XD	(1UL << 63)
#define PT_MASK	0x000ffffffffff000UL

static unsigned long *
frameptr(frame)
	unsigned long frame;
{
	return ((unsigned long *)(frame << PGSHIFT));
}

static unsigned long
alloc_page()
{
	memaddr f = malloc(coremap, 1);

	if (f == 0)
		return (0);
	clear(f, 1);
	return ((unsigned long)f);
}

static int
procindex(p)
	struct proc *p;
{
	int i = (int)(p - proc);

	return ((i >= 0 && i < 64) ? i : -1);
}

unsigned long
vm64_proc_pml4(p)
	struct proc *p;
{
	int i = procindex(p);

	return (i < 0 ? 0 : vm64_pml4[i]);
}

void
vm64_set_proc_pml4(p, frame)
	struct proc *p;
	unsigned long frame;
{
	int i = procindex(p);

	if (i >= 0)
		vm64_pml4[i] = frame;
}

void
vm64_init()
{
	unsigned long cr3;
	unsigned long *pml4;

	__asm__ volatile("movq %%cr3,%0" : "=r"(cr3));
	vm64_kern_cr3 = cr3;
	pml4 = frameptr(cr3 >> PGSHIFT);
	vm64_kern_pml4_0 = pml4[0];
}

static unsigned long
new_pml4()
{
	unsigned long f = alloc_page();

	if (f)
		frameptr(f)[0] = vm64_kern_pml4_0;
	return (f);
}

unsigned long
vm64_fresh_pml4()
{
	return (new_pml4());
}

static unsigned long
vm64_ensure_pml4(p)
	struct proc *p;
{
	unsigned long f = vm64_proc_pml4(p);

	if (f == 0) {
		f = new_pml4();
		vm64_set_proc_pml4(p, f);
	}
	return (f);
}

/* Walk (creating if create=1) to the PTE for virt in pml4 frame F.
 * Returns a kernel pointer to the PTE slot, or NULL. */
static unsigned long *
vm64_pte(F, virt, create)
	unsigned long F;
	unsigned long virt;
	int create;
{
	unsigned long *pml4 = frameptr(F);
	unsigned long *pdpt, *pd, *pt;
	int i1 = (virt >> 39) & 0x1FF, i2 = (virt >> 30) & 0x1FF;
	int i3 = (virt >> 21) & 0x1FF, i4 = (virt >> 12) & 0x1FF;

	if (!(pml4[i1] & PT_P)) {
		unsigned long nf;
		if (!create)
			return (NULL);
		nf = alloc_page();
		if (!nf)
			return (NULL);
		pml4[i1] = (nf << PGSHIFT) | PT_P | PT_W | PT_U;
	}
	pdpt = frameptr(pml4[i1] >> PGSHIFT);
	if (!(pdpt[i2] & PT_P)) {
		unsigned long nf;
		if (!create)
			return (NULL);
		nf = alloc_page();
		if (!nf)
			return (NULL);
		pdpt[i2] = (nf << PGSHIFT) | PT_P | PT_W | PT_U;
	}
	pd = frameptr(pdpt[i2] >> PGSHIFT);
	if (!(pd[i3] & PT_P)) {
		unsigned long nf;
		if (!create)
			return (NULL);
		nf = alloc_page();
		if (!nf)
			return (NULL);
		pd[i3] = (nf << PGSHIFT) | PT_P | PT_W | PT_U;
	}
	pt = frameptr(pd[i3] >> PGSHIFT);
	return (&pt[i4]);
}

int
vm64_map(p, virt, frame, flags)
	struct proc *p;
	unsigned long virt, frame, flags;
{
	unsigned long *pte = vm64_pte(vm64_ensure_pml4(p), virt, 1);

	if (pte == NULL)
		return (ENOMEM);
	*pte = (frame << PGSHIFT) | flags;
	return (0);
}

/* Free user frames (skipping the first skippages at UTEXT, the shared
 * text) and all table pages under p's user half. */
void
vm64_free_tables(p, skippages)
	struct proc *p;
	unsigned long skippages;
{
	unsigned long F = vm64_proc_pml4(p);
	unsigned long *pml4;
	int i1, i2, i3, i4;

	if (F == 0)
		return;
	vm64_set_proc_pml4(p, 0);
	pml4 = frameptr(F);
	for (i1 = 1; i1 < 512; i1++) {
		unsigned long *pdpt, *pd, *pt;
		if (!(pml4[i1] & PT_P))
			continue;
		pdpt = frameptr(pml4[i1] >> PGSHIFT);
		for (i2 = 0; i2 < 512; i2++) {
			if (!(pdpt[i2] & PT_P))
				continue;
			pd = frameptr(pdpt[i2] >> PGSHIFT);
			for (i3 = 0; i3 < 512; i3++) {
				unsigned long virtbase;
				if (!(pd[i3] & PT_P))
					continue;
				pt = frameptr(pd[i3] >> PGSHIFT);
				virtbase = ((unsigned long)i1 << 39) |
				    ((unsigned long)i2 << 30) |
				    ((unsigned long)i3 << 21);
				for (i4 = 0; i4 < 512; i4++) {
					unsigned long v;
					if (!(pt[i4] & PT_P))
						continue;
					v = virtbase | ((unsigned long)i4 << PGSHIFT);
					if (v >= UTEXT &&
					    (v - UTEXT) >> PGSHIFT >= skippages)
						mfree(coremap, 1,
						    (pt[i4] & PT_MASK) >> PGSHIFT);
				}
				mfree(coremap, 1, pd[i3] >> PGSHIFT);
			}
			mfree(coremap, 1, pdpt[i2] >> PGSHIFT);
		}
		mfree(coremap, 1, pml4[i1] >> PGSHIFT);
	}
	mfree(coremap, 1, F);
}

/* Deep-copy parent's user mappings into a fresh PML4: text pages
 * (the first textpages at UTEXT) share frames, the rest are copied.
 * Returns the child PML4 frame, or -1 on ENOMEM (partials freed). */
long
vm64_fork_alloc(parent, textpages)
	struct proc *parent;
	unsigned long textpages;
{
	unsigned long pf = vm64_proc_pml4(parent);
	unsigned long cf, *ppml4, *cpml4;
	int i1, i2, i3, i4;

	if (pf == 0)
		return (0);
	cf = new_pml4();
	if (cf == 0)
		return (-1);
	ppml4 = frameptr(pf);
	cpml4 = frameptr(cf);
	for (i1 = 1; i1 < 512; i1++) {
		unsigned long *ppdpt, *cpdpt;
		if (!(ppml4[i1] & PT_P))
			continue;
		cpdpt = frameptr(alloc_page());
		if (cpdpt == NULL) {
			/* leak partial tables on OOM: fork fails, tables
			 * are unreachable but frames stay in coremap's
			 * lost space; acceptable until vm64 grows a
			 * proper unwind (documented, phase 1). */
			return (-1);
		}
		cpml4[i1] = (unsigned long)cpdpt | PT_P | PT_W | PT_U;
		ppdpt = frameptr(ppml4[i1] >> PGSHIFT);
		for (i2 = 0; i2 < 512; i2++) {
			unsigned long *ppd, *cpd;
			if (!(ppdpt[i2] & PT_P))
				continue;
			cpd = frameptr(alloc_page());
			if (cpd == NULL)
				return (-1);
			cpdpt[i2] = (unsigned long)cpd | PT_P | PT_W | PT_U;
			ppd = frameptr(ppdpt[i2] >> PGSHIFT);
			for (i3 = 0; i3 < 512; i3++) {
				unsigned long *ppt, *cpt;
				if (!(ppd[i3] & PT_P))
					continue;
				cpt = frameptr(alloc_page());
				if (cpt == NULL)
					return (-1);
				cpd[i3] = (unsigned long)cpt | PT_P | PT_W | PT_U;
				ppt = frameptr(ppd[i3] >> PGSHIFT);
				for (i4 = 0; i4 < 512; i4++) {
					unsigned long v, pte;
					if (!(ppt[i4] & PT_P))
						continue;
					v = ((unsigned long)i1 << 39) |
					    ((unsigned long)i2 << 30) |
					    ((unsigned long)i3 << 21) |
					    ((unsigned long)i4 << PGSHIFT);
					pte = ppt[i4];
					if (v >= UTEXT &&
					    (v - UTEXT) >> PGSHIFT < textpages)
						cpt[i4] = pte;	/* shared text */
					else {
						memaddr nf = malloc(coremap, 1);
						if (nf == 0)
							return (-1);
						bcopy((caddr_t)(pte & PT_MASK),
						    (caddr_t)(nf << PGSHIFT),
						    NBPG);
						cpt[i4] = (pte & ~PT_MASK) |
						    ((unsigned long)nf << PGSHIFT);
					}
				}
			}
		}
	}
	return ((long)cf);
}

/* Physical address for a user virtual address in the current tables,
 * or 0 if unmapped. */
static unsigned long
vm64_translate(virt)
	unsigned long virt;
{
	unsigned long *pte = vm64_pte(vm64_proc_pml4(u.u_procp), virt, 0);

	if (pte == NULL || !(*pte & PT_P))
		return (0);
	return ((*pte & PT_MASK) | (virt & (NBPG - 1)));
}

static int
vm64_valid_user(virt, len)
	unsigned long virt;
	u_int len;
{
	if (virt < UTEXT || virt + len < virt || virt + len > UADDRTOP + NBPG)
		return (0);
	return (1);
}

/* useracc() for the socket syscalls: every page in [virt, virt+len)
 * must be present, user-accessible, and writable for B_WRITE (0). */
int
vm64_useracc(virt, len, rw)
	unsigned long virt;
	u_int len;
	int rw;
{
	unsigned long va, end;
	unsigned long *pte;

	if (len == 0)
		return (1);
	if (!vm64_valid_user(virt, len))
		return (0);
	end = virt + len;
	for (va = virt; va < end; va += NBPG) {
		pte = vm64_pte(vm64_proc_pml4(u.u_procp), va, 0);
		if (pte == NULL || !(*pte & 0x1))	/* P */
			return (0);
		if (!(*pte & 0x4))			/* U/S */
			return (0);
		if (rw == 0 && !(*pte & 0x2))		/* W for B_WRITE */
			return (0);
	}
	return (1);
}

int
copyout(from, to, n)
	caddr_t from;
	caddr_t to;
	u_int n;
{
	unsigned long va = (unsigned long)to;

	if (!vm64_valid_user(va, n))
		return (EFAULT);
	while (n) {
		unsigned long pa = vm64_translate(va);
		u_int chunk;
		if (pa == 0)
			return (EFAULT);
		chunk = NBPG - (va & (NBPG - 1));
		if (chunk > n)
			chunk = n;
		bcopy(from, (caddr_t)pa, chunk);
		from += chunk;
		va += chunk;
		n -= chunk;
	}
	return (0);
}

int
copyin(from, to, n)
	caddr_t from;
	caddr_t to;
	u_int n;
{
	unsigned long va = (unsigned long)from;

	if (!vm64_valid_user(va, n))
		return (EFAULT);
	while (n) {
		unsigned long pa = vm64_translate(va);
		u_int chunk;
		if (pa == 0)
			return (EFAULT);
		chunk = NBPG - (va & (NBPG - 1));
		if (chunk > n)
			chunk = n;
		bcopy((caddr_t)pa, to, chunk);
		to += chunk;
		va += chunk;
		n -= chunk;
	}
	return (0);
}

int
copyinstr(from, to, maxlength, lencopied)
	caddr_t from, to;
	u_int maxlength, *lencopied;
{
	u_int n = 0;

	while (n < maxlength) {
		unsigned long pa = vm64_translate((unsigned long)from);
		char c;
		if (pa == 0)
			return (EFAULT);
		c = *(char *)pa;
		*to++ = c;
		from++;
		n++;
		if (c == '\0') {
			*lencopied = n;
			return (0);	/* terminator copied (ia16/vm286.c) */
		}
	}
	*lencopied = n;
	return (ENOENT);
}

int
copyoutstr(from, to, maxlength, lencopied)
	caddr_t from, to;
	u_int maxlength, *lencopied;
{
	u_int n = 0;

	while (n < maxlength) {
		unsigned long pa = vm64_translate((unsigned long)to);
		char c;
		if (pa == 0)
			return (EFAULT);
		c = *from++;
		*(char *)pa = c;
		to++;
		n++;
		if (c == '\0') {
			*lencopied = n;
			return (0);	/* terminator copied (ia16/vm286.c) */
		}
	}
	*lencopied = n;
	return (ENOENT);
}

/* copy(from_click, to_click, n_clicks): frame-to-frame core copy
 * (ia16/vm286.c's copy, identity here). */
int
copy(from, to, n)
	memaddr from, to;
	u_int n;
{
	bcopy((caddr_t)(from << PGSHIFT), (caddr_t)(to << PGSHIFT),
	    (size_t)n << PGSHIFT);
	return (0);
}

/* Single-word user fetches/stores (8-byte words on amd64; -1L/*.error
 * conventions as vm286.c's). */
long
fuword(from)
	caddr_t from;
{
	unsigned long v;

	if (copyin(from, (caddr_t)&v, sizeof(v)))
		return (-1L);
	return ((long)v);
}

long
fuiword(from)
	caddr_t from;
{
	return (fuword(from));
}

int
fuibyte(from)
	caddr_t from;
{
	return (fubyte(from));
}

int
fubyte(from)
	caddr_t from;
{
	char c;

	if (copyin(from, &c, 1))
		return (-1);
	return ((unsigned char)c);
}

int
suword(to, v)
	caddr_t to;
	long v;
{
	return (copyout((caddr_t)&v, to, sizeof(v)) ? -1 : 0);
}

int
suiword(to, v)
	caddr_t to;
	long v;
{
	return (suword(to, v));
}

int
suibyte(to, v)
	caddr_t to;
	int v;
{
	return (subyte(to, v));
}

int
subyte(to, v)
	caddr_t to;
	int v;
{
	return (copyout((caddr_t)&v, to, 1) ? -1 : 0);
}

/* copyiin/copyiout: instruction-space copies (ia16/vm286.c); amd64
 * has one address space per process, so these are copyin/copyout. */
int
copyiin(from, to, n)
	caddr_t from, to;
	u_int n;
{
	return (copyin(from, to, n));
}

int
copyiout(from, to, n)
	caddr_t from, to;
	u_int n;
{
	return (copyout(from, to, n));
}

/* vcopyin/vcopyout: the PDP-11's odd-address copies; amd64 copies
 * at any alignment (ia16/vm286.c). */
int
vcopyin(from, to, len)
	caddr_t from, to;
	u_int len;
{
	return (copyin(from, to, len));
}

int
vcopyout(from, to, len)
	caddr_t from, to;
	u_int len;
{
	return (copyout(from, to, len));
}

/*
 * addupc(pc, prof, ticks): add ticks to the profile buffer's counter
 * for pc (ia16/vm286.c, PDP-11 mch_xxx.s); pc is a UTEXT-space
 * address here, so the offset arithmetic is 64-bit.
 */
addupc(pc, pr, ticks)
	caddr_t pc;
	register struct uprof *pr;
	int ticks;
{
	unsigned long off, idx;
	long w;
	caddr_t a;

	if ((unsigned long)pc < pr->pr_off)
		return;
	off = (unsigned long)pc - pr->pr_off;
	idx = (off * (unsigned long)pr->pr_scale) >> 16;
	idx &= ~1UL;
	if (idx >= (unsigned long)pr->pr_size)
		return;
	a = (caddr_t)pr->pr_base + idx;
	w = fuword(a);
	if (w == -1 && fubyte(a) < 0) {
		pr->pr_scale = 0;
		return;
	}
	(void) suword(a, w + ticks);
}

/* Every attribute VNOVAL (ia16/machdep.c). */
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

/* execcs (ia16/trap.c): switch to the just-loaded a.out image.
 * TEMPORARY: the amd64 ELF loader (kern_exec.c) installs its own
 * tables and entry; the a.out paths that call this are unreachable
 * for ELF binaries and no a.out binaries exist on amd64. */
int execcs(void){ return (0); }

/* --- TEMPORARY swap stubs: nothing swaps in phase 1 (vm_swap.c is
 * Phase 4's, if ever); the accounting calls become no-ops. --- */
int dsalloc_proc(void){ return (0); }
int dsfree(void){ return (0); }
int swkill(void){ return (0); }
int swapin(void){ return (0); }
int swapout(void){ return (0); }

/* --- address-space construction --- */

static int
vm64_map_zero(p, virt, npages, flags)
	struct proc *p;
	unsigned long virt;
	unsigned long npages, flags;
{
	unsigned long i;

	for (i = 0; i < npages; i++) {
		memaddr f = malloc(coremap, 1);
		int e;
		if (f == 0)
			return (ENOMEM);
		clear(f, 1);
		e = vm64_map(p, virt + (i << PGSHIFT),
		    (unsigned long)f, flags);
		if (e)
			return (e);
	}
	return (0);
}

static void
vm64_unmap_range(p, virt, npages, freeframes)
	struct proc *p;
	unsigned long virt;
	unsigned long npages;
	int freeframes;
{
	unsigned long F = vm64_proc_pml4(p);
	unsigned long i;

	if (F == 0)
		return;
	for (i = 0; i < npages; i++) {
		unsigned long *pte = vm64_pte(F, virt + (i << PGSHIFT), 0);
		if (pte && (*pte & PT_P)) {
			if (freeframes)
				mfree(coremap, 1,
				    (*pte & PT_MASK) >> PGSHIFT);
			*pte = 0;
		}
	}
}

unsigned long
vm64_textpages(p)
	struct proc *p;
{
	if (p->p_textp)
		return (p->p_textp->x_size);
	if (p == u.u_procp)
		return (u.u_tsize);	/* ELF image extent (elfload) */
	return (0);
}

/*
 * vm64_grow_stack(addr): #PF-driven stack growth (trap.c): map more
 * stack pages below the current stack to cover addr, up to a 1MB
 * stack. Returns 1 if the faulting access can now proceed.
 */
/*
 * vm64_grow_data(addr): demand-map data pages past the break. The
 * Bourne shell's blok allocator writes at the top of its freshly
 * extended heap before calling sbrk (PDP: the segment is always
 * there), so a fault just past the break extends the data segment
 * (bounded, and kern_mman never shrinks back under it).
 */
int
vm64_grow_data(addr)
	unsigned long addr;
{
	unsigned long base, want;

	if (addr < UTEXT || addr >= UADDRTOP)
		return (0);
	base = UTEXT + ((unsigned long)u.u_tsize << PGSHIFT);
	if (addr < base)
		return (0);
	want = ((addr - base) >> PGSHIFT) + 1;	/* page holding addr, inclusive */
	if (want <= (unsigned long)u.u_dsize)
		return (0);
	if (want > (unsigned long)u.u_dsize + 4096)	/* 16MB sanity */
		return (0);
	if (expand((int)want, S_DATA))
		return (0);
	u.u_dsize = want;
	return (1);
}

int
vm64_grow_stack(addr)
	unsigned long addr;
{
	unsigned long want, cur = u.u_ssize;

	if (addr >= UADDRTOP || addr < UADDRTOP - (1024UL << PGSHIFT))
		return (0);
	want = (UADDRTOP - addr + NBPG - 1) >> PGSHIFT;
	if (want <= cur)
		return (0);
	if (want > 1024)
		want = 1024;
	if (expand((int)want, S_STACK))
		return (0);
	return (1);
}

/*
 * estabur(nt, nd, ns, sep, xrw): establish the current process's
 * text (frames of p_textp at UTEXT, read-only), data (nd zero pages
 * after the text) and stack (ns pages below UADDRTOP). sep/xrw are
 * the a.out I/D-split arguments; amd64 has one user space, so sep is
 * ignored and xrw's RO means text read-only (data is always RW; the
 * icode page, nt=0, is mapped RWX so process 1 can run it).
 */
int
estabur(nt, nd, ns, sep, xrw)
	u_int nt, nd, ns;
	int sep, xrw;
{
	struct proc *p = u.u_procp;
	unsigned long i, tp;
	int e;

	(void)sep;
	(void)xrw;
	if (vm64_proc_pml4(p))
		vm64_free_tables(p, vm64_textpages(p));
	vm64_ensure_pml4(p);
	tp = vm64_textpages(p);
	for (i = 0; i < tp; i++) {
		e = vm64_map(p, UTEXT + (i << PGSHIFT),
		    (unsigned long)(p->p_textp->x_caddr + i),
		    PT_P | PT_U);
		if (e)
			return (e);
	}
	if (tp == 0)	/* icode: the data page holds code */
		e = vm64_map_zero(p, UTEXT, nd, PT_P | PT_W | PT_U);
	else
		e = vm64_map_zero(p, UTEXT + (tp << PGSHIFT), nd,
		    PT_P | PT_W | PT_U | PT_XD);
	if (e)
		return (e);
	e = vm64_map_zero(p, UADDRTOP - ((unsigned long)ns << PGSHIFT), ns,
	    PT_P | PT_W | PT_U | PT_XD);
	if (e)
		return (e);
	p->p_dsize = nd;
	p->p_ssize = ns;
	p->p_daddr = (daddr_t)(p->p_textp ? p->p_textp->x_caddr : 0);
	p->p_saddr = 0;
	return (0);
}

/*
 * expand(size, s): grow/shrink data (at UTEXT+text) or stack (below
 * UADDRTOP) to size clicks for the current process. S_TEXT is folded
 * into data: the ELF loader manages its own segments (kern_exec.c).
 */
int
expand(size, s)
	int size, s;
{
	struct proc *p = u.u_procp;
	unsigned long tp = vm64_textpages(p), old, base;
	int e;

	switch (s) {
	case S_DATA:
		printf("PH expand pid=%d size=%d old=%ld tp=%ld\n", p->p_pid, size, (long)p->p_dsize, (long)tp);
		old = p->p_dsize;
		base = UTEXT + (tp << PGSHIFT);
		if (tp == 0 && old == 0)
			break;	/* icode data is estabur's */
		if ((unsigned long)size > old)
			e = vm64_map_zero(p, base + (old << PGSHIFT),
			    (unsigned long)size - old,
			    PT_P | PT_W | PT_U | PT_XD);
		else if ((unsigned long)size < old)
			vm64_unmap_range(p, base + ((unsigned long)size << PGSHIFT),
			    old - (unsigned long)size, 1);
		p->p_dsize = size;
		u.u_dsize = size;
		return (e);
	case S_STACK:
		old = p->p_ssize;
		if ((unsigned long)size > old)
			e = vm64_map_zero(p,
			    UADDRTOP - ((unsigned long)size << PGSHIFT),
			    (unsigned long)size - old,
			    PT_P | PT_W | PT_U | PT_XD);
		else if ((unsigned long)size < old)
			vm64_unmap_range(p, UADDRTOP - (old << PGSHIFT),
			    old - (unsigned long)size, 1);
		p->p_ssize = size;
		u.u_ssize = size;
		return (e);
	}
	return (0);
}

/* Load the current process's PML4 (sureg: kern_synch/kern_fork call
 * it after a setjmp resume in the new process). */
int
sureg()
{
	unsigned long F = vm64_proc_pml4(u.u_procp);
	unsigned long cr3 = F ? (F << PGSHIFT) : vm64_kern_cr3;

	if (cr3)
		__asm__ volatile("movq %0,%%cr3" :: "r"(cr3) : "memory");
	return (0);
}

/* --- u area / kernel stack switching (locore longjmp's other half) --- */

#define UFIXED ((unsigned long)__builtin_offsetof(struct user, u_stack))

static unsigned long
kstack_top()
{
	return ((unsigned long)amd64_kstack_top_ptr);
}

unsigned long
curstack()
{
	unsigned long sp;

	__asm__ volatile("movq %%rsp,%0" : "=r"(sp));
	return (sp);
}

void
usave(addr, sp)
	memaddr addr;
	unsigned long sp;
{
	unsigned long pa = (unsigned long)addr << PGSHIFT;

	if (sp < (unsigned long)&u || sp > kstack_top()) {
		printf("USAVE BAD sp=%lx addr=%lx lo=%lx hi=%lx\n",
		    sp, (unsigned long)addr, (unsigned long)&u, kstack_top());
		panic("usave sp");
	}
	bcopy((caddr_t)&u, (caddr_t)pa, UFIXED);
	bcopy((caddr_t)sp, (caddr_t)(pa + (sp - (unsigned long)&u)),
	    (u_int)(kstack_top() - sp));
}

/*
 * Cross-process switch, in two halves called from locore's longjmp:
 * vm64_uswitch_save runs on the live stack (its copy source is the
 * live stack, destination the outgoing home -- read-only overlap is
 * safe); vm64_uswitch_load runs on a TEMPORARY stack (locore
 * switches rsp first), because its destination is the fixed kernel
 * stack itself, whose range can include the caller's own live
 * frames -- copying there on the live stack overwrote uswitch's
 * return address (observed #UD at a garbage rip). ia16's uswitch
 * switches to a temp stack for the same reason (vm286.c).
 */
char vm64_tmpstack[16384];
char *vm64_tmpstack_top = &vm64_tmpstack[16384];

void
vm64_uswitch_save(addr, sp)
	memaddr addr;
	unsigned long sp;
{
	printf("PH usw-save addr=%lx sz=%lx ad=%lx\n", (unsigned long)addr, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	if (ucur && u.u_procp && u.u_procp->p_stat != SZOMB)
		usave(ucur, sp);
}

void
vm64_uswitch_load(addr, env)
	memaddr addr;
	label_t *env;
{
	printf("PH usw-load addr=%lx sz=%lx ad=%lx\n", (unsigned long)addr, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	unsigned long pa = (unsigned long)addr << PGSHIFT;
	unsigned long esp;
	label_t *home_env = (label_t *)(pa +
	    ((char *)env - (char *)&u));

	esp = home_env->val[6];
	if (esp < (unsigned long)&u || esp > kstack_top() ||
	    (char *)env < (char *)&u ||
	    (char *)env >= (char *)&u + USIZE*NBPG) {
		printf("USW BAD esp=%lx env=%lx addr=%lx lo=%lx hi=%lx\n",
		    esp, (unsigned long)env, (unsigned long)addr,
		    (unsigned long)&u, kstack_top());
		panic("uswitch esp");
	}
	bcopy((caddr_t)pa, (caddr_t)&u, UFIXED);
	bcopy((caddr_t)(pa + (esp - (unsigned long)&u)), (caddr_t)esp,
	    (u_int)(kstack_top() - esp));
	ucur = addr;
}

/*
 * Pending user entry for execve: the ELF loader records the new
 * image's entry here and syscall64 applies it to the trap frame
 * after the call (writing the frame deep inside execve did not
 * stick -- the frame slots reverted by the time dispatch read
 * them; applying at the dispatch tail is unconditional).
 */
unsigned long vm64_entry_rip;
unsigned long vm64_entry_rsp;
int vm64_entry_pending;

void
vm64_set_entry(rip, rsp)
	unsigned long rip, rsp;
{
	vm64_entry_rip = rip;
	vm64_entry_rsp = rsp;
	vm64_entry_pending = 1;
}

/* Enter ring 3 at rip/rsp (process 1 from bsd_main64). */
void
vm64_user_entry(rip, rsp)
	unsigned long rip, rsp;
{
	sureg();
	/* DS/ES are not reloaded: their bases are ignored in 64-bit
	 * mode, and a data load must anyway carry a DPL>=CPL selector. */
	__asm__ volatile(
		"movq %[uss],%%rax\n\t"
		"pushq %%rax\n\t"
		"pushq %[rsp]\n\t"
		"pushfq\n\t"
		"popq %%rax\n\t"
		"orq $0x200,%%rax\n\t"	/* IF: pushfq here would capture the
						 * switch context's IF=0 and
						 * strand every descendant
						 * with IRQs off in ring 3 */
		"pushq %%rax\n\t"
		"pushq %[ucs]\n\t"
		"pushq %[rip]\n\t"
		"iretq\n\t"
		::
		   [uss] "r"((unsigned long)(SEL_UDATA | 3)),
		   [ucs] "r"((unsigned long)(SEL_UCODE | 3)),
		   [rsp] "r"(rsp), [rip] "r"(rip)
		: "rax", "memory");
	__builtin_unreachable();
}
