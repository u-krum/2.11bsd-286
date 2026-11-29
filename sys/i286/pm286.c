/*
 * pm286.c - the 286's protected-mode tables, and the PC's interrupt
 * controllers and interval timer.
 *
 * The loader leaves its own descriptor table, with the image's segments at
 * SEL_SEG_BASE + 8*n and an alias of the table itself at selector 0x08
 * (tools/run286/imageload.asm). pm_init() copies those descriptors into
 * the kernel's table (machine.h has its layout), adds the rest, loads it,
 * the interrupt table and the TSS, and programs the 8259s and the 8253.
 */

#include "param.h"
#include "machine.h"

struct desc {
	u16	d_limit;
	u16	d_lobase;
	u8	d_hibase;
	u8	d_access;
	u16	d_resv;		/* the 386's; zero on a 286 */
};

struct gate {
	u16	g_off;
	u16	g_sel;
	u8	g_count;
	u8	g_access;
	u16	g_resv;
};

struct pseudo {			/* what lgdt, lidt and sgdt read and write */
	u16	p_limit;
	u16	p_lobase;
	u16	p_hibase;
};

/* a 286 TSS: 22 words. Only the ring-0 stack, words 1 and 2, is used. */
static u16 tss[22];
static struct desc gdt[NGDT];
static struct gate idt[256];

extern vec0(), vec1(), vec2(), vec3(), vec4(), vec5(), vec6(), vec7();
extern vec8(), vec9(), vec10(), vec11(), vec12(), vec13(), vec14();
extern vec15(), vec16();
extern vecirq0(), vecirq1(), vecirq2(), vecirq3(), vecirq4(), vecirq5();
extern vecirq6(), vecirq7(), vecirq8(), vecirq9(), vecirq10(), vecirq11();
extern vecirq12(), vecirq13(), vecirq14(), vecirq15();
extern vecsys(), vecbad();

static int (*exc[17])() = {
	vec0, vec1, vec2, vec3, vec4, vec5, vec6, vec7,
	vec8, vec9, vec10, vec11, vec12, vec13, vec14, vec15, vec16
};
static int (*irq[16])() = {
	vecirq0, vecirq1, vecirq2, vecirq3, vecirq4, vecirq5, vecirq6,
	vecirq7, vecirq8, vecirq9, vecirq10, vecirq11, vecirq12, vecirq13,
	vecirq14, vecirq15
};

/* The physical address of a kernel data address. */
long
kvtophys(p)
	caddr_t p;
{
	long pa;

	pa = (long)kdata_hi << 16;
	pa += kdata_lo;
	pa += (u_int)p;
	return (pa);
}

/* Set descriptor sel to base pa, limit, access. */
setdesc(sel, pa, limit, access)
	u16 sel;
	long pa;
	u16 limit, access;
{
	register struct desc *d;

	d = &gdt[sel >> 3];
	d->d_limit = limit;
	d->d_lobase = loint(pa);
	d->d_hibase = hiint(pa);
	d->d_access = access;
	d->d_resv = 0;
}

static
setgate(vec, fn, access)
	int vec;
	int (*fn)();
	int access;
{
	register struct gate *g;

	g = &idt[vec];
	g->g_off = (u16)fn;
	g->g_sel = SEL_SEG_BASE;
	g->g_count = 0;
	g->g_access = access;
	g->g_resv = 0;
}

/*
 * The 8259s: IRQ 0-7 at vectors 0x20-0x27, 8-15 at 0x28-0x2f, everything
 * masked but the cascade; pic_enable() unmasks a line as its driver
 * attaches.
 */
static u16 picmask = 0xfffb;

static
pic_init()
{
	outb(0x20, 0x11);
	outb(0xa0, 0x11);
	outb(0x21, 0x20);
	outb(0xa1, 0x28);
	outb(0x21, 4);
	outb(0xa1, 2);
	outb(0x21, 1);
	outb(0xa1, 1);
	outb(0x21, picmask & 0xff);
	outb(0xa1, picmask >> 8);
}

pic_enable(line)
	int line;
{
	int s;

	s = splhigh();
	picmask &= ~(1 << line);
	outb(0x21, picmask & 0xff);
	outb(0xa1, picmask >> 8);
	splx(s);
}

/* The end of an interrupt from line: both controllers for the slave's. */
pic_eoi(line)
	int line;
{
	if (line >= 8)
		outb(0xa0, 0x20);
	outb(0x20, 0x20);
}

