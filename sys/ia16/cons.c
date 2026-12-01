/*
 * cons.c - the console, from pdp/cons.c: a tty on the screen and the
 * keyboard, or on the first serial port if the boot floppy says so
 * (tools/run286/imageboot.asm). The screen is a VT100 (vt100.c on vga.c),
 * and its input is the keyboard (kbd.c); the serial line takes the
 * keyboard's input too. Either way, output also goes to QEMU's debug
 * console (port 0xe9).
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
#include "kernel.h"
#include "machine.h"
#include "vt.h"

#define	COM1		0x3f8
#define	COM_DATA	0
#define	COM_IER		1
#define	COM_FCR		2
#define	COM_LCR		3
#define	COM_MCR		4
#define	COM_LSR		5
#define	LSR_DR		0x01
#define	LSR_THRE	0x20

/* the boot sector's byte that chooses, and what it says for the serial port */
#define	BOOT_CONSOLE	0x7df9L
#define	CONS_SERIAL	1

/* the speaker: the 8253's counter 2, gated by the 8255's port B */
#define	PIT_CTR2	0x42
#define	PIT_MODE	0x43
#define	PORTB		0x61
#define	PORTB_SPEAKER	0x03
#define	BELL_COUNT	1491		/* 1193182 / 800 Hz */

struct	tty cons[1];
int	cnstart();
static	int comok;		/* the console is the serial port */
static	int vtok;		/* it is the screen */
static	int ringing;
static	int replying;		/* cnreply() is to be called */

/*
 * The serial port at 9600 baud, 8N1, receive interrupts on IRQ 4.  Where
 * there is none, its registers do not keep what is written to them; the
 * line control register is one an 8250 has too.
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

/* The serial console if it was asked for and is there; else the screen. */
cninit()
{
	char which;

	kcopyin(BOOT_CONSOLE, &which, 1);
	if (which == CONS_SERIAL)
		cominit();
	if (comok)
		return;
	vga_init();
	vtinit();
	vtsync();
	vtok = 1;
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

/*
 * One byte to both outputs, at spltty or above: a newline is a CR LF on
 * the serial line. The screen's cursor is moved by the caller (vtsync()),
 * after the last of a run of them.
 */
static
cnout(c)
	int c;
{
	out(c);
	if (vtok)
		vtputc(c);
	else if (comok) {
		if (c == '\n')
			cnout1('\r');
		cnout1(c);
	}
}

/* The kernel's own output, whose lines end with a newline alone. */
cnputc(c)
	int c;
{
	register int s;

	if (c == 0)
		return;
	s = splhigh();
	if (c == '\n' && vtok)
		vtputc('\r');
	cnout(c & 0xff);
	if (vtok)
		vtsync();
	splx(s);
}

cnputs(s)
	register char *s;
{
	while (*s)
		cnputc(*s++);
}

static
cnquiet()
{
	outb(PORTB, inb(PORTB) & ~PORTB_SPEAKER);
	ringing = 0;
}

/*
 * The screen's bell (vt100.c), an eighth of a second on the speaker; only
 * with the console open, which is after there is a clock to end it.
 */
cnbell()
{
	if (ringing || (cons[0].t_state & TS_ISOPEN) == 0)
		return;
	ringing = 1;
	outb(PIT_MODE, 0xb6);
	outb(PIT_CTR2, BELL_COUNT & 0xff);
	outb(PIT_CTR2, BELL_COUNT >> 8);
	outb(PORTB, inb(PORTB) | PORTB_SPEAKER);
	timeout(cnquiet, (caddr_t)0, hz / 8);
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
		tp->t_ispeed = tp->t_ospeed = B9600;	/* cominit()'s */
		/*
		 * The screen has a line more than termcap's vt100; the
		 * programs that ask are told.
		 */
		if (vtok) {
			tp->t_winsize.ws_row = VT_ROWS;
			tp->t_winsize.ws_col = VT_COLS;
		}
	}
	if ((tp->t_state & TS_XCLUDE) && u.u_uid != 0)
		return (EBUSY);
	kbdinit();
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

/*
 * The terminal's answer to a request for a report, typed from the clock,
 * not from within the output that asked: the line discipline may echo it.
 */
static
cnreply()
{
	char buf[VT_REPLYLEN];
	register int i, n, s;

	s = spltty();
	replying = 0;
	n = vtreply(buf);
	for (i = 0; i < n; i++)
		cnrint(buf[i] & 0xff);
	splx(s);
}

/*
 * Interrupts are let in between characters: a screenful of scrolling is
 * longer than the clock can wait.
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
	 * Otherwise it is parity: getty computes even parity for its own
	 * output, and writes it in raw mode, for the 7-bit terminals of the
	 * PDP-11's day.
	 */
	while (tp->t_outq.c_cc && (tp->t_state & TS_TTSTOP) == 0) {
		c = getc(&tp->t_outq);
		cnout(c & ((tp->t_flags & (LITOUT|PASS8)) ? 0xff : 0x7f));
		splx(s);
		(void) spltty();
	}
	if (vtok) {
		vtsync();
		if (vtpending() && !replying) {
			replying = 1;
			timeout(cnreply, (caddr_t)0, 1);
		}
	}
	ttyowake(tp);
out:
	splx(s);
}
