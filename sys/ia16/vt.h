/*
 * vt.h - the console on the screen: what the VT100 emulator (vt100.c),
 * the adapter's driver (vga.c), the keyboard (kbd.c) and the console's
 * tty (cons.c) share.
 *
 * A position on the screen is a cell's number, row * VT_COLS + column,
 * and a cell is a word, the character in the low byte and its attribute
 * in the high one, as the adapter has them.
 */
#ifndef _I286_VT_H_
#define _I286_VT_H_

#define	VT_ROWS		25
#define	VT_COLS		80
#define	VT_CELLS	(VT_ROWS * VT_COLS)

#define	VT_REPLYLEN	24	/* the answers waiting to be "typed" */

/* vt100.c */
extern	int	vt_appcursor;	/* DECCKM: the arrows send ESC O x */
extern	int	vt_newline;	/* LNM: the return key sends CR LF */

/* vga.c; vga_mono says the adapter is a monochrome one */
extern	int	vga_mono;

#endif
