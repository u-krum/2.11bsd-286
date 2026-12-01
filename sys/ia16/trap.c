/*
 * trap.c - traps, interrupts and system calls, from pdp/trap.c.
 *
 * Every vector reaches trap() with the frame locore.asm's isr_common built
 * (machine.h's FRAME_*, reg.h's R* names for the same words). A system
 * call's number is in AX and its arguments are on the user's stack above a
 * return address, where a C library routine's caller pushed them; the
 * results go back in AX and DX, with carry set and the error number in AX
 * on failure, as the PDP-11's r0, r1 and C bit (docs/ABI.md section 8).
 */

#include "param.h"
#include "../machine/psl.h"
#include "../machine/reg.h"
#include "../machine/seg.h"
#include "signalvar.h"
#include "systm.h"
#include "user.h"
#include "proc.h"
#include "vm.h"
#include "machine.h"
#include "ata.h"
#ifdef INET
#include "ne.h"
#include "if_nereg.h"
#include "../net/netisr.h"
#endif
#ifdef I8086
extern u16 user_cs[NCSEG];
extern u16 user_ds;

static
usercs(cs)
	u_int cs;
{
	register int n;

	for (n = 0; n < NCSEG; n++)
		if (cs == user_cs[n] &&
		    u.u_segd[USEG_CSEG(n)].sd_access)
			return (1);
	return (0);
}
#endif

/*
 * The "ps" hardclock() and the rest test with USERMODE() and BASEPRI():
 * the flags, and PSL_CURMOD if the trap came from ring 3 (psl.h).
 */
static
psword(frame)
	register int *frame;
{
	register int ps;

	ps = frame[RFL] & ~PSL_CURMOD;
#ifdef I8086
	if (usercs((u_int)frame[RCS]))
#else
	if ((frame[RCS] & 3) == 3)
#endif
		ps |= PSL_CURMOD;
	return (ps);
}

/*
 * The code segment, 0 up, whose selector cs is, if the process has it;
 * else 0.
 */
static
csegof(cs)
	u_int cs;
{
	register int n;

#ifdef I8086
	for (n = 0; n < NCSEG; n++)
		if (cs == user_cs[n] &&
		    u.u_segd[USEG_CSEG(n)].sd_access)
			return (n);
#else
	for (n = 1; n < NCSEG; n++)
		if (cs == USEL_CSEG(n) && u.u_segd[USEG_CSEG(n)].sd_access)
			return (n);
#endif
	return (0);
}

/* exec starts the new image in code segment 0 */
execcs()
{
#ifdef I8086
	u.u_ar0[RCS] = user_cs[0];
#else
	u.u_ar0[RCS] = USEL_CODE;
#endif
}

/*
 * What a frame going back to ring 3 must hold: the process's own
 * selectors, and interrupts on with IOPL and NT off. A process may have
 * loaded anything into DS or ES; putting the right ones back is what keeps
 * isr_common's iret from faulting in the kernel.
 */
static
userframe(frame)
	register int *frame;
{
	register int n;

	n = csegof((u_int)frame[RCS]);
#ifdef I8086
	frame[RCS] = user_cs[n];
	frame[RSS] = user_ds;
	frame[RDS] = user_ds;
	frame[RES] = user_ds;
#else
	frame[RCS] = USEL_CSEG(n);
	frame[RSS] = USEL_DATA;
	frame[RDS] = USEL_DATA;
	frame[RES] = USEL_DATA;
#endif
	frame[RFL] = (frame[RFL] | PSL_USERSET) & ~(PSL_IOPL|PSL_NT);
}

/*
 * The way back to user mode, as the end of pdp/trap.c's trap() and
 * syscall(): deliver what signals are pending, and give up the processor
 * if a better process wants it.
 */
static
userret(frame, syst)
	register int *frame;
	time_t syst;
{
	register int i;
	register struct proc *p;

	p = u.u_procp;
	for (;;) {
		while (i = CURSIG(p))
			postsig(i);
		curpri = setpri(p);
		if (runrun) {
			setrq(u.u_procp);
			u.u_ru.ru_nivcsw++;
			swtch();
		}
		/*
		 * The program counter may be anything a process says:
		 * sigreturn's, ptrace's, a signal handler's address.  An
		 * iret to one past the code segment's limit faults in the
		 * kernel (QEMU does not check it), so the process dies of
		 * it here, as the PDP-11's would at its first fetch.
		 */
		if ((u_int)frame[RIP] <=
		    u.u_segd[USEG_CSEG(csegof((u_int)frame[RCS]))].sd_limit)
			break;
		fatalsig(SIGSEGV);
	}
	if (u.u_prof.pr_scale)
		addupc((caddr_t)frame[RIP], &u.u_prof,
		    (int)(u.u_ru.ru_stime - syst));
	userframe(frame);
}

static char *excname[17] = {
	"divide error", "single step", "NMI", "breakpoint", "overflow",
	"bound", "invalid opcode", "no coprocessor", "double fault",
	"coprocessor overrun", "invalid TSS", "segment not present",
	"stack fault", "general protection", "vector 14", "vector 15",
	"coprocessor error"
};

/*
 * A processor exception. From ring 0 it is a kernel bug: say what and
 * where, and panic. From ring 3 it is the process's, and a signal.
 */
