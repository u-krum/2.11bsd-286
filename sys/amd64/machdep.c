/*
 * amd64 machine layer: descriptor/interrupt tables, the 8259s and the
 * 8253, the spl family, the CMOS time of day, and boot(). Mirrors
 * sys/ia16/pm286.c + machdep.c in shape; the descriptor machinery is
 * replaced by long-mode GDT/IDT entries (docs/AMD64.md SS2, SS6).
 */

#include <stdint.h>
#include "param.h"
#include <machine/machine.h>
#include <machine/psl.h>
#include "systm.h"
#include "map.h"
#include "user.h"	/* before proc.h: time.h/resource.h for P_realtimer/P_ru */
#include "proc.h"

extern memaddr malloc(struct map *, size_t);
extern int mfree(struct map *, size_t, memaddr);
extern int printf(char *, ...);
extern int loginit();
extern int ahci_init();
extern void vm64_init();
extern long ahci_size();
#include "text.h"
#include "inode.h"
#include "file.h"
#include "callout.h"
#include "kernel.h"
#include "reboot.h"
#include "errno.h"
#include "mount.h"
#include "namei.h"
#include "buf.h"

extern void early_puts(const char *);
extern void early_putdec(uint64_t);
extern void early_puthex(uint64_t);
extern char _end;		/* link64.ld: first byte past the kernel */

size_t	physmem;		/* clicks of core, to the top of the highest */
int	winheld;		/* seg.h window state: never held on amd64 */
char	version[] = "2.11BSD for amd64 (development)\n";
unsigned long bootmem_top;	/* top usable byte, set by bsd_main64()
				 * from the MB2 map before main(); startup()
				 * stays no-arg, as upstream's */
dev_t	bootdev = NODEV;	/* the loader passes no boot device */
caddr_t	bootcsr;
int	boothowto = RB_DFLTROOT;

/*
 * The current user area. ia16 keeps one instance and copies it to/from
 * per-process core at a switch (vm286.c usave/ucur); amd64 Phase 4's
 * vm64 keeps the same shape (u fixed, ucur its frame), with per-process
 * page tables instead of a copy. Process 0's frame is malloc'd by
 * main() into ucur; the instance itself is static here.
 */
/*
 * The fixed u instance and the kernel stack are one area, as on ia16
 * (u at a fixed place, stack above it): usave/uswitch (vm64.c) copy
 * both to and from the process's home frames, offsets preserved.
 * `u` is an alias for the first member so &u is the area base.
 */
struct uarea {
	struct user u;
	char kstack[16384];
};
struct uarea uarea __attribute__((aligned(16))) = { 0 };
/* the `u` every TU externs is uarea's first member (assembler alias:
 * a C alias attribute collides with user.h's extern declaration) */
__asm__(".globl u\n\t.set u, uarea");
char *amd64_kstack_top_ptr = &uarea.kstack[16384];
memaddr	ucur;

/* Per-CPU syscall state (single CPU): GS base points here in the
 * kernel (KERNEL_GS_BASE); swapgs exchanges it with the user's 0. */
struct amd64_cpu0 {
	unsigned long kstack;	/* kernel stack top */
	unsigned long tmp;	/* syscall entry's saved user rsp */
} amd64_cpu0;

/* icode/szicode are defined in locore.S (the real seed image). */

/* inb/outb: machine.h's inlines. */

/* --- spl: every level above 0 is interrupts off, as on ia16. Each
 * returns the rflags word, whose IF bit splx() tests to restore. --- */
