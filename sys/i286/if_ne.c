/*
 * if_ne.c - the driver for an NE2000 Ethernet card (if_nereg.h), one of
 * them, by programmed I/O. Its interface to the networking is that of
 * 2.11BSD's Ethernet drivers (pdpif/if_qe.c); the card, with one transmit
 * buffer and a ring for what it receives, is nothing like theirs.
 *
 * Packets pass straight between the card's memory and mbufs. Everything
 * runs at splimp, which on the 286 is interrupts off.
 */

#include "ne.h"
#include "param.h"
#if NNE > 0
#include "systm.h"
#include "mbuf.h"
#include "protosw.h"
#include "socket.h"
#include "ioctl.h"
#include "errno.h"
#include "domain.h"

#include "../net/if.h"
#include "../net/netisr.h"
#include "../net/route.h"

#include "../netinet/in.h"
#include "../netinet/in_systm.h"
#include "../netinet/in_var.h"
#include "../netinet/ip.h"
#include "../netinet/if_ether.h"

#include "if_nereg.h"
#include "machine.h"

extern	struct	ifnet loif;

#define	MINFRAME	60		/* without the check sequence */
#define	MAXFRAME	(ETHERMTU + sizeof (struct ether_header))

int	neinit(), neoutput(), neioctl(), newatchdog();

static struct ne_softc {
	struct	arpcom ne_ac;		/* interface, address: first */
#define	ne_if	ne_ac.ac_if
#define	ne_addr	ne_ac.ac_enaddr
	char	ne_present;
	char	ne_running;
	char	ne_sending;		/* the transmit buffer is busy */
	u_char	ne_next;		/* the ring page to read next */
} ne_softc;

#define	NEOUT(reg, val)	outb(NE_IOBASE + (reg), val)
#define	NEIN(reg)	(inb(NE_IOBASE + (reg)) & 0xff)

/* Set the card to move n bytes at its address addr, which way cmd says. */
static
neremote(addr, n, cmd)
	u_int addr, n;
	int cmd;
{
	NEOUT(NE_CR, CR_STA | CR_NODMA);
	NEOUT(NE_ISR, ISR_RDC);
	NEOUT(NE_RBCR0, n & 0xff);
	NEOUT(NE_RBCR1, n >> 8);
	NEOUT(NE_RSAR0, addr & 0xff);
	NEOUT(NE_RSAR1, addr >> 8);
	NEOUT(NE_CR, CR_STA | cmd);
}

/* Reset the card, and say whether there is one. */
static
nereset()
{
	register int i;

	outb(NE_IOBASE + NE_RESET, inb(NE_IOBASE + NE_RESET));
	for (i = 0; i < 10000; i++)
		if (NEIN(NE_ISR) & ISR_RST)
			return (1);
	return (0);
}

/* Find the card, read its address, and attach the interface. */
neattach()
{
	register struct ne_softc *sc = &ne_softc;
	register struct ifnet *ifp = &sc->ne_if;
	register int i;
	u_short prom[16];

	if (nereset() == 0)
		return;
	NEOUT(NE_CR, CR_STP | CR_NODMA);
	NEOUT(NE_DCR, DCR_INIT);
	NEOUT(NE_RCR, RCR_MON);
	NEOUT(NE_TCR, TCR_LOOP);
	NEOUT(NE_IMR, 0);
	NEOUT(NE_ISR, 0xff);
	neremote(0, sizeof (prom), CR_RREAD);
	insw(NE_IOBASE + NE_DATA, prom, 16);
	NEOUT(NE_CR, CR_STP | CR_NODMA);
	/* each byte of the PROM is read twice over; 'W' marks a NE2000 */
	if ((prom[14] & 0xff) != 0x57 || (prom[15] & 0xff) != 0x57)
		return;
	for (i = 0; i < 6; i++)
		sc->ne_addr[i] = prom[i] & 0xff;
	sc->ne_present = 1;

	ifp->if_unit = 0;
	ifp->if_name = "ne";
	ifp->if_mtu = ETHERMTU;
	ifp->if_flags = IFF_BROADCAST;
	ifp->if_init = neinit;
	ifp->if_output = neoutput;
	ifp->if_ioctl = neioctl;
	ifp->if_watchdog = newatchdog;
	if_attach(ifp);
	pic_enable(NE_IRQ);
	printf("ne0: NE2000 at %x irq %d, address %s\n", NE_IOBASE, NE_IRQ,
	    ether_sprintf(sc->ne_addr));
}

