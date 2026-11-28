/*
 * cursestest.c - the boot test's check of libcurses and libtermcap: the
 * terminal's description from /etc/termcap, a window drawn on it, and the
 * screen read back.  With TERM set to vt100; prints "cursestest: ok".
 */

#include <curses.h>

main()
{
	WINDOW *w;
	char buf[64];
	int lines, cols, good, i;

	if (initscr() == (WINDOW *)ERR || !CM || !CL) {
		printf("cursestest: no terminal\n");
		return (1);
	}
	lines = LINES;
	cols = COLS;
	clear();
	w = newwin(5, 30, 3, 10);
	box(w, '|', '-');
	wmove(w, 2, 2);
	wstandout(w);
	waddstr(w, "drawn by ");
	wstandend(w);
	wprintw(w, "curses %d", 286);
	refresh();
	wrefresh(w);
	for (i = 0; i < 24; i++) {
		wmove(w, 2, 2 + i);
		buf[i] = winch(w) & 0177;
	}
	buf[i] = 0;
	good = strncmp(buf, "drawn by curses 286", 19) == 0;
	move(lines - 2, 0);
	refresh();
	endwin();
	printf("cursestest: %d lines, %d columns: %s\n", lines, cols,
	    good ? "ok" : buf);
	return (!good);
}