static int
pushfq(void)
{
	unsigned long f;
	__asm__ volatile("pushfq\n\tpopq %0" : "=r"(f));
	return ((int)f);
}
int splhigh(void){ int f = pushfq(); __asm__ volatile("cli"); return (f); }
int spl0(void){ int f = pushfq(); __asm__ volatile("sti"); return (f); }
int splbio(void){ return (splhigh()); }
int spltty(void){ return (splhigh()); }
int splimp(void){ return (splhigh()); }
int splclock(void){ return (splhigh()); }
int splnet(void){ return (splhigh()); }
int splsoftclock(void){ return (splhigh()); }
int spl7(void){ return (splhigh()); }
int spl6(void){ return (splhigh()); }
int spl5(void){ return (splhigh()); }
int spl4(void){ return (splhigh()); }
int splx(int s)
{
	if (s & PSL_I)
		__asm__ volatile("sti");
	else
		__asm__ volatile("cli");
	return (s);
}

/* AF_UNIX attach (init_main.c calls this on amd64): bring up the
 * mbuf pools and register the unix domain. There is no INET. */
int netattach(void)
{
	extern int mbinit(), domaininit();
	extern int netoff;

	mbinit();
	domaininit();
	netoff = 0;	/* socket syscalls gate on this (init_main.c: =1) */
	return (0);
}

#include "mbuf.h"

/* domaininit's null-domain hook (nothing to null on amd64). */
void null_init(void)
{
}

/* netcopyout (ia16/netglue.c): copy min(*len, m_len) bytes of an
 * mbuf to user space; returns copyout's error. */
int netcopyout(m, to, len)
	struct mbuf *m;
	char *to;
	int *len;
{
	if (*len > m->m_len)
		*len = m->m_len;
	return (copyout(mtod(m, caddr_t), to, (u_int)*len));
}

/* useracc for the socket syscalls (vm64 page walk). */
int useracc(addr, len, rw)
	caddr_t addr;
	u_int len;
	int rw;
{
	extern int vm64_useracc();

	return (vm64_useracc((unsigned long)addr, len, rw));
}

/* ufavail (ia16/netglue.c): free descriptor slots in this process. */
int ufavail(void)
{
	register int i, avail = 0;

	for (i = 0; i < NOFILE; i++)
		if (u.u_ofile[i] == NULL)
			avail++;
	return (avail);
}

/* Raw-IP protosw stubs: uipc_proto.c's unixsw names these, but
 * there is no INET on amd64; creating a raw socket fails cleanly
 * in socreate's domain search instead. */
int raw_init(void) { return (EAFNOSUPPORT); }
int raw_input(void) { return (EAFNOSUPPORT); }
int raw_ctlinput(void) { return (EAFNOSUPPORT); }
int raw_usrreq(void) { return (EAFNOSUPPORT); }

/* --- 8259s: IRQ0-7 at vectors 0x20-0x27, 8-15 at 0x28-0x2f, all
 * masked but the cascade until pic_enable(). As ia16/pm286.c. --- */
static unsigned picmask = 0xfffb;

static void
wrmsr64(msr, val)
	uint32_t msr;
	uint64_t val;
{
	register uint32_t _msr __asm__("ecx") = msr;
	register uint32_t _lo __asm__("eax") = (uint32_t)val;
	register uint32_t _hi __asm__("edx") = (uint32_t)(val >> 32);

	__asm__ volatile("wrmsr" :: "r"(_msr), "a"(_lo), "d"(_hi));
}

static void
pic_init(void)
{
	outb(0x20, 0x11); outb(0xa0, 0x11);
	outb(0x21, 0x20); outb(0xa1, 0x28);
	outb(0x21, 4);    outb(0xa1, 2);
	outb(0x21, 1);    outb(0xa1, 1);
	outb(0x21, picmask & 0xff);
	outb(0xa1, (picmask >> 8) & 0xff);
}
void
pic_enable(int line)
{
	int s = splhigh();
	picmask &= ~(1U << line);
	outb(0x21, picmask & 0xff);
	outb(0xa1, (picmask >> 8) & 0xff);
	splx(s);
}
void
pic_eoi(int line)
{
	if (line >= 8)
		outb(0xa0, 0x20);
	outb(0x20, 0x20);
}