/* Program the card from the start, with an empty ring, and let it run. */
static
nestartup()
{
	register struct ne_softc *sc = &ne_softc;
	register int i;

	(void) nereset();
	NEOUT(NE_CR, CR_STP | CR_NODMA);
	NEOUT(NE_DCR, DCR_INIT);
	NEOUT(NE_RBCR0, 0);
	NEOUT(NE_RBCR1, 0);
	NEOUT(NE_RCR, RCR_MON);
	NEOUT(NE_TCR, TCR_LOOP);
	NEOUT(NE_TPSR, NE_TXPAGE);
	NEOUT(NE_PSTART, NE_RXSTART);
	NEOUT(NE_PSTOP, NE_RXSTOP);
	NEOUT(NE_BNRY, NE_RXSTART);
	NEOUT(NE_CR, CR_PAGE1 | CR_STP | CR_NODMA);
	for (i = 0; i < 6; i++)
		NEOUT(NE_PAR0 + i, sc->ne_addr[i]);
	for (i = 0; i < 8; i++)
		NEOUT(NE_MAR0 + i, 0);
	NEOUT(NE_CURR, NE_RXSTART + 1);
	sc->ne_next = NE_RXSTART + 1;
	NEOUT(NE_CR, CR_STA | CR_NODMA);
	NEOUT(NE_ISR, 0xff);
	NEOUT(NE_IMR, ISR_PRX | ISR_PTX | ISR_RXE | ISR_TXE | ISR_OVW);
	NEOUT(NE_TCR, 0);
	NEOUT(NE_RCR, RCR_AB);
	sc->ne_sending = 0;
	sc->ne_if.if_timer = 0;
}

neinit()
{
	register struct ne_softc *sc = &ne_softc;
	register int s;

	/* address not known */
	if (sc->ne_if.if_addrlist == 0)
		return;
	s = splimp();
	nestartup();
	sc->ne_running = 1;
	sc->ne_if.if_flags |= IFF_UP | IFF_RUNNING;
	nestart();
	splx(s);
}

static
nestop()
{
	NEOUT(NE_IMR, 0);
	NEOUT(NE_CR, CR_STP | CR_NODMA);
	ne_softc.ne_running = 0;
	ne_softc.ne_sending = 0;
	ne_softc.ne_if.if_timer = 0;
	ne_softc.ne_if.if_flags &= ~IFF_RUNNING;
}

/*
 * Send the packet at the head of the output queue, if the transmit buffer
 * is free: copy it to the card, a word at a time across the mbufs, an odd
 * byte of one making a word with the first of the next, then pad it to
 * the least length and start the transmitter.
 */
