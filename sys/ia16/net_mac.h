/*
 * net_mac.h - the calls between the kernel and its networking.
 *
 * The PDP-11 ran the networking in supervisor mode, a second address
 * space, and these names (pdp/net_mac.h) crossed to it and back, KScall()
 * and SKcall(), or reached the other side's data, mfsd() and mfkd(). The
 * 286 port has one kernel, one data segment: each is the plain call or
 * reference. What keeps the network's code out of code segment 0 is
 * as -m (docs/OBJECT.md section 5).
 */
#ifndef _I286_NET_MAC_H_
#define _I286_NET_MAC_H_

#define	mfsd(p)			(*(p))
#define	mtsd(p, v)		(*(p) = (v))
#define	mfkd(p)			(*(p))
#define	mtkd(p, v)		(*(p) = (v))

#define	cpfromkern(from, to, n)	bcopy((caddr_t)(from), (caddr_t)(to), n)

struct	socket *asoqremque();
struct	mbuf *m_free();
struct	proc *netpfind();

#define	ASOQREMQUE(so, n)	asoqremque(so, n)
#define	B_TO_Q(cp, cc, q)	b_to_q(cp, cc, q)
#define	CONNWHILE(so)		connwhile(so)
#define	MALLOC(map, size)	malloc(map, size)
#define	FPFETCH(fp, fpp)	fpfetch(fp, fpp)
#define	FPFLAGS(fp, set, clear)	fpflags(fp, set, clear)
#define	GSIGNAL(pgrp, sig)	gsignal(pgrp, sig)
#define	M_FREE(m)		m_free(m)
#define	M_FREEM(m)		m_freem(m)
#define	NETCOPYOUT(from, to, len) netcopyout(from, to, len)
#define	NETCRASH()		netcrash()
#define	IPUT(ip)		iput(ip)
#define	NETPFIND(pid)		netpfind(pid)
#define	NETPSIGNAL(p, sig)	netpsignal(p, sig)
#define	PUTC(c, p)		putc(c, p)
#define	SELWAKEUP(p, coll)	selwakeup(p, coll)
#define	SLEEP(chan, pri)	sleep((caddr_t)(chan), pri)
#define	SOACC1(so)		soacc1(so)
#define	SOACCEPT(so, nam)	soaccept(so, nam)
#define	SOBIND(so, nam)		sobind(so, nam)
#define	SOCLOSE(so)		soclose(so)
#define	SOCON1(so, nam)		soconnect(so, nam)
#define	SOCON2(so1, so2)	soconnect2(so1, so2)
#define	SOCREATE(dom, aso, type, proto) socreate(dom, aso, type, proto)
#define	SOGETNAM(so, m)		sogetnam(so, m)
#define	SOGETOPT(so, level, optname, mp) sogetopt(so, level, optname, mp)
#define	SOGETPEER(so, m)	sogetpeer(so, m)
#define	SOLISTEN(so, backlog)	solisten(so, backlog)
#define	SOO_IOCTL(fp, cmd, data) soo_ioctl((fp)->f_socket, cmd, data)
#define	SOO_SELECT(fp, which)	soo_select((fp)->f_socket, which)
#define	SOO_STAT(so, ub)	soo_stat(so, ub)
#define	SORECEIVE(so, aname, uiop, flags, rightsp) \
	soreceive(so, aname, uiop, flags, rightsp)
#define	SOSEND(so, nam, uiop, flags, rights) \
	sosend(so, nam, uiop, flags, rights)
#define	SOSETOPT(so, level, optname, m0) sosetopt(so, level, optname, m0)
#define	SOSHUTDOWN(so, how)	soshutdown(so, how)
#define	TIMEOUT(fun, arg, t)	timeout(fun, (caddr_t)(arg), t)
#define	TTSTART(tp)		ttstart(tp)
#define	TTYFLUSH(tp, rw)	ttyflush(tp, rw)
#define	TTYWFLUSH(tp)		ttywflush(tp)
#define	UNPBIND(path, len, ipp, unpsock) unpbind(path, len, ipp, unpsock)
#define	UNPCONN(path, len, so2, ipp)	unpconn(path, len, so2, ipp)
#define	UNPDET(ip)		unpdet(ip)
#define	UNPUTC(p)		unputc(p)
#define	WAKEUP(chan)		wakeup((caddr_t)(chan))

#endif
