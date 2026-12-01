/*
 * kbd.c - the AT keyboard as console input: set 1 scan codes, as the
 * 8042 translates them. What the keys send is what a VT100's, or for
 * those it lacks a VT220's, send, each character going to cnrint()
 * (cons.c):
 *
 *	arrows			ESC [ A to D, or ESC O A to D when the
 *				screen is told (DECCKM, vt100.c)
 *	F1 to F4		ESC O P to S, the VT100's PF1 to PF4
 *	F5 to F12		ESC [ 15 17 18 19 20 21 23 24 ~
 *	Home Insert Delete	ESC [ 1 ~, ESC [ 2 ~, DEL
 *	End PageUp PageDown	ESC [ 4 ~, ESC [ 5 ~, ESC [ 6 ~
 *	Backspace		DEL, the tty's erase; with control, ^H
 *
 * Alt sends ESC before the character. The keypad types digits with Num
 * Lock on, as it starts, and moves with it off or with shift. The
 * keyboard's lights are left as they were.
 */

#include "param.h"
#include "machine.h"
#include "vt.h"

#define	KBD_DATA	0x60
#define	KBD_STATUS	0x64
#define	KBS_FULL	0x01		/* a byte is waiting */

static char normal[] = {
	0, 033, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=',
	0177, '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[',
	']', '\r', 0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',
	'\'', '`', 0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.',
	'/', 0, '*', 0, ' '
};

static char shifted[] = {
	0, 033, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+',
	0177, '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{',
	'}', '\r', 0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',
	'"', '~', 0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>',
	'?', 0, '*', 0, ' '
};

/* the keypad, from SC_PAD7, as digits */
static char pad[] = "789-456+1230.";

#define	SC_BACKSPACE	0x0e
#define	SC_ENTER	0x1c
#define	SC_CTRL		0x1d
#define	SC_SLASH	0x35
#define	SC_LSHIFT	0x2a
#define	SC_RSHIFT	0x36
#define	SC_ALT		0x38
#define	SC_CAPS		0x3a
#define	SC_F1		0x3b
#define	SC_F10		0x44
#define	SC_NUMLOCK	0x45
#define	SC_PAD7		0x47
#define	SC_PADDOT	0x53
#define	SC_102ND	0x56		/* beside the left shift, abroad */
#define	SC_F11		0x57
#define	SC_F12		0x58
#define	SC_E0		0xe0		/* the next is of the other keys */
#define	SC_E1		0xe1		/* Pause: two more */

/* the modifiers down, the left key and the right */
#define	M_LSHIFT	001
#define	M_RSHIFT	002
#define	M_SHIFT		(M_LSHIFT|M_RSHIFT)
#define	M_LCTRL		004
#define	M_RCTRL		010
#define	M_CTRL		(M_LCTRL|M_RCTRL)
#define	M_LALT		020
#define	M_RALT		040
#define	M_ALT		(M_LALT|M_RALT)

static int mods, caps;
static int numlock = 1;
static int extended;		/* the last byte was SC_E0 */
static int skip;		/* bytes of a Pause to come */

static
type(s)
	register char *s;
{
	while (*s)
		cnrint(*s++ & 0xff);
}

/* ESC [ n ~ */
static
tilde(n)
	int n;
{
	cnrint(033);
	cnrint('[');
	if (n >= 10)
		cnrint('0' + n / 10);
	cnrint('0' + n % 10);
	cnrint('~');
}

/* A key that moves or edits: the one a keypad's scan code is without 8s. */
static
editkey(code)
	int code;
{
	register int arrow;

	arrow = 0;
	switch (code) {
	case 0x47:			/* Home */
		tilde(1);
		break;
	case 0x48:			/* up */
		arrow = 'A';
		break;
	case 0x49:			/* PageUp */
		tilde(5);
		break;
	case 0x4b:			/* left */
		arrow = 'D';
		break;
	case 0x4d:			/* right */
		arrow = 'C';
		break;
	case 0x4f:			/* End */
		tilde(4);
		break;
	case 0x50:			/* down */
		arrow = 'B';
		break;
	case 0x51:			/* PageDown */
		tilde(6);
		break;
	case 0x52:			/* Insert */
		tilde(2);
		break;
	case 0x53:			/* Delete */
		cnrint(0177);
		break;
	}
	if (arrow) {
		cnrint(033);
		cnrint(vt_appcursor ? 'O' : '[');
		cnrint(arrow);
	}
}