static
nestart()
{
	register struct ne_softc *sc = &ne_softc;
	register struct mbuf *m;
	register u_char *p;
	struct mbuf *m0;
	u_int len, total, word;
	int odd, i;

	if (sc->ne_sending || sc->ne_running == 0)
		return;
	IF_DEQUEUE(&sc->ne_if.if_snd, m0);
	if (m0 == 0)
		return;
	total = 0;
	for (m = m0; m; m = m->m_next)
		total += m->m_len;
	if (total > MAXFRAME) {
		sc->ne_if.if_oerrors++;
		m_freem(m0);
		return;
	}
	len = total < MINFRAME ? MINFRAME : total;
	neremote(NE_TXPAGE << 8, (len + 1) & ~1, CR_RWRITE);
	odd = 0;
	for (m = m0; m; m = m->m_next) {
		p = mtod(m, u_char *);
		i = m->m_len;
		if (odd && i > 0) {
			outw(NE_IOBASE + NE_DATA, word | (*p++ << 8));
			i--;
			odd = 0;
		}
		if (i > 1) {
			outsw(NE_IOBASE + NE_DATA, p, i >> 1);
			p += i & ~1;
		}
		if (i & 1) {
			word = *p;
			odd = 1;
		}
	}
	i = total;
	if (odd) {
		outw(NE_IOBASE + NE_DATA, word);
		i++;
	}
	for (; i < len; i += 2)
		outw(NE_IOBASE + NE_DATA, 0);
	for (i = 0; i < 10000 && (NEIN(NE_ISR) & ISR_RDC) == 0; i++)
		;
	m_freem(m0);
	NEOUT(NE_TPSR, NE_TXPAGE);
	NEOUT(NE_TBCR0, len & 0xff);
	NEOUT(NE_TBCR1, len >> 8);
	NEOUT(NE_CR, CR_STA | CR_NODMA | CR_TXP);
	sc->ne_sending = 1;
	sc->ne_if.if_timer = 2;		/* seconds for it to finish */
}

/* The transmitter never finished: start over. */
newatchdog()
{
	register int s = splimp();

	ne_softc.ne_if.if_oerrors++;
	if (ne_softc.ne_running) {
		nestartup();
		nestart();
	}
	splx(s);
}

/*
 * Copy the len bytes at the card's address addr into a chain of mbufs,
 * led by the receiving interface's address, as the protocols' input
 * routines expect. Every mbuf but the last takes an even number of bytes,
 * as the card gives them a word at a time. 0 if there are no mbufs.
 */
static struct mbuf *
neget(addr, len)
	u_int addr;
	register int len;
{
	register struct mbuf *m;
	struct mbuf *top, **mp;
	register u_char *p;
	int space, n, first;
	u_int word;

	top = 0;
	mp = &top;
	first = 1;
	neremote(addr, (len + 1) & ~1, CR_RREAD);
	while (len > 0) {
		MGET(m, M_DONTWAIT, MT_DATA);
		if (m == 0)
			goto bad;
		*mp = m;
		mp = &m->m_next;
		space = MLEN;
		if (len >= MCLBYTES / 2) {
			MCLGET(m);
			space = m->m_len;
		}
		p = mtod(m, u_char *);
		m->m_len = 0;
		if (first) {
			*(struct ifnet **)p = &ne_softc.ne_if;
			p += sizeof (struct ifnet *);
			space -= sizeof (struct ifnet *);
			m->m_len = sizeof (struct ifnet *);
			first = 0;
		}
		n = space & ~1;
		if (n > len)
			n = len;
		if (n > 1)
			insw(NE_IOBASE + NE_DATA, p, n >> 1);
		if (n & 1) {
			word = inw(NE_IOBASE + NE_DATA);
			p[n - 1] = word;
		}
		m->m_len += n;
		len -= n;
	}
	NEOUT(NE_CR, CR_STA | CR_NODMA);
	return (top);
bad:
	NEOUT(NE_CR, CR_STA | CR_NODMA);
	if (top)
		m_freem(top);
	return (0);
}

/* A frame of the given type has arrived: to its protocol. */
static
neinput(type, m)
	u_int type;
	struct mbuf *m;
{
	register struct ifqueue *inq;

	switch (type) {
	case ETHERTYPE_IP:
		schednetisr(NETISR_IP);
		inq = &ipintrq;
		break;
	case ETHERTYPE_ARP:
		arpinput(&ne_softc.ne_ac, m);
		return;
	default:
		m_freem(m);
		return;
	}
	if (IF_QFULL(inq)) {
		IF_DROP(inq);
		m_freem(m);
		return;
	}
	IF_ENQUEUE(inq, m);
}

