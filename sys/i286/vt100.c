/*
 * vt100.c - a DEC VT100 on the PC's screen, 25 lines of 80: what the
 * console's output means. vga.c puts it on the screen, and kbd.c sends
 * what a VT100's keys send.
 *
 * The VT100's control characters and escape sequences, its scrolling
 * region, origin and wrap modes (with the wrap pending after the last
 * column, termcap's xn), tab stops, line drawing characters and reports.
 * Beyond it, the VT102's inserting and deleting of characters and lines,
 * the ANSI cursor sequences programs use for those terminals and xterms,
 * ANSI colours, and hiding the cursor. Not here: 132 columns (changing to
 * or from them only clears the screen), double width and height lines,
 * smooth scrolling, VT52 mode, the keypad's application mode, and the
 * printer.
 *
 * An underlined character is shown cyan, as the colour adapters' text mode
 * has no underline; a monochrome adapter underlines. Characters of 0x80
 * and up are the adapter's own (code page 437).
 *
 * This is machine independent but for vga.c's routines and cnbell(), and
 * the host tests it with its own (tools/vttest.c).
 */

#include "param.h"
#include "vt.h"

#define	NPAR	16

/* where in a sequence the next character is */
#define	S_GROUND	0
#define	S_ESC		1
#define	S_CSI		2
#define	S_CHARSET	3	/* after ESC ( or ), the set */
#define	S_HASH		4	/* after ESC # */
#define	S_SKIP		5	/* after ESC and another intermediate */
#define	S_STRING	6	/* OSC and the like, to BEL or ESC \ */
#define	S_STRESC	7

/* rendition */
#define	R_BOLD		001
#define	R_UNDER		002
#define	R_BLINK		004
#define	R_REVERSE	010

#define	WHITE	7
#define	BLACK	0

/* what DECSC saves */
struct vtsave {
	int	s_row, s_col, s_wrap;
	int	s_rend, s_fg, s_bg;
	int	s_g[2], s_shift;
	int	s_origin;
};

int	vt_appcursor;
int	vt_newline;

static	int row, col;
static	int wrapnext;		/* the next character goes on a new line */
static	int top, bot;		/* the scrolling region */
static	int rend, fg, bg;
static	int g[2], shift;	/* G0 and G1: line drawing or not */
static	int autowrap, origin, insert, reversed, cursor;
static	struct vtsave saved;
static	char tabs[VT_COLS];

static	int state;
static	int par[NPAR], npar;
static	int private;		/* the sequence's <=>? or 0 */
static	int junk;		/* it has what no sequence here has */
static	int which;		/* the G of ESC ( or ) */

static	char reply[VT_REPLYLEN];
static	int nreply;

static	u_short line[VT_COLS];

/*
 * The DEC special graphics set, 0x5f to 0x7e, as code page 437 has it, or
 * as near as it comes: the control pictures are other symbols, and the
 * scan lines are horizontal lines or the underscore.
 */
static	char graphics[] = {
	0x20,					/* _ blank */
	0x04, 0xb1, 0x1a, 0x0c, 0x0d, 0x0a, 0xf8, 0xf1,	/* ` to g */
	0x0e, 0x0b, 0xd9, 0xbf, 0xda, 0xc0, 0xc5, 0xc4,	/* h to o */
	0xc4, 0xc4, 0xc4, 0x5f, 0xc3, 0xb4, 0xc1, 0xc2,	/* p to w */
	0xb3, 0xf3, 0xf2, 0xe3, 0xd8, 0x9c, 0xfa	/* x to ~ */
};