static
function(code)
	int code;
{
	static char num[] = { 15, 17, 18, 19, 20, 21, 23, 24 };
	register int n;

	n = code <= SC_F10 ? code - SC_F1 : code - SC_F11 + 10;
	if (n < 4) {
		type("\033O");
		cnrint('P' + n);
	} else
		tilde(num[n - 4]);
}

/* A character of the keys, with what the modifiers make of it. */
static
key(c)
	register int c;
{
	if (mods & M_CTRL) {
		if (c >= '@' && c <= '~')
			c &= 037;
		else if (c == ' ' || c == '2')
			c = 0;
		else if (c == '6')
			c = 036;		/* ^^ */
		else if (c == '-' || c == '/')
			c = 037;		/* ^_ */
		else if (c == 0177)
			c = '\b';
	}
	if (mods & M_ALT)
		cnrint(033);
	cnrint(c);
	if (c == '\r' && vt_newline)
		cnrint('\n');
}

/* The modifier code's bit; the other keys' side is the right one. */
static
modifier(code, e0)
	int code, e0;
{
	switch (code) {
	case SC_LSHIFT:
		return (M_LSHIFT);
	case SC_RSHIFT:
		return (M_RSHIFT);
	case SC_CTRL:
		return (e0 ? M_RCTRL : M_LCTRL);
	case SC_ALT:
		return (e0 ? M_RALT : M_LALT);
	}
	return (0);
}

static
scan(byte)
	int byte;
{
	register int code, c, m;
	int e0, up;

	if (skip) {
		skip--;
		return;
	}
	if (byte == SC_E1) {
		skip = 2;
		return;
	}
	if (byte == SC_E0) {
		extended = 1;
		return;
	}
	e0 = extended;
	extended = 0;
	code = byte & 0x7f;
	up = byte & 0x80;
	/* the shifts the keyboard makes up around the other keys */
	if (e0 && (code == SC_LSHIFT || code == SC_RSHIFT))
		return;
	if (m = modifier(code, e0)) {
		if (up)
			mods &= ~m;
		else
			mods |= m;
		return;
	}
	if (up)
		return;
	if (e0) {
		if (code == SC_ENTER)
			key('\r');
		else if (code == SC_SLASH)
			key('/');
		else if (code >= SC_PAD7 && code <= SC_PADDOT)
			editkey(code);
		return;
	}
	if (code == SC_CAPS) {
		caps = !caps;
		return;
	}
	if (code == SC_NUMLOCK) {
		numlock = !numlock;
		return;
	}
	if ((code >= SC_F1 && code <= SC_F10) ||
	    code == SC_F11 || code == SC_F12) {
		function(code);
		return;
	}
	if (code >= SC_PAD7 && code <= SC_PADDOT) {
		c = pad[code - SC_PAD7];
		/* the keypad's - and + do not move */
		if (c == '-' || c == '+' ||
		    (numlock && (mods & M_SHIFT) == 0))
			key(c);
		else
			editkey(code);
		return;
	}
	if (code == SC_102ND) {
		key((mods & M_SHIFT) ? '|' : '\\');
		return;
	}
	if (code >= sizeof(normal))
		return;
	c = (mods & M_SHIFT) ? shifted[code] : normal[code];
	c &= 0xff;
	if (c == 0)
		return;
	if (caps && c >= 'a' && c <= 'z')
		c += 'A' - 'a';
	else if (caps && c >= 'A' && c <= 'Z')
		c += 'a' - 'A';
	key(c);
}

kbdintr()
{
	scan(inb(KBD_DATA));
}

/*
 * Once: take what the keyboard has already sent, as the 8042 interrupts
 * again only when it has been read, and let it interrupt.
 */
kbdinit()
{
	static int ready;
	register int i, s;

	if (ready)
		return;
	ready = 1;
	s = spltty();
	for (i = 0; i < 16 && (inb(KBD_STATUS) & KBS_FULL); i++)
		(void) inb(KBD_DATA);
	pic_enable(1);
	splx(s);
}