/* Take what the receive ring holds. */
static
nerecv()
{
	register struct ne_softc *sc = &ne_softc;
	register struct mbuf *m;
	struct {
		u_char	status;
		u_char	next;
		u_short	len;		/* with these four bytes */
	} head;
	struct ether_header eh;
	u_int addr, len;
	int curr, tries, pages;

	/* no more than the ring can hold, each interrupt */
	for (tries = 0; tries < NE_RXSTOP - NE_RXSTART; tries++) {
		NEOUT(NE_CR, CR_PAGE1 | CR_STA | CR_NODMA);
		curr = NEIN(NE_CURR);
		NEOUT(NE_CR, CR_STA | CR_NODMA);
		if (curr == sc->ne_next)
			break;
		addr = sc->ne_next << 8;
		neremote(addr, sizeof (head), CR_RREAD);
		insw(NE_IOBASE + NE_DATA, &head, sizeof (head) / 2);
		/*
		 * A header that is not one: the next page must follow from
		 * the length. It happens when the ring is quite full, which
		 * QEMU's card takes for empty and writes over (a real one
		 * says so, ISR_OVW): what the ring holds is no use, and it
		 * starts again.
		 */
		len = head.len - sizeof (head);
		pages = head.next - sc->ne_next;
		if (pages < 0)
			pages += NE_RXSTOP - NE_RXSTART;
		pages -= (head.len + 255) >> 8;
		if (head.next < NE_RXSTART || head.next >= NE_RXSTOP ||
		    len < sizeof (eh) || len > MAXFRAME + 4 ||
		    pages < 0 || pages > 1) {
			sc->ne_if.if_ierrors++;
			nestartup();
			nestart();
			return;
		}
		sc->ne_if.if_ipackets++;
		/* the card's remote DMA wraps round the ring */
		addr += sizeof (head);
		neremote(addr, sizeof (eh), CR_RREAD);
		insw(NE_IOBASE + NE_DATA, &eh, sizeof (eh) / 2);
		m = neget(addr + sizeof (eh), (int)(len - sizeof (eh)));
		if (m)
			neinput(ntohs(eh.ether_type), m);
		sc->ne_next = head.next;
		NEOUT(NE_BNRY, head.next == NE_RXSTART ? NE_RXSTOP - 1 :
		    head.next - 1);
	}
}

neintr()
{
	register struct ne_softc *sc = &ne_softc;
	register int isr, n;

	if (sc->ne_present == 0)
		return;
	m_atintr++;
	NEOUT(NE_IMR, 0);
	for (n = 0; n < 16 && (isr = NEIN(NE_ISR) & ~(ISR_RDC | ISR_RST)); n++) {
		NEOUT(NE_ISR, isr);
		if (sc->ne_running == 0)
			continue;
		if (isr & (ISR_PRX | ISR_RXE | ISR_OVW))
			nerecv();
		if (isr & (ISR_PTX | ISR_TXE)) {
			if (isr & ISR_TXE)
				sc->ne_if.if_oerrors++;
			else
				sc->ne_if.if_opackets++;
			sc->ne_sending = 0;
			sc->ne_if.if_timer = 0;
			nestart();
		}
		if (isr & ISR_OVW) {
			/* the card stops: what it held is read; start over */
			sc->ne_if.if_ierrors++;
			nestartup();
			nestart();
		}
	}
	if (sc->ne_running)
		NEOUT(NE_IMR,
		    ISR_PRX | ISR_PTX | ISR_RXE | ISR_TXE | ISR_OVW);
	m_atintr--;
}

/*
 * Put an Ethernet header on a packet and queue it, as qeoutput() does.
 */