/* --- 8253 counter 0 at hz interrupts a second, on IRQ 0. --- */
static void
pit_init(int rate)
{
	unsigned div = 1193182U / (unsigned)rate;
	outb(0x43, 0x34);
	outb(0x40, div & 0xff);
	outb(0x40, (div >> 8) & 0xff);
}
void
clkstart(void)
{
	pit_init(hz);
	pic_enable(0);
}

/* --- CMOS time of day, ported from ia16/machdep.c (bcd/toyclk) --- */
static int
cmos(int reg)
{
	outb(0x70, (uint8_t)reg);
	return (inb(0x71));
}
static int
bcd(int reg)
{
	int v = cmos(reg);
	if ((cmos(0x0b) & 4) == 0)
		v = (v >> 4) * 10 + (v & 15);
	return (v);
}
long
toyclk(void)
{
	static const char mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
	int i, y, sec, min, hour, day, mon, year;
	long days, t;

	for (i = 0; i < 10000 && (cmos(0x0a) & 0x80); i++)
		;
	sec = bcd(0x00); min = bcd(0x02); hour = bcd(0x04);
	day = bcd(0x07); mon = bcd(0x08); year = bcd(0x09);
	if (mon < 1 || mon > 12 || day < 1 || day > 31 || hour > 23 || min > 59 || sec > 60)
		return (0);
	year += year < 70 ? 2000 : 1900;
	days = 0;
	for (y = 1970; y < year; y++)
		days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
	for (i = 0; i < mon - 1; i++) {
		days += mdays[i];
		if (i == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
			days++;
	}
	days += day - 1;
	t = days * 86400L + hour * 3600L + min * 60L + sec;
	return (t);
}

/* --- tables: IDT and the TSS descriptor --- */
struct idt_entry {
	uint16_t off_lo;
	uint16_t sel;
	uint8_t ist;
	uint8_t attr;	/* 0x8e: present, DPL0, interrupt gate */
	uint16_t off_mid;
	uint32_t off_hi;
	uint32_t reserved;
};
static struct idt_entry idt[256];

/* exact hardware layout (rsp0 at offset 4: the struct must be
 * packed, or the compiler pads reserved0 to 8 and the CPU reads
 * the stack pointer from the wrong slot -- #SS on ring-3 delivery) */
struct tss64 {
	uint32_t reserved0;
	uint64_t rsp0, rsp1, rsp2;
	uint64_t reserved1;
	uint64_t ist1, ist2, ist3, ist4, ist5, ist6, ist7;
	uint64_t reserved2;
	uint16_t reserved3;
	uint16_t iopb_off;
} __attribute__((packed));
static struct tss64 tss;
extern unsigned long long gdt[];		/* locore.S (.data) */
extern void syscall_entry(void);

extern void vec0(void), vec1(void), vec2(void), vec3(void), vec4(void);
extern void vec5(void), vec6(void), vec7(void), vec8(void), vec9(void);
extern void vec10(void), vec11(void), vec12(void), vec13(void), vec14(void);
extern void vec15(void), vec16(void), vec17(void), vec18(void), vec19(void);
extern void vec20(void), vec21(void), vec22(void), vec23(void), vec24(void);
extern void vec25(void), vec26(void), vec27(void), vec28(void), vec29(void);
extern void vec30(void), vec31(void);
extern void vecirq0(void), vecirq1(void), vecirq2(void), vecirq3(void);
extern void vecirq4(void), vecirq5(void), vecirq6(void), vecirq7(void);
extern void vecirq8(void), vecirq9(void), vecirq10(void), vecirq11(void);
extern void vecirq12(void), vecirq13(void), vecirq14(void), vecirq15(void);
extern void vecbad(void);

static void
setgate(int vec, void (*fn)(void))
{
	struct idt_entry *g = &idt[vec];
	uint64_t a = (uint64_t)(uintptr_t)fn;
	g->off_lo = a & 0xffff;
	g->sel = SEL_KCODE;
	g->ist = 0;
	g->attr = 0x8e;
	g->off_mid = (a >> 16) & 0xffff;
	g->off_hi = (a >> 32) & 0xffffffffULL;
	g->reserved = 0;
}

void
pm_init64(void)
{
	int i;
	struct { uint16_t limit; uint64_t base; } __attribute__((packed)) pseudo;
	static void (*const exc[32])(void) = {
		vec0, vec1, vec2, vec3, vec4, vec5, vec6, vec7,
		vec8, vec9, vec10, vec11, vec12, vec13, vec14, vec15,
		vec16, vec17, vec18, vec19, vec20, vec21, vec22, vec23,
		vec24, vec25, vec26, vec27, vec28, vec29, vec30, vec31
	};
	static void (*const irq[16])(void) = {
		vecirq0, vecirq1, vecirq2, vecirq3, vecirq4, vecirq5, vecirq6,
		vecirq7, vecirq8, vecirq9, vecirq10, vecirq11, vecirq12, vecirq13,
		vecirq14, vecirq15
	};
	uint64_t lim, base;

	for (i = 0; i < 256; i++)
		setgate(i, vecbad);
	for (i = 0; i < 32; i++)
		setgate(i, exc[i]);
	/* #DB/#BP can be raised by ring-3 instructions (int1/int3), and
	 * a software interrupt needs gate DPL >= CPL or delivery itself
	 * becomes #GP -- the classic DPL3 breakpoint gate. */
	idt[1].attr = 0xEE;
	idt[3].attr = 0xEE;
	for (i = 0; i < 16; i++)
		setgate(0x20 + i, irq[i]);

	/* TSS: ring-3 traps land on rsp0 (the boot kernel stack). Fill the
	 * two descriptor slots locore.S left zero in the GDT. */
	for (i = 0; i < (int)sizeof(tss) / 8; i++)
		((uint64_t *)&tss)[i] = 0;
	tss.rsp0 = (uint64_t)(uintptr_t)amd64_kstack_top_ptr;
	tss.iopb_off = sizeof(tss);
	lim = sizeof(tss) - 1;
	base = (uint64_t)(uintptr_t)&tss;
	gdt[SEL_TSS >> 3] =
		(lim & 0xffff) |
		((base & 0xffff) << 16) |
		(((base >> 16) & 0xff) << 32) |
		((uint64_t)ACC_TSS << 40) |
		(((lim >> 16) & 0xf) << 48) |
		(((base >> 24) & 0xff) << 56);
	gdt[(SEL_TSS >> 3) + 1] = base >> 32;
	__asm__ volatile("ltr %w0" :: "r"((unsigned short)SEL_TSS));

	/* syscall entry: STAR (user CS = sel+16, SS = sel+8 for
	 * sysretq on this QEMU, so 0x1B: CS 0x2B, SS 0x23; see
	 * machine.h's GDT map), LSTAR = entry,
	 * SFMASK clears IF in the kernel, EFER.SCE|NXE, GS bases. */
	amd64_cpu0.kstack = (uint64_t)(uintptr_t)amd64_kstack_top_ptr;
	{
		uint64_t entry = (uint64_t)(uintptr_t)syscall_entry;
		uint64_t star = (entry & 0xffffffffULL) |
		    ((uint64_t)SEL_KCODE << 32) | (0x1BULL << 48);
		uint32_t elo, ehi;
		wrmsr64(0xC0000081U, star);
		wrmsr64(0xC0000082U, entry);
		wrmsr64(0xC0000084U, 0x200U);		/* SFMASK: IF */
		__asm__ volatile("rdmsr" : "=a"(elo), "=d"(ehi) : "c"(0xC0000080U));
		wrmsr64(0xC0000080U, ((uint64_t)ehi << 32 | elo) | 0x801U);	/* EFER SCE|NXE */
		wrmsr64(0xC0000102U, (uint64_t)(uintptr_t)&amd64_cpu0);
	}
	pseudo.limit = sizeof(idt) - 1;
	pseudo.base = (uint64_t)(uintptr_t)idt;
	__asm__ volatile("lidt %0" :: "m"(pseudo));

	pic_init();
}

/* --- startup(): seed the coremap from the Multiboot2 memory top.
 * The kernel is identity-mapped; free core is every page from the end
 * of the kernel image (_end, linker-provided) to the top of usable
 * RAM the bootloader reported. One span for now: the q35/512MB map has
 * no hole above 2MB; per-region seeding comes with Phase 4's vm64. --- */
#define	NNAMECACHE	64
static struct namecache name_cache[NNAMECACHE];
static struct xmount mount_ext[NMOUNT];

void
clear(memaddr addr, u_int count)
{
	volatile unsigned char *p;
	if (addr < (memaddr)(((unsigned long)&_end + NBPG - 1) >> PGSHIFT)) {
		printf("CLEARLOW addr=%lx count=%d ret=%lx\n", (unsigned long)addr, count, (unsigned long)__builtin_return_address(0));
		panic("clear low");
	}
	if (addr > 0x100000)
		printf("clear: bogus addr=%lx count=%d ret=%lx\n", (unsigned long)addr, count, (unsigned long)__builtin_return_address(0));
	p = (volatile unsigned char *)(addr << PGSHIFT);
	unsigned long n = (unsigned long)count << PGSHIFT;

	while (n--)
		*p++ = 0;
}

void
startup()
{
	memaddr kerntop = btoc((unsigned long)&_end);
	memaddr top = bootmem_top >> PGSHIFT;
	int i;

	vm64_init();
	printf("\n%s", version);

	physmem = (size_t)top;
	clear(kerntop, (u_int)(top - kerntop));
	mfree(coremap, (size_t)(top - kerntop), kerntop);
	maxmem = (u_int)(top - kerntop);

	/* table end pointers, as ia16/machdep.c startup() */
	procNPROC = proc + nproc;
	textNTEXT = text + ntext;
	inodeNINODE = inode + ninode;
	fileNFILE = file + nfile;

	/* the name cache and mount extensions live in the kernel data
	 * segment here, as ia16/machdep.c has them (there is no seg5) */
	namecache = name_cache;
	nchsize = NNAMECACHE;
	if (nchsize > ninode * 11 / 10)
		nchsize = ninode * 11 / 10;
	for (i = 0; i < NMOUNT; i++)
		mount[i].m_extern = &mount_ext[i];

	/* the callouts (pointer walk: GCC -O2 miscompiles the
	 * indexed form into a single iteration at this call site) */
	{
		struct callout *cp;

		callfree = callout;
		for (cp = callout; cp < &callout[ncallout - 1]; cp++)
			cp->c_next = cp + 1;
		callout[ncallout - 1].c_next = 0;
	}

	loginit();

	/* buffer data area, as ia16/machdep.c startup(): bufclick is
	 * defined in init_main.c; identity map makes bufhome() arithmetic */
	if ((bufclick = malloc(coremap, (size_t)(nbuf * btoc(MAXBSIZE)))) == 0)
		panic("buffers");

	printf("mem: %D KB conventional\n", ctob((long)(top - kerntop)) / 1024);
	if (ahci_init())
		printf("hd0: %D sectors\n", ahci_size());
}

/* Kernel-to-physical copies (ia16/vm286.c's kcopyin/kcopyout): under
 * the identity map the physical address is the pointer. */
int
kcopyout(from, pa, n)
	caddr_t from;
	long pa;
	u_int n;
{
	char *to = (char *)(unsigned long)pa;

	while (n--)
		*to++ = *from++;
	return (0);
}

int
kcopyin(pa, to, n)
	long pa;
	caddr_t to;
	u_int n;
{
	const char *from = (const char *)(unsigned long)pa;

	while (n--)
		*to++ = *from++;
	return (0);
}

/* --- TEMPORARY stubs, replaced when their real files land: the tty
 * entry points from tty.c (Phase 4), and cnputc from cons.c (Phase 3;
 * COM1-direct until then). printf/panic are subr_prf.c's; sleep/wakeup
 * are kern_synch.c's; xumount/xuncore are vm_text.c's — all linked. --- */




/* --- buffer data ops (ia16/machdep.c's window functions, identity
 * here: no window to hold, nothing to flush; plan Phase 1). --- */
int
bufdrop(bp)
	struct buf *bp;
{
	(void)bp;
	return (0);
}

int
bunmap(bp)
	struct buf *bp;
{
	(void)bp;
	return (0);
}

int
clrbuf(bp)
	struct buf *bp;
{
	char *p = (char *)(unsigned long)bp->b_phys;	/* data at b_phys */
	int n = MAXBSIZE;

	while (n--)
		*p++ = 0;
	bp->b_resid = 0;
	return (0);
}

int
bufcopy(from, to)
	struct buf *from, *to;
{
	bcopy((caddr_t)(unsigned long)from->b_phys,
	    (caddr_t)(unsigned long)to->b_phys, MAXBSIZE);
	return (0);
}

/* ia16 asm spelling of the spl family (vm_sched.c's _spl0/_splhigh). */
int _spl0(void){ return (spl0()); }
int _splhigh(void){ return (splhigh()); }
int noop(void){ return (0); }

/* FP state: kernel is -mno-sse; user FP state is Phase 4's problem
 * (ia16/machdep.c's savfp/restfp are likewise empty). */
int savfp(void){ return (0); }
int restfp(void){ return (0); }
int _splnet(void){ return (splnet()); }
int _splsoftclock(void){ return (splsoftclock()); }

/* machdep-owned sysctl/cpu state (ia16/machdep.c): cputype reads 286
 * there; amd64 reports its own value via the same slot. */
int cputype = 64;

int
cpu_sysctl(name, namelen, oldp, oldlenp, newp, newlen)
	int *name;
	u_int namelen;
	caddr_t oldp;
	size_t *oldlenp;
	caddr_t newp;
	size_t newlen;
{
	(void)name; (void)namelen; (void)oldp; (void)oldlenp;
	(void)newp; (void)newlen;
	return (EOPNOTSUPP);
}

/* ia16/machdep.c's syscall stubs, mirrored: phys is EINVAL (ptrace
 * is Phase 4), lock just notes the flag, nostk/ucall are EINVAL,
 * fetchi copies a word from instruction space, fperr reports the
 * saved FP error fields. sigreturn awaits sendsig (Phase 4). */
int phys(void){ u.u_error = EINVAL; return (0); }
int lock(void){ u.u_error = EINVAL; return (0); }
int nostk(void){ u.u_error = EINVAL; return (0); }
int ucall(void){ u.u_error = EINVAL; return (0); }
/* sigreturn is trap.c's (with sendsig). */
/* regloc[] (the frame-slot table) is defined in trap.c, as ia16's
 * is in its machdep.c (systm.h declares it). */

int
fetchi()
{
	struct a {
		caddr_t iaddr;
	};

	u.u_error = copyin(((struct a *)u.u_ap)->iaddr,
	    (caddr_t)&u.u_r.r_val1, sizeof(long));
	return (0);
}

int
fperr()
{
	u.u_r.r_val1 = (long)u.u_fperr.f_fec;
	u.u_r.r_val2 = (long)u.u_fperr.f_fea;
	return (0);
}

int
idle(void)
{
	noproc = 1;
	__asm__ volatile("sti\n\thlt");
	return (0);
}

/* --- boot(): sync is Phase 4's; for now the skeleton stops. --- */
void
boot(int dev, int howto)
{
	(void)dev; (void)howto;
	__asm__ volatile("cli");
	for (;;)
		__asm__ volatile("hlt");
}