/* The 8253's counter 0 at hz interrupts a second, on IRQ 0. */
pit_init(rate)
	int rate;
{
	u_int div;

	div = (u_int)(1193182L / rate);
	outb(0x43, 0x34);
	outb(0x40, div & 0xff);
	outb(0x40, div >> 8);
}

pm_init()
{
	struct pseudo p;
	register int i;
	u16 n;
	long pa;

	/* the loader's segment descriptors, which ld's selectors name */
	sgdt(&p);
	n = p.p_limit + 1;
	if (n < SEL_SEG_BASE + 8 || n > SEL_SEG_BASE + 8 * IMGSEG_MAX)
		for (;;)
			cpu_halt();
	bzero((caddr_t)gdt, sizeof(gdt));
	xcopy(0x08, SEL_SEG_BASE, kdsel(), (u16)&gdt[SEL_SEG_BASE >> 3],
	    n - SEL_SEG_BASE);

	/* no process yet: user descriptors not present */
	setdesc(SEL_UCODE, 0L, 0, 0);
	setdesc(SEL_UDATA, 0L, 0, 0);
	setdesc(SEL_PHYS, 0L, 0xffff, ACC_KDATA);
	setdesc(SEL_PHYS2, 0L, 0xffff, ACC_KDATA);
	setdesc(SEL_DISK, 0L, 0xffff, ACC_KDATA);
	setdesc(SEL_UIDATA, 0L, 0, 0);

	/* the ring-0 stack a trap from ring 3 switches to */
	bzero((caddr_t)tss, sizeof(tss));
	tss[1] = (u16)kstack_top;
	tss[2] = kdsel();
	setdesc(SEL_TSS, kvtophys((caddr_t)tss), sizeof(tss) - 1, ACC_TSS);

	p.p_limit = sizeof(gdt) - 1;
	pa = kvtophys((caddr_t)gdt);
	p.p_lobase = loint(pa);
	p.p_hibase = hiint(pa);
	lgdt(&p);
	reload();
	ltr(SEL_TSS);

	/*
	 * Interrupt gates throughout, so a handler starts with interrupts
	 * off, as a PDP-11 interrupt raised the priority; the system call
	 * gate is a trap gate at DPL 3, the only one ring 3 may use.
	 */
	for (i = 0; i < 256; i++)
		setgate(i, vecbad, ACC_INTGATE);
	for (i = 0; i < 17; i++)
		setgate(i, exc[i], ACC_INTGATE);
	for (i = 0; i < 16; i++)
		setgate(0x20 + i, irq[i], ACC_INTGATE);
	setgate(0x80, vecsys, ACC_UTRAPGATE);
	p.p_limit = sizeof(idt) - 1;
	pa = kvtophys((caddr_t)idt);
	p.p_lobase = loint(pa);
	p.p_hibase = hiint(pa);
	lidt(&p);

	pic_init();
}

/*
 * The running process's descriptors: its code at cpa, climit long, with
 * access cacc (0 if it has none), and its data and stack at dpa. sureg()
 * (vm286.c) calls this with what estabur() worked out.
 */
gdt_user(cpa, climit, cacc, dpa, dlimit)
	long cpa, dpa;
	u16 climit, cacc, dlimit;
{
	setdesc(SEL_UCODE, cpa, climit, cacc);
	setdesc(SEL_UIDATA, cpa, climit, cacc ? ACC_KDATA : 0);
	setdesc(SEL_UDATA, dpa, dlimit, dpa ? 0xf2 : 0);
}

/*
 * Code segment n (1 up) of the running process at pa, limit long, with
 * access (0 if it has none).
 */
gdt_cseg(n, pa, limit, access)
	int n;
	long pa;
	u16 limit, access;
{
	setdesc(SEL_UCODE1 + 8 * (n - 1), pa, limit, access);
}

/* Aim UIDATA, which gdt_user() put on code segment 0, at another. */
gdt_uidata(pa, limit)
	long pa;
	u16 limit;
{
	setdesc(SEL_UIDATA, pa, limit, ACC_KDATA);
}

/* Aim window sel (SEL_PHYS, SEL_PHYS2 or SEL_DISK) at physical address pa. */
window(sel, pa)
	u16 sel;
	long pa;
{
	setdesc(sel, pa, 0xffff, ACC_KDATA);
}
