/*
 * vttest.c - the console's VT100 emulator (sys/i286/vt100.c) on the host,
 * with an array for the screen and these routines in place of vga.c's,
 * which check that nothing reaches past it: on the 286 that would be a
 * fault in the kernel.
 *
 * Each case writes to the terminal and says what some lines of the screen,
 * the cursor, attributes or the answers sent back must then be; at the end
 * random output is poured in.  Built, with the compiler's checks for
 * undefined behaviour, array bounds among them, and run by "make -C sys
 * vttest".
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../sys/i286/vt100.c"

#define	CELLS	VT_CELLS

int	vga_mono;
static	u_short screen[CELLS];
static	int curpos, curon, bells;

static void
inside(int pos, int n)
{
	assert(pos >= 0 && n >= 0 && pos + n <= CELLS);
}

vga_write(int pos, u_short *buf, int n)
{
	if (n <= 0)
		return 0;
	inside(pos, n);
	memcpy(screen + pos, buf, n * 2);
	return 0;
}

vga_read(int pos, u_short *buf, int n)
{
	if (n <= 0)
		return 0;
	inside(pos, n);
	memcpy(buf, screen + pos, n * 2);
	return 0;
}

/* as the 286's: a word at a time from the lowest */
vga_move(int from, int to, int n)
{
	int i;

	if (n <= 0)
		return 0;
	inside(from, n);
	inside(to, n);
	assert(to < from || to >= from + n);
	for (i = 0; i < n; i++)
		screen[to + i] = screen[from + i];
	return 0;
}

vga_fill(int pos, int cell, int n)
{
	if (n <= 0)
		return 0;
	inside(pos, n);
	while (n--)
		screen[pos++] = cell;
	return 0;
}

vga_cursor(int pos, int on)
{
	inside(pos, 1);
	curpos = pos;
	curon = on;
	return 0;
}

cnbell()
{
	bells++;
	return 0;
}

static	int failed, cases;
static	const char *name;

static void
put(const char *s)
{
	while (*s)
		vtputc(*s++ & 0xff);
	vtsync();
}

static void
begin(const char *what)
{
	name = what;
	cases++;
	vtinit();
	vtsync();
}

static void
fail(const char *what, const char *want, const char *got)
{
	printf("vttest: %s: %s: want \"%s\", got \"%s\"\n", name, what,
	    want, got);
	failed++;
}

/* Line r's characters, without the blanks at its end, must be want. */
static void
text(int r, const char *want)
{
	char got[VT_COLS + 1], what[16];
	int i;

	for (i = 0; i < VT_COLS; i++)
		got[i] = screen[r * VT_COLS + i] & 0xff;
	while (i && got[i - 1] == ' ')
		i--;
	got[i] = 0;
	if (strcmp(got, want)) {
		sprintf(what, "line %d", r);
		fail(what, want, got);
	}
}

static void
number(const char *what, int want, int got)
{
	char w[16], g[16];

	if (want != got) {
		sprintf(w, "%#x", want);
		sprintf(g, "%#x", got);
		fail(what, w, g);
	}
}

static void
at(int r, int c)
{
	number("cursor line", r, curpos / VT_COLS);
	number("cursor column", c, curpos % VT_COLS);
}

static void
attr(int r, int c, int want)
{
	number("attribute", want, screen[r * VT_COLS + c] >> 8);
}

static void
answered(const char *want)
{
	char got[VT_REPLYLEN + 1];

	got[vtreply(got)] = 0;
	if (strcmp(got, want))
		fail("answer", want, got);
}

/* A letter on each line: A on the first. */
static void
letters(void)
{
	char s[16];
	int i;

	for (i = 0; i < VT_ROWS; i++) {
		sprintf(s, "\033[%d;1H%c", i + 1, 'A' + i);
		put(s);
	}
}

static void
xs(int n)
{
	while (n--)
		put("x");
}

