/*
 * cons.c - the console: COM1 serial for now (ia16/cons.c's serial
 * half). The VGA/VT100/keyboard console is the rest of Phase 3;
 * cninit() picks serial unconditionally until then, which is also
 * what the boot harness drives. Output is synchronous: cnstart()
 * empties the output queue at once (cnout1 polls THRE). Kernel
 * printf goes through cnputc() and never through the tty.
 */

#include "param.h"
#include "conf.h"
#include "user.h"
#include "proc.h"
#include "ioctl.h"
#include "tty.h"
#include "systm.h"
#include "uio.h"
#include "kernel.h"
#include <machine/machine.h>

#define	COM1		0x3f8
#define	COM_DATA	0
#define	COM_IER		1
#define	COM_FCR		2
#define	COM_LCR		3
#define	COM_MCR		4
#define	COM_LSR		5
#define	LSR_DR		0x01
#define	LSR_THRE	0x20

struct	tty cons[1];
int	cnstart();
static	int comok;		/* the serial port answered */

/*
 * The serial port at 9600 baud, 8N1, receive interrupts on IRQ 4.
 * Where there is none, its registers do not keep what is written to
 * them; the line control register is one an 8250 has too.
 */
static
cominit()
{
	outb(COM1 + COM_LCR, 0x1a);
	if (inb(COM1 + COM_LCR) != 0x1a)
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

/* Serial console (Phase 3's VGA choice lands here later). */
cninit()
{
	cominit();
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

/* One byte to the serial line: a newline is CR LF. */
static
cnout(c)
	int c;
{
	if (comok) {
		if (c == '\n')
			cnout1('\r');
		cnout1(c);
	}
}

/* The kernel's own output (printf via subr_prf putchar). */
cnputc(c)
	int c;
{
	register int s;

	if (c == 0)
		return;
	s = splhigh();
	cnout(c & 0xff);
	splx(s);
}

cnopen(dev, flag)
	dev_t dev;
	int flag;
{
	register struct tty *tp;

	if (minor(dev) != 0 || !comok)
		return (ENXIO);
	tp = &cons[0];
	tp->t_oproc = cnstart;
	if ((tp->t_state & TS_ISOPEN) == 0) {
		ttychars(tp);
		tp->t_state = TS_ISOPEN|TS_CARR_ON;
		tp->t_flags = EVENP|ECHO|XTABS|CRMOD;
		tp->t_ispeed = tp->t_ospeed = B9600;	/* cominit()'s */
		tp->t_winsize.ws_row = 24;
		tp->t_winsize.ws_col = 80;
	}
	if ((tp->t_state & TS_XCLUDE) && u.u_uid != 0)
		return (EBUSY);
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
	int e;
	e = (*linesw[tp->t_line].l_write)(tp, uio, flag);
	return (e);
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

/* A character typed: to the line discipline. */
cnrint(c)
	int c;
{
	register struct tty *tp = &cons[0];

	/* No ISOPEN guard (ia16's cnrint has one): getty's
	 * vhangup/close/dup dance leaves ISOPEN clear while fds are
	 * live, and dropping input then wedges login. ttread owns
	 * the EOF/carrier semantics. */
	(*linesw[tp->t_line].l_rint)(c, tp);
}

/* The serial port's receive interrupt (IRQ 4, trap.c). */
comintr()
{
	while (inb(COM1 + COM_LSR) & LSR_DR) {
		int c = inb(COM1 + COM_DATA);
		cnrint(c);
	}
}

/*
 * Interrupts are let in between characters: a screenful of scrolling
 * is longer than the clock can wait.
 */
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
	 * Otherwise it is parity (ia16/cons.c's rule).
	 */
	while (tp->t_outq.c_cc && (tp->t_state & TS_TTSTOP) == 0) {
		c = getc(&tp->t_outq);
		cnout(c & ((tp->t_flags & (LITOUT|PASS8)) ? 0xff : 0x7f));
		splx(s);
		(void) spltty();
	}
	ttyowake(tp);
out:
	splx(s);
}
