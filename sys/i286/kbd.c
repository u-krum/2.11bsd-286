/*
 * kbd.c - the AT keyboard as console input: set 1 scan codes, as the
 * 8042 translates them, with shift, control and caps lock. Each character
 * goes to cnrint() (cons.c).
 */

#include "param.h"
#include "machine.h"

static char normal[] = {
	0, 033, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=',
	'\b', '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[',
	']', '\r', 0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',
	'\'', '`', 0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.',
	'/', 0, '*', 0, ' '
};

static char shifted[] = {
	0, 033, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+',
	'\b', '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{',
	'}', '\r', 0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',
	'"', '~', 0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>',
	'?', 0, '*', 0, ' '
};

#define	SC_LSHIFT	0x2a
#define	SC_RSHIFT	0x36
#define	SC_CTRL		0x1d
#define	SC_CAPS		0x3a

static int shift, ctrl, caps;

kbdintr()
{
	register int code, c;

	code = inb(0x60);
	switch (code & 0x7f) {
	case SC_LSHIFT:
	case SC_RSHIFT:
		shift = (code & 0x80) == 0;
		return;
	case SC_CTRL:
		ctrl = (code & 0x80) == 0;
		return;
	case SC_CAPS:
		if ((code & 0x80) == 0)
			caps = !caps;
		return;
	}
	if ((code & 0x80) || code >= sizeof(normal))
		return;
	c = shift ? shifted[code] : normal[code];
	if (c == 0)
		return;
	if (caps && c >= 'a' && c <= 'z')
		c += 'A' - 'a';
	else if (caps && c >= 'A' && c <= 'Z')
		c += 'a' - 'A';
	if (ctrl && c >= '@' && c <= '~')
		c &= 037;
	cnrint(c);
}