neoutput(ifp, m0, dst)
	struct ifnet *ifp;
	struct mbuf *m0;
	struct sockaddr *dst;
{
	register struct ne_softc *sc = &ne_softc;
	register struct mbuf *m = m0;
	register struct ether_header *eh;
	struct mbuf *mcopy = 0;
	struct in_addr idst;
	u_char edst[6];
	int type, s, error, usetrailers;

	if ((ifp->if_flags & (IFF_UP | IFF_RUNNING)) !=
	    (IFF_UP | IFF_RUNNING)) {
		error = ENETDOWN;
		goto bad;
	}
	switch (dst->sa_family) {
	case AF_INET:
		idst = ((struct sockaddr_in *)dst)->sin_addr;
		if (!arpresolve(&sc->ne_ac, m, &idst, edst, &usetrailers))
			return (0);	/* if not yet resolved */
		if (!bcmp(edst, etherbroadcastaddr, sizeof (edst)))
			mcopy = m_copy(m, 0, (int)M_COPYALL);
		type = ETHERTYPE_IP;
		break;
	case AF_UNSPEC:
		eh = (struct ether_header *)dst->sa_data;
		bcopy((caddr_t)eh->ether_dhost, (caddr_t)edst, sizeof (edst));
		type = eh->ether_type;
		break;
	default:
		printf("ne0: can't handle af%d\n", dst->sa_family);
		error = EAFNOSUPPORT;
		goto bad;
	}
	/*
	 * Add the header, in the first mbuf if it has room before its
	 * data, else in one of its own.
	 */
	if (m->m_off > MMAXOFF ||
	    MMINOFF + sizeof (struct ether_header) > m->m_off) {
		m = m_get(M_DONTWAIT, MT_HEADER);
		if (m == 0) {
			error = ENOBUFS;
			goto bad;
		}
		m->m_next = m0;
		m->m_off = MMINOFF;
		m->m_len = sizeof (struct ether_header);
	} else {
		m->m_off -= sizeof (struct ether_header);
		m->m_len += sizeof (struct ether_header);
	}
	eh = mtod(m, struct ether_header *);
	eh->ether_type = htons((u_short)type);
	bcopy((caddr_t)edst, (caddr_t)eh->ether_dhost, sizeof (edst));
	bcopy((caddr_t)sc->ne_addr, (caddr_t)eh->ether_shost,
	    sizeof (sc->ne_addr));

	s = splimp();
	if (IF_QFULL(&ifp->if_snd)) {
		IF_DROP(&ifp->if_snd);
		splx(s);
		m_freem(m);
		if (mcopy)
			m_freem(mcopy);
		return (ENOBUFS);
	}
	IF_ENQUEUE(&ifp->if_snd, m);
	nestart();
	splx(s);
	return (mcopy ? looutput(&loif, mcopy, dst) : 0);
bad:
	m_freem(m0);
	if (mcopy)
		m_freem(mcopy);
	return (error);
}

neioctl(ifp, cmd, data)
	register struct ifnet *ifp;
	int cmd;
	caddr_t data;
{
	register struct ne_softc *sc = &ne_softc;
	struct ifaddr *ifa = (struct ifaddr *)data;
	int s = splimp(), error = 0;

	switch (cmd) {
	case SIOCSIFADDR:
		ifp->if_flags |= IFF_UP;
		neinit();
		if (ifa->ifa_addr.sa_family == AF_INET) {
			sc->ne_ac.ac_ipaddr = IA_SIN(ifa)->sin_addr;
			arpwhohas(&sc->ne_ac, &IA_SIN(ifa)->sin_addr);
		}
		break;
	case SIOCSIFFLAGS:
		if ((ifp->if_flags & IFF_UP) == 0 && sc->ne_running)
			nestop();
		else if ((ifp->if_flags & IFF_UP) && sc->ne_running == 0)
			neinit();
		break;
	default:
		error = EINVAL;
	}
	splx(s);
	return (error);
}
#else
neattach() {}
neintr() {}
#endif
