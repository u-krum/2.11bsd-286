/*
 * amd64 traps, interrupts and system calls, from the ia16/trap.c
 * shape: locore.S stubs build the reg.h frame and call here.
 * Exceptions are reported on the early serial console and halt (a
 * delivered fault must never triple-fault silently) until Phase 4
 * gives #PF a vm64 handler; IRQ0 is the clock (hardclock), IRQ1
 * the keyboard and IRQ4 the serial port once cons.c lands; the
 * syscall instruction enters through syscall64() below.
 */

#include "param.h"
#include <machine/machine.h>
#include <machine/reg.h>
#include <machine/psl.h>
#include "systm.h"
#include "map.h"
#include "user.h"
#include "proc.h"
#include "kernel.h"
#include "signalvar.h"

extern void early_puts(const char *s);
extern void early_putdec(unsigned long v);
extern void early_puthex(unsigned long v);
extern void pic_eoi(int line);

unsigned long ticks64;

/* ptrace register offsets in the reg.h frame (ia16/machdep.c). */
char	regloc[] = { R0, R1, R2, R3, R4, R5, R6, R7, RPS };

static const char *const excnames[32] = {
	"#DE divide", "#DB debug", "#NMI", "#BP breakpoint", "#OF overflow",
	"#BR bound", "#UD invalid opcode", "#NM no FPU", "#DF double fault",
	"#CSO coprocessor overrun", "#TS invalid TSS", "#NP not present",
	"#SS stack", "#GP general protection", "#PF page fault", "?15",
	"#MF FPU error", "#AC alignment", "#MC machine check", "#XM SIMD",
	"#VE virtualization", "#CP control protection", "?22", "?23",
	"?24", "?25", "?26", "?27", "#HV hypervisor", "#VC VMM comm",
	"#SX security", "?31"
};

void
trap64(struct reg *f)
{
	unsigned long vec = f->r_vec;

	if (vec == 3) {		/* breakpoint: report and return. x86 pushes
				 * the rip of the NEXT instruction for int3,
				 * so there is nothing to step over (incrementing
				 * lands mid-instruction: #UD). */
		early_puts("trap64: breakpoint at rip=0x");
		early_puthex(f->r_rip);
		early_puts("\n");
		return;
	}
	if (vec >= 32 && vec < 48) {
		int line = (int)(vec - 32);
		int ps = (int)f->r_rflags;
		if ((f->r_cs & 3) == 3)
			ps |= PSL_CURMOD;
		/* Spurious IRQ7: EOI would clear IRQ0's in-service bit
		 * (highest priority) and kill the timer. Check ISR. */
		if (line == 7) {
			outb(0x20, 0x0B);
			if ((inb(0x20) & 0x80) == 0)
				return;
		}
		pic_eoi(line);
		if (line == 0) {
			ticks64++;
			hardclock(0, 0, 0, 0, 0, 0, (void *)f->r_rip, ps);
		} else if (line == 4) {
			comintr();	/* serial console input (cons.c) */
		}
		return;
	}
	if (vec == 14 && (f->r_cs & 3) == 3) {
		/* ring-3 page fault: grow the stack into it if that is
		 * all it is (kern_mman grow()'s amd64 form); anything
		 * else is a user SIGSEGV (ia16/trap.c), not a kernel
		 * halt: the process dies, the machine lives. copyin/
		 * copyout never fault (they return EFAULT), so no
		 * kernel-side cases arise. */
		unsigned long cr2;
		__asm__ volatile("movq %%cr2,%0" : "=r"(cr2));
		if (vm64_grow_stack(cr2) || vm64_grow_data(cr2))
			return;
		psignal(u.u_procp, SIGSEGV);
		if (u.u_signal[SIGSEGV] == SIG_DFL ||
		    u.u_signal[SIGSEGV] == SIG_IGN)
			exit(SIGSEGV);
		postsig(SIGSEGV);
		return;
	}
	if (vec == 6 && (f->r_cs & 3) == 3) {
		psignal(u.u_procp, SIGILL);
		if (u.u_signal[SIGILL] == SIG_DFL ||
		    u.u_signal[SIGILL] == SIG_IGN)
			exit(SIGILL);	/* postsig would core(): PDP layout */
		postsig(SIGILL);
		return;
	}
	early_puts("trap64: pid=");
	early_putdec(u.u_procp ? (unsigned long)u.u_procp->p_pid : 0);
	early_puts(" ");
	early_puts(vec < 32 ? excnames[vec] : "bad vector");
	early_puts(" vec=");
	early_putdec(vec);
	early_puts(" err=0x");
	early_puthex(f->r_err);
	early_puts(" rip=0x");
	early_puthex(f->r_rip);
	early_puts(" cs=0x");
	early_puthex(f->r_cs);
	if (vec == 14) {
		unsigned long cr2;
		__asm__ volatile("movq %%cr2,%0" : "=r"(cr2));
		early_puts(" cr2=0x");
		early_puthex(cr2);
	}
	early_puts(" rflags=0x");
	early_puthex(f->r_rflags);
	early_puts(" rax=0x");
	early_puthex(f->rax);
	early_puts(" rdi=0x");
	early_puthex(f->rdi);
	early_puts(" rsi=0x");
	early_puthex(f->rsi);
	early_puts(" -- halting (no handler yet)\n");
	{
		extern unsigned long long gdt[];
		int gi;
		early_puts("gdt:");
		for (gi = 0; gi < 7; gi++) {
			early_puts(" ");
			early_puthex((unsigned long)gdt[gi]);
		}
		early_puts("\n");
	}
	__asm__ volatile("cli");
	for (;;)
		__asm__ volatile("hlt");
}