/* the adapter's colours, in ANSI's order */
static	char colors[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

/* An attribute with the screen's reverse video: its colours exchanged. */
static
flip(a)
	register int a;
{
	return ((a & 0x88) | ((a & 0x07) << 4) | ((a >> 4) & 0x07));
}

/* The attribute for the rendition r. */
static
attribute(r)
	register int r;
{
	register int a, f, b;

	if (vga_mono) {
		if (r & R_REVERSE)
			a = 0x70;
		else
			a = (r & R_UNDER) ? 0x01 : 0x07;
	} else {
		f = (r & R_UNDER) && fg == WHITE ? 3 : fg;
		b = bg;
		if (r & R_REVERSE)
			a = (f << 4) | b;
		else
			a = (b << 4) | f;
	}
	if ((r & R_BOLD) && (r & R_REVERSE) == 0)
		a |= 0x08;
	if (r & R_BLINK)
		a |= 0x80;
	if (reversed)
		a = flip(a);
	return (a);
}

/* What an erased cell holds: a blank on the background colour. */
static
blank()
{
	return ((attribute(0) << 8) | ' ');
}

static
erase(pos, n)
	int pos, n;
{
	vga_fill(pos, blank(), n);
	wrapnext = 0;
}

/* Move lines t to b up n, blank lines coming in at the bottom. */
static
scrollup(t, b, n)
	int t, b;
	register int n;
{
	if (n > b - t + 1)
		n = b - t + 1;
	vga_move((t + n) * VT_COLS, t * VT_COLS, (b - t + 1 - n) * VT_COLS);
	vga_fill((b - n + 1) * VT_COLS, blank(), n * VT_COLS);
}

/* And down, blank lines coming in at the top. */
static
scrolldown(t, b, n)
	int t, b;
	register int n;
{
	register int r;

	if (n > b - t + 1)
		n = b - t + 1;
	for (r = b; r >= t + n; r--)
		vga_move((r - n) * VT_COLS, r * VT_COLS, VT_COLS);
	vga_fill(t * VT_COLS, blank(), n * VT_COLS);
}

/* Down a line, scrolling at the region's bottom (IND). */
static
down()
{
	wrapnext = 0;
	if (row == bot)
		scrollup(top, bot, 1);
	else if (row < VT_ROWS - 1)
		row++;
}

/* Up a line, scrolling at its top (RI). */
static
up()
{
	wrapnext = 0;
	if (row == top)
		scrolldown(top, bot, 1);
	else if (row > 0)
		row--;
}

/* To line r, column c, kept on the screen, or in the region in origin mode. */
static
moveto(r, c)
	register int r, c;
{
	int low, high;

	low = origin ? top : 0;
	high = origin ? bot : VT_ROWS - 1;
	if (r < low)
		r = low;
	if (r > high)
		r = high;
	if (c < 0)
		c = 0;
	if (c > VT_COLS - 1)
		c = VT_COLS - 1;
	row = r;
	col = c;
	wrapnext = 0;
}

/* The cursor n lines up or down, stopping at a margin it is within. */
static
vertical(n)
	int n;
{
	register int r, stop;

	r = row + n;
	if (n < 0) {
		stop = row >= top ? top : 0;
		if (r < stop)
			r = stop;
	} else {
		stop = row <= bot ? bot : VT_ROWS - 1;
		if (r > stop)
			r = stop;
	}
	row = r;
	wrapnext = 0;
}

static
insertchars(n)
	register int n;
{
	register int pos, rest;

	rest = VT_COLS - col;
	if (n > rest)
		n = rest;
	pos = row * VT_COLS + col;
	vga_read(pos, line, rest - n);
	vga_write(pos + n, line, rest - n);
	erase(pos, n);
}

static
deletechars(n)
	register int n;
{
	register int pos, rest;

	rest = VT_COLS - col;
	if (n > rest)
		n = rest;
	pos = row * VT_COLS + col;
	vga_move(pos + n, pos, rest - n);
	erase(pos + rest - n, n);
}

/* A character that prints. */
static
print(c)
	register int c;
{
	u_short cell;

	if (g[shift] && c >= 0x5f && c <= 0x7e)
		c = graphics[c - 0x5f] & 0xff;
	if (wrapnext) {
		col = 0;
		down();
	}
	if (insert)
		insertchars(1);
	cell = (attribute(rend) << 8) | c;
	vga_write(row * VT_COLS + col, &cell, 1);
	if (col < VT_COLS - 1)
		col++;
	else if (autowrap)
		wrapnext = 1;
}

static
savecursor()
{
	saved.s_row = row;
	saved.s_col = col;
	saved.s_wrap = wrapnext;
	saved.s_rend = rend;
	saved.s_fg = fg;
	saved.s_bg = bg;
	saved.s_g[0] = g[0];
	saved.s_g[1] = g[1];
	saved.s_shift = shift;
	saved.s_origin = origin;
}

static
restorecursor()
{
	origin = saved.s_origin;
	moveto(saved.s_row, saved.s_col);
	wrapnext = saved.s_wrap;
	rend = saved.s_rend;
	fg = saved.s_fg;
	bg = saved.s_bg;
	g[0] = saved.s_g[0];
	g[1] = saved.s_g[1];
	shift = saved.s_shift;
}

/* As switched on (RIS), with the screen clear. */
vtinit()
{
	register int i;

	row = col = 0;
	top = 0;
	bot = VT_ROWS - 1;
	rend = 0;
	fg = WHITE;
	bg = BLACK;
	g[0] = g[1] = shift = 0;
	autowrap = cursor = 1;
	origin = insert = reversed = 0;
	vt_appcursor = vt_newline = 0;
	state = S_GROUND;
	nreply = 0;
	for (i = 0; i < VT_COLS; i++)
		tabs[i] = i && (i & 7) == 0;
	savecursor();
	erase(0, VT_CELLS);
}

/* The screen's reverse video (DECSCNM), on or off. */
static
screenmode(on)
	int on;
{
	register int i, r;

	if (on == reversed)
		return;
	reversed = on;
	for (r = 0; r < VT_ROWS; r++) {
		vga_read(r * VT_COLS, line, VT_COLS);
		for (i = 0; i < VT_COLS; i++)
			line[i] = (flip((line[i] >> 8) & 0xff) << 8) |
			    (line[i] & 0xff);
		vga_write(r * VT_COLS, line, VT_COLS);
	}
}

/* Add s, then n in decimal if it is not negative, to the reply. */
static
answer(s, n)
	register char *s;
	int n;
{
	while (*s && nreply < VT_REPLYLEN)
		reply[nreply++] = *s++;
	if (n >= 0) {
		if (n >= 10)
			answer("", n / 10);
		if (nreply < VT_REPLYLEN)
			reply[nreply++] = '0' + n % 10;
	}
}

/*
 * Take the answers to the reports asked for, up to VT_REPLYLEN characters,
 * which the terminal sends as if typed; how many there are.
 */
vtreply(buf)
	register char *buf;
{
	register int i, n;

	n = nreply;
	for (i = 0; i < n; i++)
		buf[i] = reply[i];
	nreply = 0;
	return (n);
}

vtpending()
{
	return (nreply);
}

/* The cursor shown where it is: after a run of output. */
vtsync()
{
	vga_cursor(row * VT_COLS + col, cursor);
}

/* A control character, which acts even in the middle of a sequence. */
static
control(c)
	int c;
{
	switch (c) {
	case 007:
		cnbell();
		break;
	case '\b':
		if (col > 0)
			col--;
		wrapnext = 0;
		break;
	case '\t':
		while (col < VT_COLS - 1)
			if (tabs[++col])
				break;
		wrapnext = 0;
		break;
	case '\n':
	case 013:
	case 014:
		if (vt_newline)
			col = 0;
		down();
		break;
	case '\r':
		col = 0;
		wrapnext = 0;
		break;
	case 016:		/* SO */
		shift = 1;
		break;
	case 017:		/* SI */
		shift = 0;
		break;
	case 030:		/* CAN */
	case 032:		/* SUB */
		state = S_GROUND;
		break;
	case 033:
		state = S_ESC;
		break;
	}
}

/* The character after ESC. */
static
escape(c)
	int c;
{
	register int i;

	state = S_GROUND;
	switch (c) {
	case '[':
		state = S_CSI;
		for (i = 0; i < NPAR; i++)
			par[i] = 0;
		npar = 0;
		private = junk = 0;
		break;
	case ']':		/* OSC, DCS, SOS, PM, APC */
	case 'P':
	case 'X':
	case '^':
	case '_':
		state = S_STRING;
		break;
	case '(':
	case ')':
		which = c == ')';
		state = S_CHARSET;
		break;
	case '#':
		state = S_HASH;
		break;
	case '7':
		savecursor();
		break;
	case '8':
		restorecursor();
		break;
	case 'D':
		down();
		break;
	case 'E':
		col = 0;
		down();
		break;
	case 'H':
		tabs[col] = 1;
		break;
	case 'M':
		up();
		break;
	case 'Z':		/* DECID */
		answer("\033[?1;2c", -1);
		break;
	case 'c':
		vtinit();
		break;
	default:		/* ESC = and ESC > among them */
		if (c >= ' ' && c <= '/')
			state = S_SKIP;
		break;
	}
}

/* SM and RM, ANSI's modes and DEC's. */
static
setmode(on)
	int on;
{
	register int i;

	for (i = 0; i <= npar; i++) {
		if (private == 0) {
			if (par[i] == 4)
				insert = on;
			else if (par[i] == 20)
				vt_newline = on;
			continue;
		}
		if (private != '?')
			continue;
		switch (par[i]) {
		case 1:
			vt_appcursor = on;
			break;
		case 3:		/* DECCOLM */
			top = 0;
			bot = VT_ROWS - 1;
			erase(0, VT_CELLS);
			moveto(0, 0);
			break;
		case 5:
			screenmode(on);
			break;
		case 6:
			origin = on;
			moveto(on ? top : 0, 0);
			break;
		case 7:
			autowrap = on;
			if (!on)
				wrapnext = 0;
			break;
		case 25:
			cursor = on;
			break;
		}
	}
}

/* SGR. */
static
rendition()
{
	register int i, p;

	for (i = 0; i <= npar; i++) {
		p = par[i];
		if (p >= 30 && p <= 37)
			fg = colors[p - 30];
		else if (p >= 40 && p <= 47)
			bg = colors[p - 40];
		else switch (p) {
		case 0:
			rend = 0;
			fg = WHITE;
			bg = BLACK;
			break;
		case 1:
			rend |= R_BOLD;
			break;
		case 4:
			rend |= R_UNDER;
			break;
		case 5:
			rend |= R_BLINK;
			break;
		case 7:
			rend |= R_REVERSE;
			break;
		case 22:
			rend &= ~R_BOLD;
			break;
		case 24:
			rend &= ~R_UNDER;
			break;
		case 25:
			rend &= ~R_BLINK;
			break;
		case 27:
			rend &= ~R_REVERSE;
			break;
		case 39:
			fg = WHITE;
			break;
		case 49:
			bg = BLACK;
			break;
		}
	}
}

/* The end of a control sequence, ESC [ par ; ... c. */
static
sequence(c)
	int c;
{
	register int n, pos;

	if (junk)
		return;
	if (c == 'h' || c == 'l') {
		setmode(c == 'h');
		return;
	}
	if (private)
		return;
	n = par[0] ? par[0] : 1;	/* a count: 0 means 1 */
	if (n > VT_COLS)
		n = VT_COLS;
	pos = row * VT_COLS + col;
	switch (c) {
	case 'A':
		vertical(-n);
		break;
	case 'B':
	case 'e':
		vertical(n);
		break;
	case 'C':
	case 'a':
		moveto(row, col + n);
		break;
	case 'D':
		moveto(row, col - n);
		break;
	case 'E':
		col = 0;
		vertical(n);
		break;
	case 'F':
		col = 0;
		vertical(-n);
		break;
	case 'G':
	case '`':
		moveto(row, n - 1);
		break;
	case 'd':
		moveto((origin ? top : 0) + n - 1, col);
		break;
	case 'H':
	case 'f':
		if (par[1] > VT_COLS)
			par[1] = VT_COLS;
		moveto((origin ? top : 0) + n - 1,
		    (par[1] ? par[1] : 1) - 1);
		break;
	case 'J':
		if (par[0] == 0)
			erase(pos, VT_CELLS - pos);
		else if (par[0] == 1)
			erase(0, pos + 1);
		else if (par[0] == 2)
			erase(0, VT_CELLS);
		break;
	case 'K':
		if (par[0] == 0)
			erase(pos, VT_COLS - col);
		else if (par[0] == 1)
			erase(pos - col, col + 1);
		else if (par[0] == 2)
			erase(pos - col, VT_COLS);
		break;
	case 'L':
		if (row >= top && row <= bot) {
			scrolldown(row, bot, n);
			col = 0;
			wrapnext = 0;
		}
		break;
	case 'M':
		if (row >= top && row <= bot) {
			scrollup(row, bot, n);
			col = 0;
			wrapnext = 0;
		}
		break;
	case '@':
		insertchars(n);
		break;
	case 'P':
		deletechars(n);
		break;
	case 'X':
		if (n > VT_COLS - col)
			n = VT_COLS - col;
		erase(pos, n);
		break;
	case 'S':
		scrollup(top, bot, n);
		break;
	case 'T':
		scrolldown(top, bot, n);
		break;
	case 'c':		/* DA: a VT100 with the advanced video */
		if (par[0] == 0)
			answer("\033[?1;2c", -1);
		break;
	case 'g':
		if (par[0] == 0)
			tabs[col] = 0;
		else if (par[0] == 3)
			bzero(tabs, sizeof(tabs));
		break;
	case 'm':
		rendition();
		break;
	case 'n':
		if (par[0] == 5)
			answer("\033[0n", -1);
		else if (par[0] == 6) {
			answer("\033[", row - (origin ? top : 0) + 1);
			answer(";", col + 1);
			answer("R", -1);
		}
		break;
	case 'r':
		n = par[0] ? par[0] : 1;
		pos = par[1] ? par[1] : VT_ROWS;
		if (pos > VT_ROWS)
			pos = VT_ROWS;
		if (n < pos) {
			top = n - 1;
			bot = pos - 1;
			moveto(origin ? top : 0, 0);
		}
		break;
	case 's':
		savecursor();
		break;
	case 'u':
		restorecursor();
		break;
	}
}

/* One character of the console's output. */
vtputc(c)
	register int c;
{
	register int i;

	c &= 0xff;
	if (c < ' ') {
		/* a string ends at BEL, and holds the others */
		if (state == S_STRING || state == S_STRESC) {
			if (c == 007 || c == 030 || c == 032)
				state = S_GROUND;
			else if (c == 033)
				state = S_STRESC;
			return;
		}
		control(c);
		return;
	}
	if (c == 0177)
		return;
	switch (state) {
	case S_GROUND:
		print(c);
		break;
	case S_ESC:
		escape(c);
		break;
	case S_CSI:
		if (c >= '0' && c <= '9') {
			if (par[npar] < 1000)
				par[npar] = par[npar] * 10 + c - '0';
		} else if (c == ';') {
			if (npar < NPAR - 1)
				npar++;
			else
				junk = 1;
		} else if (c >= '<' && c <= '?')
			private = c;
		else if (c >= '@' && c <= '~') {
			state = S_GROUND;
			sequence(c);
		} else
			junk = 1;
		break;
	case S_CHARSET:
		g[which] = c == '0' || c == '2';
		state = S_GROUND;
		break;
	case S_HASH:
		if (c == '8') {		/* DECALN: a screen of E */
			top = 0;
			bot = VT_ROWS - 1;
			for (i = 0; i < VT_COLS; i++)
				line[i] = (attribute(0) << 8) | 'E';
			for (i = 0; i < VT_ROWS; i++)
				vga_write(i * VT_COLS, line, VT_COLS);
			moveto(0, 0);
		}
		state = S_GROUND;
		break;
	case S_SKIP:
		if (c > '/')
			state = S_GROUND;
		break;
	case S_STRESC:		/* ESC \ ends it; ESC anything else too */
		state = S_GROUND;
		if (c != '\\')
			escape(c);
		break;
	case S_STRING:
		break;
	}
}