static void
cases_(void)
{
	int i;

	begin("text");
	put("hello\r\nworld");
	text(0, "hello");
	text(1, "world");
	at(1, 5);
	attr(0, 0, 0x07);
	number("cursor shown", 1, curon);

	begin("line feed keeps the column");
	put("ab\ncd\013e\014f");
	text(1, "  cd");
	text(2, "    e");
	text(3, "     f");

	begin("new line mode");
	put("\033[20hab\ncd");
	text(1, "cd");
	number("LNM", 1, vt_newline);
	put("\033[20l");
	number("LNM", 0, vt_newline);

	begin("wrap waits for the next character");
	xs(80);
	at(0, 79);
	text(1, "");
	put("y");
	text(1, "y");
	at(1, 1);

	begin("return after the last column stays on the line");
	xs(80);
	put("\r\ny");
	text(1, "y");
	text(2, "");

	begin("backspace after the last column");
	xs(80);
	put("\bz");
	number("column 78", 'z', screen[78] & 0xff);
	text(1, "");

	begin("no autowrap");
	put("\033[?7l");
	xs(85);
	put("z");
	text(1, "");
	at(0, 79);
	number("last", 'z', screen[79] & 0xff);

	begin("scroll");
	letters();
	put("\r\nlast");
	text(0, "B");
	text(23, "Y");
	text(24, "last");

	begin("wrap at the bottom scrolls");
	letters();
	put("\033[25;80Hxy");
	text(0, "B");
	text(24, "y");

	begin("scrolling region");
	letters();
	put("\033[5;10r");
	at(0, 0);
	put("\033[10;1H\n");
	text(3, "D");
	text(4, "F");
	text(8, "J");
	text(9, "");
	text(10, "K");
	put("\033[5;1H\033M");
	text(4, "");
	text(5, "F");
	text(9, "J");
	text(10, "K");

	begin("cursor movement stops at the margins");
	put("\033[5;10r\033[7;1H\033[99A");
	at(4, 0);
	put("\033[99B");
	at(9, 0);
	put("\033[2;1H\033[99A");
	at(0, 0);
	put("\033[20;1H\033[99B");
	at(24, 0);
	put("\033[r\033[99;99H");
	at(24, 79);
	put("\033[H\033[3C\033[2B\033[D\033[A");
	at(1, 2);

	begin("a region that is none is ignored");
	letters();
	put("\033[10;5r\033[30;40r\033[25;1H\n");
	text(0, "B");

	begin("below the region the last line does not scroll");
	letters();
	put("\033[1;24r\033[25;1H\n\n");
	text(0, "A");
	text(24, "Y");
	at(24, 0);

	begin("origin mode");
	put("\033[5;10r\033[?6h");
	at(4, 0);
	put("\033[2;3Hq");
	text(5, "  q");
	put("\033[99;1H");
	at(9, 0);
	put("\033[6n");
	answered("\033[6;1R");
	put("\033[?6l");
	at(0, 0);

	begin("erase in line");
	put("abcdefgh\033[1;4H\033[K");
	text(0, "abc");
	put("\r\nabcdefgh\033[2;4H\033[1K");
	text(1, "    efgh");
	put("\033[2K");
	text(1, "");
	at(1, 3);

	begin("erase in display");
	letters();
	put("\033[10;1H\033[J");
	text(8, "I");
	text(9, "");
	text(24, "");
	put("\033[3;1H\033[1J");
	text(2, "");
	text(3, "D");
	put("\033[2J");
	text(3, "");
	at(2, 0);

	begin("termcap's clear");
	put("junk\033[;H\033[2J");
	text(0, "");
	at(0, 0);

	begin("insert and delete lines");
	letters();
	put("\033[3;5H\033[2L");
	at(2, 0);
	text(1, "B");
	text(2, "");
	text(4, "C");
	text(24, "W");
	put("\033[3M");
	text(2, "D");
	text(22, "");
	put("\033[1;10r\033[5;1H\033[99M");
	text(3, "E");
	text(4, "");
	text(10, "L");

	begin("insert, delete and erase characters");
	put("abcdefgh\033[1;3H\033[2@");
	text(0, "ab  cdefgh");
	put("\033[3P");
	text(0, "abdefgh");
	put("\033[2X");
	text(0, "ab  fgh");
	put("\033[200@");
	text(0, "ab");
	put("\033[1;1H\033[200P");
	text(0, "");

	begin("insert mode");
	put("world\r\033[4hhello \033[4l!");
	text(0, "hello !orld");

	begin("insert at the line's end");
	put("\033[4h\033[1;79Habc");
	number("78", 'a', screen[78] & 0xff);
	text(1, "c");

	begin("tabs");
	put("\ta\tb");
	text(0, "        a       b");
	put("\r\033[3g\033[1;5H\033H\r\tc");
	number("column 4", 'c', screen[4] & 0xff);
	put("\t");
	at(0, 79);
	put("\r\033[5G\033[g\r\t");
	at(0, 79);

	begin("rendition");
	put("\033[1mb\033[m\033[4mu\033[24m\033[5mk\033[25m\033[7mr");
	put("\033[mn\033[1;7mx");
	attr(0, 0, 0x0f);
	attr(0, 1, 0x03);
	attr(0, 2, 0x87);
	attr(0, 3, 0x70);
	attr(0, 4, 0x07);
	attr(0, 5, 0x70);

	begin("colours");
	put("\033[31ma\033[44mb\033[7mc\033[27;39;49md\033[32;4me");
	attr(0, 0, 0x04);
	attr(0, 1, 0x14);
	attr(0, 2, 0x41);
	attr(0, 3, 0x07);
	attr(0, 4, 0x02);

	begin("erasing keeps the background only");
	put("\033[44;1;7m\033[2J");
	attr(5, 5, 0x17);

	begin("reverse screen");
	put("a\033[7mb\033[m\033[?5h");
	attr(0, 0, 0x70);
	attr(0, 1, 0x07);
	attr(9, 9, 0x70);
	put("c");
	attr(0, 2, 0x70);
	put("\033[?5l");
	attr(0, 0, 0x07);
	attr(0, 1, 0x70);
	attr(0, 2, 0x07);

	begin("monochrome");
	vga_mono = 1;
	put("\033[31ma\033[4mu\033[7mr\033[0;1mb");
	attr(0, 0, 0x07);
	attr(0, 1, 0x01);
	attr(0, 2, 0x70);
	attr(0, 3, 0x0f);
	vga_mono = 0;

	begin("line drawing");
	put("\033(0lqk\033(Blqk");
	text(0, "\332\304\277lqk");
	put("\r\n\033)0q\016q\017q");
	text(1, "q\304q");

	begin("save and restore");
	put("\033[3;4H\033[1m\033(0\0337\033[m\033(B\033[10;10Hx\0338q");
	text(2, "   \304");
	attr(2, 3, 0x0f);
	at(2, 4);
	put("\033[s\033[H\033[u");
	at(2, 4);

	begin("index and next line");
	put("ab\033Dc\033Ed\033Me");
	text(0, "ab");
	text(1, " ec");
	text(2, "d");

	begin("reports");
	put("\033[c");
	answered("\033[?1;2c");
	put("\033Z");
	answered("\033[?1;2c");
	put("\033[5n");
	answered("\033[0n");
	put("\033[13;40H\033[6n");
	answered("\033[13;40R");
	/* the answers themselves, echoed, ask for nothing */
	put("\033[?1;2c\033[0n\033[13;40R");
	answered("");
	for (i = 0; i < 20; i++)
		put("\033[6n");
	number("a full reply", VT_REPLYLEN, vtpending());

	begin("application cursor keys, as termcap's ks and ke");
	put("\033[?1h\033=");
	number("DECCKM", 1, vt_appcursor);
	put("\033[?1l\033>");
	number("DECCKM", 0, vt_appcursor);
	text(0, "");

	begin("the cursor hidden");
	put("\033[?25l");
	number("cursor shown", 0, curon);
	put("\033[?25h");
	number("cursor shown", 1, curon);

	begin("termcap's is and rs");
	put("\033[1;24r\033[24;1H");
	at(23, 0);
	put("\033>\033[?3l\033[?4l\033[?5l\033[?7h\033[?8h");
	text(0, "");

	begin("controls within a sequence");
	put("abc\033[\b2\rCx");
	text(0, "abx");

	begin("cancel, and an escape that starts again");
	put("\033[12\030a\033[3\032b\033[44\033[2Cc");
	text(0, "ab  c");

	begin("what is not understood is not printed");
	put("\033[>c\033[!p\033[1$ra\033 Fb\033%Gc\033[?2004hd");
	put("\033]0;title\007e\033]2;t\033\\f\033Pq\nz\033\\g");
	put("\033[1;2;3;4;5;6;7;8;9;1;2;3;4;5;6;7;8;9mh\177");
	vtputc(0);
	put("i");
	text(0, "abcdefghi");
	text(1, "");
	answered("");

	begin("large numbers");
	put("\033[99999999999;99999999999Hz\033[65535A\033[40000@");
	number("corner", 'z', screen[CELLS - 1] & 0xff);

	begin("high characters are the adapter's");
	put("\311\315\273");
	text(0, "\311\315\273");

	begin("bell");
	bells = 0;
	put("a\007b");
	number("bells", 1, bells);
	text(0, "ab");

	begin("alignment");
	put("\033#8");
	number("first", 'E', screen[0] & 0xff);
	number("last", 'E', screen[CELLS - 1] & 0xff);

	begin("reset");
	put("junk\033[5;10r\033[?6h\033[7m\033(0\033cq");
	text(0, "q");
	attr(0, 0, 0x07);
	put("\033[25;1H");
	at(24, 0);
}

