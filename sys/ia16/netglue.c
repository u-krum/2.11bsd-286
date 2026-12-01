/*
 * netglue.c - what joins 2.11BSD's networking to the 286 kernel: what
 * pdp/net_trap.s and sys/sys_net.c did for the PDP-11's, which ran in
 * supervisor mode as a program of its own, /netnix.
 *
 * All of this is in code segment 0 (sys/Makefile).
 */

#include "param.h"
#ifdef INET
#include "systm.h"
#include "user.h"
#include "mbuf.h"
#include "../net/netisr.h"

int	netisr;			/* scheduling bits for network */
extern	int netoff;		/* the network is not there (init_main.c) */
static	int netbusy;		/* netsoft() is running */
int	m_atintr;		/* a device interrupt wants mbufs (mbuf.h) */

/*
 * Start the network: mbufs, the interfaces, then the protocols, which
 * must follow them.
 */
netattach()
{
	register int s;

	mbinit();
#include "ne.h"
#if NNE > 0
	neattach();
#endif
#include "loop.h"
#if NLOOP > 0
	printf("attaching lo0\n");
	loattach();
#endif
	s = splimp();
	ifinit();
	domaininit();
	splx(s);
	netoff = 0;
}

/*
 * The network's software interrupt: the protocols' input routines, for
 * what netisr says has arrived. The PDP-11 had an interrupt of its own
 * priority; here splx() and spl0() call this (locore.asm) when they turn
 * interrupts on with netisr set, and so does the end of a hardware
 * interrupt (trap.c). It runs with interrupts off, which is splnet, and
 * does not sleep.
 */
netsoft()
{
	register int s, n;

	s = splhigh();
	if (netbusy == 0) {
		netbusy = 1;
		while (n = netisr) {
			netisr = 0;
			if (n & (1 << NETISR_IP))
				ipintr();
			if (n & (1 << NETISR_RAW))
				rawintr();
		}
		netbusy = 0;
	}
	splx(s);
}

/* How many file descriptors are free (sys_net.c's). */
ufavail()
{
	register int i, avail = 0;

	for (i = 0; i < NOFILE; i++)
		if (u.u_ofile[i] == NULL)
			avail++;
	return (avail);
}

/* Copy as much of an mbuf as the user has room for. */
netcopyout(m, to, len)
	struct mbuf *m;
	char *to;
	int *len;
{
	if (*len > m->m_len)
		*len = m->m_len;
	return (copyout(mtod(m, caddr_t), to, (u_int)*len));
}
#endif
