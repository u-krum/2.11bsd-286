/*
 * vga.c - the PC's text display: a VGA, or an adapter before it that is
 * its like to a program (EGA, CGA, or the monochrome MDA), in the 80 by 25
 * text mode the BIOS leaves it in. Nothing here sets a mode.
 *
 * The screen is 4000 bytes of the adapter's memory, at 0xb8000 for colour
 * and 0xb0000 for monochrome, reached through a descriptor of its own
 * (SEL_VGA). The BIOS data area says which it is, by the port its 6845,
 * or what stands for one, answers at. A position is a cell's number
 * (vt.h). What the screen shows is not kept anywhere else.
 */

#include "param.h"
#include "machine.h"
#include "vt.h"

#define	BDA_CRTC	0x463L		/* the BIOS's copy of the port */
#define	BDA_CHARHEIGHT	0x485L		/* a cell's scan lines: EGA and on */
#define	CRTC_COLOR	0x3d4
#define	CRTC_MONO	0x3b4

#define	CR_CURSTART	0x0a
#define	CR_CUREND	0x0b
#define	CR_STARTHI	0x0c
#define	CR_STARTLO	0x0d
#define	CR_CURHI	0x0e
#define	CR_CURLO	0x0f

#define	CUR_OFF		0x20		/* in CR_CURSTART */

int	vga_mono;
static	int crtc = CRTC_COLOR;
static	int curstart;			/* the cursor's first scan line */
#ifdef I8086
static	u16 vga_seg;
#endif

static
crtcout(reg, val)
	int reg, val;
{
	outb(crtc, reg);
	outb(crtc + 1, val);
}

vga_init()
{
	int port, height;

	kcopyin(BDA_CRTC, (caddr_t)&port, sizeof(port));
	if (port == CRTC_MONO) {
		vga_mono = 1;
		crtc = CRTC_MONO;
	}
#ifdef I8086
	vga_seg = vga_mono ? 0xb000 : 0xb800;
#else
	setdesc(SEL_VGA, vga_mono ? 0xb0000L : 0xb8000L,
	    VT_CELLS * 2 - 1, ACC_KDATA);
#endif
	/* the first page, from its start */
	crtcout(CR_STARTHI, 0);
	crtcout(CR_STARTLO, 0);
	/*
	 * An underline for a cursor: the last two scan lines of the cell,
	 * which is 16 lines high on a VGA.  Where the BIOS does not say,
	 * before the EGA, it is 14 on an MDA and 8 on a CGA.
	 */
	kcopyin(BDA_CHARHEIGHT, (caddr_t)&height, sizeof(height));
	if (height < 8 || height > 32)
		height = vga_mono ? 14 : 8;
	curstart = height - 2;
	crtcout(CR_CURSTART, curstart);
	crtcout(CR_CUREND, curstart + 1);
}

/* n cells from buf to the screen at pos. */
vga_write(pos, buf, n)
	int pos;
	u_short *buf;
	int n;
{
	if (n > 0)
#ifdef I8086
		xcopy(kdsel(), (u16)buf, vga_seg, pos * 2, n * 2);
#else
		xcopy(kdsel(), (u16)buf, SEL_VGA, pos * 2, n * 2);
#endif
}

/* n cells of the screen at pos to buf. */
vga_read(pos, buf, n)
	int pos;
	u_short *buf;
	int n;
{
	if (n > 0)
#ifdef I8086
		xcopy(vga_seg, pos * 2, kdsel(), (u16)buf, n * 2);
#else
		xcopy(SEL_VGA, pos * 2, kdsel(), (u16)buf, n * 2);
#endif
}

/*
 * n cells of the screen from one place to another, the lower first: so
 * they may overlap only if to is below from.
 */
vga_move(from, to, n)
	int from, to, n;
{
	if (n > 0)
#ifdef I8086
		xcopy(vga_seg, from * 2, vga_seg, to * 2, n * 2);
#else
		xcopy(SEL_VGA, from * 2, SEL_VGA, to * 2, n * 2);
#endif
}

vga_fill(pos, cell, n)
	int pos, cell, n;
{
	if (n > 0)
#ifdef I8086
		xfill(vga_seg, pos * 2, cell, n);
#else
		xfill(SEL_VGA, pos * 2, cell, n);
#endif
}

/* The hardware cursor at pos, shown or not. */
vga_cursor(pos, on)
	int pos, on;
{
	crtcout(CR_CURSTART, on ? curstart : CUR_OFF);
	crtcout(CR_CURHI, (pos >> 8) & 0xff);
	crtcout(CR_CURLO, pos & 0xff);
}