/*
 * System call dispatch (docs/AMD64.md SS3): number in rax, args in
 * rdi rsi rdx r10 r8 r9, result in rax, error as -errno. Mirrors
 * ia16/trap.c's syscall(): u.u_arg is filled from the frame (sy_call
 * handlers read it through their struct a layouts, LP64-natural),
 * u.u_error carries the result convention, ERESTART re-executes.
 */
extern int nsysent;
extern int vm64_grow_stack(unsigned long);
extern int vm64_grow_data(unsigned long);
extern unsigned long vm64_entry_rip, vm64_entry_rsp;
extern int vm64_entry_pending;

/* nosys (ia16/trap.c): unimplemented syscall numbers raise SIGSYS. */
int
nosys()
{
	if (u.u_signal[SIGSYS] == SIG_IGN || u.u_signal[SIGSYS] == SIG_HOLD)
		u.u_error = EINVAL;
	psignal(u.u_procp, SIGSYS);
	return (0);
}
extern int setjmp(void *);

void
syscall64(struct reg *f)
{
	register struct sysent *callp;
	int code;
	long args[6];

	u.u_fpsaved = 0;
	u.u_ar0 = (unsigned long *)f;
	u.u_error = 0;
	code = (int)f->rax;
	if (code == 59) printf("PH sys59 pid=%d sz=%lx ad=%lx\n", u.u_procp->p_pid, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
	if ((unsigned)code >= (unsigned)nsysent)
		callp = &sysent[0];	/* indir (illegal) */
	else
		callp = &sysent[code];
	args[0] = (long)f->rdi;
	args[1] = (long)f->rsi;
	args[2] = (long)f->rdx;
	args[3] = (long)f->r10;
	args[4] = (long)f->r8;
	args[5] = (long)f->r9;
	bcopy((caddr_t)args, (caddr_t)u.u_arg, sizeof(args));
	u.u_ap = u.u_arg;
	u.u_r.r_val1 = 0;
	u.u_r.r_val2 = f->rdx;
	if (u.u_error == 0 && setjmp(&u.u_qsave) == 0) {
		int (*call)(long, long, long, long, long, long) =
		    (int (*)(long, long, long, long, long, long))callp->sy_call;
		(void)call(args[0], args[1], args[2], args[3], args[4], args[5]);
	}
	if (vm64_entry_pending) {
		f->r_rip = vm64_entry_rip;
		f->r_rsp = vm64_entry_rsp;
		vm64_entry_pending = 0;
	}
	switch (u.u_error) {
	case 0:
		f->r_rflags &= ~PSL_C;
		f->rax = (unsigned long)u.u_r.r_val1;
		f->rdx = (unsigned long)u.u_r.r_val2;
		break;
	case ERESTART:
		f->r_rip -= 2;		/* the syscall instruction */
		f->rax = (unsigned long)code;
		break;
	case EJUSTRETURN:
		break;
	default:
		f->r_rflags |= PSL_C;
		f->rax = (unsigned long)(long)-u.u_error;
		break;
	}
	/* pending caught/stop signals are delivered on the way out
	 * (ia16 trap.c's userret tail; postsig/sendsig rewrite the
	 * frame and clear the pending bit -- issignal alone never
	 * delivers, which loops CURSIG forever). */
	{
		int sig;
		while ((sig = CURSIG(u.u_procp)) != 0)
			postsig(sig);
	}
	printf("PH sysret pid=%d code=%d sz=%lx ad=%lx\n", u.u_procp->p_pid, code, (unsigned long)coremap[0].m_map[0].m_size, (unsigned long)coremap[0].m_map[0].m_addr);
}

/*
 * sendsig/sigreturn (ia16/machdep.c's, for the amd64 frame): the
 * handler is reached through the user trampoline sigaction installs
 * (u.u_pcb.pcb_sigc, catcher in rax), which calls it with
 * (signo, code, scp) and then sigreturns. FP state is not saved
 * (sc_fpstate = 0): the kernel is -mno-sse and user FP state is
 * Phase 4 polish.
 */
struct sigframe64 {
	long	sf_signum;
	long	sf_code;
	struct sigcontext *sf_scp;
	struct sigcontext sf_sc;
};

sendsig(p, sig, mask)
	int (*p)();
	int sig;
	long mask;
{
	struct sigframe64 sf;
	register struct sigcontext *scp = &sf.sf_sc;
	register unsigned long *regs;
	int oonstack;
	unsigned long len, n;

	regs = u.u_ar0;
	len = sizeof(sf);
	oonstack = u.u_sigstk.ss_flags & SA_ONSTACK;
	if ((u.u_psflags & SAS_ALTSTACK) &&
	    !(u.u_sigstk.ss_flags & SA_ONSTACK) &&
	    (u.u_sigonstack & sigmask(sig))) {
		n = u.u_sigstk.ss_base + u.u_sigstk.ss_size - len;
		u.u_sigstk.ss_flags |= SA_ONSTACK;
	} else
		n = regs[RSP] - len;
	if (!(u.u_sigstk.ss_flags & SA_ONSTACK) &&
	    n < stackbas(u.u_ssize)) {
		fatalsig(SIGILL);	/* the stack is gone */
		return;
	}
	sf.sf_signum = sig;
	if (sig == SIGILL || sig == SIGFPE) {
		sf.sf_code = u.u_code;
		u.u_code = 0;
	} else
		sf.sf_code = 0;
	sf.sf_scp = (struct sigcontext *)(n + offsetof(struct sigframe64, sf_sc));
	scp->sc_onstack = oonstack;
	scp->sc_mask = (unsigned long)mask;
	scp->sc_ax = regs[RAX];
	scp->sc_bx = regs[RBX];
	scp->sc_cx = regs[RCX];
	scp->sc_dx = regs[RDX];
	scp->sc_si = regs[RSI];
	scp->sc_di = regs[RDI];
	scp->sc_bp = regs[RBP];
	scp->sc_sp = regs[RSP];
	scp->sc_ip = regs[RIP];
	scp->sc_flags = regs[RFL];
	scp->sc_r8 = regs[RR8];
	scp->sc_r9 = regs[RR9];
	scp->sc_r10 = regs[RR10];
	scp->sc_r11 = regs[RR11];
	scp->sc_r12 = regs[RR12];
	scp->sc_r13 = regs[RR13];
	scp->sc_r14 = regs[RR14];
	scp->sc_r15 = regs[RR15];
	scp->sc_fpstate = 0;
	if (copyout((caddr_t)&sf, (caddr_t)n, len)) {
		fatalsig(SIGILL);
		return;
	}
	regs[RAX] = (unsigned long)p;
	regs[RSP] = n;
	regs[RIP] = (unsigned long)u.u_pcb.pcb_sigc;
	regs[RFL] &= ~PSL_T;
}

/*
 * sigreturn(scp): restore the context a signal (or longjmp) saved.
 * The trap return always lands on the fixed user selectors, so
 * privilege is validated by refusing flag bits outside USERSET:
 * sc_flags must carry no USERCLR bits (ia16's rule).
 */
sigreturn()
{
	struct a {
		struct sigcontext *scp;
	};
	struct sigcontext sc;
	register struct sigcontext *scp = &sc;
	register unsigned long *regs = u.u_ar0;

	u.u_error = copyin((caddr_t)((struct a *)u.u_ap)->scp, (caddr_t)scp,
	    sizeof(*scp));
	if (u.u_error)
		return;
	if ((scp->sc_flags & PSL_USERCLR) != 0) {
		u.u_error = EINVAL;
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
	regs[RFL] = scp->sc_flags;
	regs[RR8] = scp->sc_r8;
	regs[RR9] = scp->sc_r9;
	regs[RR10] = scp->sc_r10;
	regs[RR11] = scp->sc_r11;
	regs[RR12] = scp->sc_r12;
	regs[RR13] = scp->sc_r13;
	regs[RR14] = scp->sc_r14;
	regs[RR15] = scp->sc_r15;
}
