/*
 * pm8086.c - real-mode interrupt and segment state for the 8086 kernel.
 */

#include "param.h"
#include "machine.h"
#include "../machine/seg.h"

u16 user_cs[NCSEG];
u16 user_ds;

extern vec0(), vec1(), vec2(), vec3(), vec4(), vec5(), vec6(), vec7();
extern vec8(), vec9(), vec10(), vec11(), vec12(), vec13(), vec14();
extern vec15(), vec16();
extern vecirq0(), vecirq1(), vecirq2(), vecirq3(), vecirq4(), vecirq5();
extern vecirq6(), vecirq7(), vecirq8(), vecirq9(), vecirq10(), vecirq11();
extern vecirq12(), vecirq13(), vecirq14(), vecirq15();
extern vecsys(), vecbad();
extern code_seg();
extern ivset();

static int (*exc[17])() = {
	vec0, vec1, vec2, vec3, vec4, vec5, vec6, vec7,
	vec8, vec9, vec10, vec11, vec12, vec13, vec14, vec15, vec16
};
static int (*irq[16])() = {
	vecirq0, vecirq1, vecirq2, vecirq3, vecirq4, vecirq5,
	vecirq6, vecirq7, vecirq8, vecirq9, vecirq10, vecirq11,
	vecirq12, vecirq13, vecirq14, vecirq15
};

static u16 picmask = 0xfffb;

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

pic_eoi(line)
	int line;
{
	if (line >= 8)
		outb(0xa0, 0x20);
	outb(0x20, 0x20);
}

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
	register int i;
	u16 cs;

	cs = code_seg();
	for (i = 0; i < 256; i++)
		ivset(i, (u16)vecbad, cs);
	for (i = 0; i < 17; i++)
		ivset(i, (u16)exc[i], cs);
	for (i = 0; i < 16; i++)
		ivset(0x20 + i, (u16)irq[i], cs);
	ivset(0x80, (u16)vecsys, cs);
	pic_init();
}

gdt_user(cpa, climit, cacc, dpa, dlimit)
	long cpa, dpa;
	u16 climit, cacc, dlimit;
{
	user_cs[0] = (u16)(cpa >> 4);
	user_ds = (u16)(dpa >> 4);
}

gdt_cseg(n, pa, limit, access)
	int n;
	long pa;
	u16 limit, access;
{
	if (n > 0 && n < NCSEG)
		user_cs[n] = access ? (u16)(pa >> 4) : 0;
}

gdt_uidata(pa, limit)
	long pa;
	u16 limit;
{
}

window(sel, pa)
	u16 sel;
	long pa;
{
}