static
exception(vec, frame)
	int vec;
	register int *frame;
{
	register int i;
	time_t syst;

#ifdef I8086
	if (!usercs((u_int)frame[RCS])) {
#else
	if ((frame[RCS] & 3) != 3) {
#endif
		printf("\nkernel trap: %s (vector %d), error %x\n",
		    vec < 17 ? excname[vec] : "unknown", vec, frame[FRAME_ERROR]);
		printf("cs:ip %x:%x flags %x  ax %x bx %x cx %x dx %x\n",
		    frame[RCS], frame[RIP], frame[RFL], frame[RAX],
		    frame[RBX], frame[RCX], frame[RDX]);
		printf("si %x di %x bp %x sp %x ds %x es %x depth %d\n",
		    frame[RSI], frame[RDI], frame[RBP],
		    (int)&frame[RSP], frame[RDS], frame[RES], xcall_depth);
		panic("trap");
	}
	syst = u.u_ru.ru_stime;
	u.u_ar0 = frame;
	switch (vec) {
	case 0:				/* divide error */
	case 4:				/* into */
		i = SIGFPE;
		break;
	case 1:				/* single step */
	case 3:				/* int 3 */
		i = SIGTRAP;
		frame[RFL] &= ~PSL_T;
		break;
	case 6:				/* invalid opcode */
		i = SIGILL;
		break;
	case 7:				/* no coprocessor */
	case 9:
	case 16:
		i = SIGFPE;
		break;
	case 5:				/* bound */
	case 10:			/* invalid TSS */
	case 11:			/* segment not present */
	case 12:			/* stack fault */
	case 13:			/* general protection */
		i = SIGSEGV;
		break;
	default:
		i = SIGBUS;
		break;
	}
	psignal(u.u_procp, i);
	userret(frame, syst);
}

/*
 * A system call: int 0x80 from ring 3, the number in AX and the arguments
 * at the user's SP+2.
 */
static
syscall(frame)
	register int *frame;
{
	extern int nsysent;
	register int code;
	register struct sysent *callp;
	time_t syst;

	syst = u.u_ru.ru_stime;
	u.u_fpsaved = 0;
	u.u_ar0 = frame;
	u.u_error = 0;
	code = frame[R0];
	if ((u_int)code >= nsysent)
		callp = &sysent[0];	/* indir (illegal) */
	else
		callp = &sysent[code];
	if (callp->sy_narg)
		u.u_error = copyin((caddr_t)(frame[RSP] + 2),
		    (caddr_t)u.u_arg, callp->sy_narg * NBPW);
	u.u_r.r_val1 = 0;
	u.u_r.r_val2 = frame[R1];
	if (u.u_error == 0 && setjmp(&u.u_qsave) == 0)
		(*callp->sy_call)();
	switch (u.u_error) {
	case 0:
		frame[RFL] &= ~PSL_C;
		frame[R0] = u.u_r.r_val1;
		frame[R1] = u.u_r.r_val2;
		break;
	case ERESTART:
		frame[RIP] -= 2;	/* int 0x80 is two bytes; AX still has it */
		break;
	case EJUSTRETURN:
		break;
	default:
		frame[RFL] |= PSL_C;
		frame[R0] = u.u_error;
		break;
	}
	userret(frame, syst);
}

/*
 * A hardware interrupt, on line 0-15. Each is acknowledged first: the
 * handlers run with interrupts off (an interrupt gate), which is the
 * PDP-11's priority raised to the device's.
 */
static
intr(line, frame)
	int line;
	register int *frame;
{
	register int ps;

	ps = psword(frame);
	pic_eoi(line);
	entropy_stir(line);
	switch (line) {
	case 0:
		hardclock((dev_t)0, (caddr_t)0, 0, 0, 0, 0,
		    (caddr_t)frame[RIP], ps);
		break;
	case 1:
		kbdintr();
		break;
	case 4:
		comintr();
		break;
	case 6:
		fdintr();
		break;
	case ATA_IRQ:
		hdintr();
		break;
#if defined(INET) && NNE > 0
	case NE_IRQ:
		neintr();
		break;
#endif
	default:
		break;
	}
#if defined(INET) && !defined(I8086)
	/* the network's software interrupt, if this one may be interrupted */
	if (netisr && (frame[RFL] & PSL_I))
		netsoft();
#endif
	if (USERMODE(ps)) {
		u.u_ar0 = frame;
		userret(frame, u.u_ru.ru_stime);
	}
}

trap(frame)
	register int *frame;
{
	register int vec;

	/*
	 * Below the kernel stack are the shadow state and the user
	 * structure, which an overflow would corrupt quietly.
	 */
	if (*(int *)kstack != KSTACK_MAGIC) {
		*(int *)kstack = KSTACK_MAGIC;
		panic("kernel stack overflow");
	}
	vec = frame[FRAME_VECTOR];
	if (vec >= 0x20 && vec < 0x30)
		intr(vec - 0x20, frame);
	else if (vec == 0x80)
		syscall(frame);
	else
		exception(vec, frame);
}

/*
 * nonexistent system call-- signal process (may want to handle it)
 * flag error if process won't see signal immediately
 */
nosys()
{
	if (u.u_signal[SIGSYS] == SIG_IGN || u.u_signal[SIGSYS] == SIG_HOLD)
		u.u_error = EINVAL;
	psignal(u.u_procp, SIGSYS);
}

/*
 * locore.asm's _start was reached again: a call or jump through a null
 * function pointer in segment 0. What was on the stack says from where.
 */
jumpzero(sp)
	register int *sp;
{
	register int i;

	printf("\nkernel jumped to 0: sp %x, depth %d, stack", (int)sp,
	    xcall_depth);
	for (i = 0; i < 12; i++)
		printf(" %x", sp[i]);
	printf("\n");
	panic("jump to 0");
}
