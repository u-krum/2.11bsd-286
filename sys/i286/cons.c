/*
 * cons.c - the console, from pdp/cons.c: a tty whose output goes to the
 * first serial port and to QEMU's debug console (port 0xe9), and whose
 * input comes from the first serial port and the keyboard (kbd.c).
 *
 * Output is synchronous: cnstart() empties the output queue at once, as
 * there is no transmitter interrupt to wait for. Kernel printf goes
 * through cnputc() and never through the tty.
 */

#include "param.h"
#include "conf.h"
#include "user.h"
#include "proc.h"
#include "ioctl.h"
#include "tty.h"
#include "systm.h"
#include "machine.h"

#define	COM1		0x3f8
#define	COM_DATA	0
#define	COM_IER		1
#define	COM_FCR		2
#define	COM_LCR		3
#define	COM_MCR		4
#define	COM_LSR		5
#define	COM_SCR		7
#define	LSR_DR		0x01
#define	LSR_THRE	0x20

struct	tty cons[1];
int	cnstart();
static	int comok;

/* The serial port at 9600 baud, 8N1, receive interrupts on IRQ 4. */
cninit()
{
	outb(COM1 + COM_SCR, 0x5a);
	if (inb(COM1 + COM_SCR) != 0x5a)
		return;
	comok = 1;
	outb(COM1 + COM_IER, 0);
	outb(COM1 + COM_LCR, 0x80);
	outb(COM1 + COM_DATA, 12);		/* 115200 / 12 */
	outb(COM1 + COM_IER, 0);
	outb(COM1 + COM_LCR, 0x03);
	outb(COM1 + COM_FCR, 0x07);
	outb(COM1 + COM_MCR, 0x0b);		/* DTR, RTS, OUT2 */
	outb(COM1 + COM_IER, 0x01);
	(void) inb(COM1 + COM_DATA);
	pic_enable(4);
}

static
cnout1(c)
	int c;
{
	register int timo;

	for (timo = 30000; timo; timo--)
		if (inb(COM1 + COM_LSR) & LSR_THRE)
			break;
	outb(COM1 + COM_DATA, c);
}

/* One byte to both outputs: a newline is a CR LF on the serial line. */
static
cnout(c)
	int c;
{
	out(c);
	if (!comok)
		return;
	if (c == '\n')
		cnout1('\r');
	cnout1(c);
}

cnputc(c)
	int c;
{
	if (c)
		cnout(c & 0xff);
}

cnputs(s)
	register char *s;
{
	while (*s)
		cnputc(*s++);
}

cnopen(dev, flag)
	dev_t dev;
	int flag;
{
	register struct tty *tp;

	if (minor(dev) != 0)
		return (ENXIO);
	tp = &cons[0];
	tp->t_oproc = cnstart;
	if ((tp->t_state & TS_ISOPEN) == 0) {
		ttychars(tp);
		tp->t_state = TS_ISOPEN|TS_CARR_ON;
		tp->t_flags = EVENP|ECHO|XTABS|CRMOD;
		tp->t_ispeed = tp->t_ospeed = B9600;	/* cninit()'s */
	}
	if ((tp->t_state & TS_XCLUDE) && u.u_uid != 0)
		return (EBUSY);
	pic_enable(1);
	return ((*linesw[tp->t_line].l_open)(dev, tp));
}

cnclose(dev, flag)
	dev_t dev;
	int flag;
{
	register struct tty *tp = &cons[0];

	(*linesw[tp->t_line].l_close)(tp, flag);
	ttyclose(tp);
	return (0);
}

cnread(dev, uio, flag)
	dev_t dev;
	struct uio *uio;
	int flag;
{
	register struct tty *tp = &cons[0];

	return ((*linesw[tp->t_line].l_read)(tp, uio, flag));
}

cnwrite(dev, uio, flag)
	dev_t dev;
	struct uio *uio;
	int flag;
{
	register struct tty *tp = &cons[0];

	return ((*linesw[tp->t_line].l_write)(tp, uio, flag));
}

cnioctl(dev, cmd, addr, flag)
	dev_t dev;
	u_int cmd;
	caddr_t addr;
	int flag;
{
	register struct tty *tp = &cons[0];
	register int error;

	error = (*linesw[tp->t_line].l_ioctl)(tp, cmd, addr, flag);
	if (error >= 0)
		return (error);
	error = ttioctl(tp, cmd, addr, flag);
	if (error < 0)
		error = ENOTTY;
	return (error);
}

/* A character typed, on either input: to the line discipline. */
cnrint(c)
	int c;
{
	register struct tty *tp = &cons[0];

	if ((tp->t_state & TS_ISOPEN) == 0)
		return;
	(*linesw[tp->t_line].l_rint)(c, tp);
}

/* The serial port's receive interrupt. */
comintr()
{
	while (inb(COM1 + COM_LSR) & LSR_DR)
		cnrint(inb(COM1 + COM_DATA));
}

cnstart(tp)
	register struct tty *tp;
{
	register int c, s;

	s = spltty();
	if (tp->t_state & (TS_TIMEOUT|TS_BUSY|TS_TTSTOP))
		goto out;
	/*
	 * The line is 8 bits and no parity, to a terminal that takes 8, so
	 * the eighth bit goes only when the tty asks for 8-bit output.
	 * Otherwise it is parity: getty computes even parity for its own
	 * output, and writes it in raw mode, for the 7-bit terminals of the
	 * PDP-11's day.
	 */
	while (tp->t_outq.c_cc) {
		c = getc(&tp->t_outq);
		cnout(c & ((tp->t_flags & (LITOUT|PASS8)) ? 0xff : 0x7f));
	}
	ttyowake(tp);
out:
	splx(s);
}