/* Sequences of everything, at random: nothing may reach off the screen. */
static void
pour(long n)
{
	static const char *pieces[] = {
		"\033", "[", "[", ";", ";", "?", "0", "1", "2", "5", "6",
		"9", "25", "80", "999", "@", "A", "B", "C", "D", "E", "F",
		"G", "H", "J", "K", "L", "M", "P", "S", "T", "X", "c", "d",
		"g", "h", "l", "m", "n", "r", "s", "u", "7", "8", "#", "(",
		")", "]", "\\", "\r", "\n", "\t", "\b", "\007", "\016",
		"\017", "\030", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", " "
	};
	char buf[VT_REPLYLEN];

	name = "random output";
	cases++;
	vtinit();
	srandom(1);
	while (n--) {
		if (random() % 20 == 0)
			vtputc(random() & 0xff);
		else
			put(pieces[random() %
			    (sizeof(pieces) / sizeof(pieces[0]))]);
		if (n % 1000 == 0) {
			vga_mono = random() & 1;
			vtreply(buf);
		}
		assert(row >= 0 && row < VT_ROWS && col >= 0 && col < VT_COLS);
		assert(top >= 0 && top < bot && bot < VT_ROWS);
	}
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	cases_();
	pour(1000000L);
	printf("vttest: %d cases, %d failures\n", cases, failed);
	return failed != 0;
}
