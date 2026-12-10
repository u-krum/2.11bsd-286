#ifndef _I286_SEG_H_
#define _I286_SEG_H_

/*
 * amd64: this header is reached through sys/machine -> ia16 by shared
 * sources' "../machine/seg.h" even in amd64 builds; the 286 descriptor
 * machinery must not leak in there (amd64/seg.h is the amd64 header,
 * via <machine/seg.h>). The guard below is a no-op for the i286 build.
 */
#if !defined(__amd64__)
/*
 * 80286 segment descriptors.
 *
 * The PDP-11's seg.h held the KT-11 page registers and the mapseg5() family,
 * which repointed kernel segment 5 at data outside the 64K kernel address
 * space. The port has neither: its kernel data is one shared data segment
 * (docs/PORT.md 3.3), and what the PDP-11 mapped through segment 5 lives in
 * it, but for the buffers' data, copied through a window (below). What a 286 process has in place of its page registers is a pair of
 * descriptors, one for its code and one for its data and stack, and one
 * more for each further code segment of a program that has them
 * (docs/MEDIUM.md); the user structure holds them as prototypes, and the context switch copies them
 * into the descriptor table, as the PDP-11 loaded its prototypes into the
 * page registers.
 */
struct segd {
	u_short	sd_limit;	/* limit: the segment's size in bytes, less 1 */
	u_short	sd_lobase;	/* linear base, bits 0-15 */
	u_char	sd_hibase;	/* linear base, bits 16-23 */
	u_char	sd_access;	/* present, DPL, type */
	u_short	sd_resv;	/* reserved for the 386; zero */
};

/* access bytes for user (DPL 3) segments */
#define	SD_UCODE	0xfa	/* present, DPL 3, code, readable */
#define	SD_UDATA	0xf2	/* present, DPL 3, data, writable */

/* the access estabur() gives a segment, as on the PDP-11 */
#define	RO	02		/* read only */
#define	RW	06		/* read and write */

#define	NCSEG	4		/* code segments a process may have */
#define	NUSEG	(1 + NCSEG)	/* descriptors per process */
#define	USEG_CODE	0	/* index of code segment 0's descriptor */
#define	USEG_DATA	1	/* index of the data and stack descriptor */
#define	USEG_CSEG(n)	((n) ? 1 + (n) : USEG_CODE)	/* code segment n's */

/* the clicks that n bytes of a segment take, n up to 65535 */
#define	segclicks(n)	(((u_int)(n) >> 6) + (((u_int)(n) & 63) != 0))

/*
 * The buffers' data is outside the data segment, MAXBSIZE bytes each from
 * click bufclick (startup(), machdep.c), and a buffer's b_phys is where.
 * As on the PDP-11, which mapped one buffer at a time through kernel
 * segment 5, a buffer's data is reached only between mapin() and
 * mapout(): mapin() copies it into the one window in the data segment,
 * and returns that. The copy stays there after mapout(), and goes home
 * when the window is wanted for another buffer or the buffer's I/O starts
 * (bunmap()).
 *
 * So, as the PDP-11's code already had it, one buffer is mapped at a time,
 * and nothing sleeps with one mapped; both are checked (winheld).
 * The cast is upstream's: trsingle() (ufs_inode.c) passes a buf as caddr_t.
 */
extern	memaddr	bufclick;
extern	int	winheld;
caddr_t	bufmapin();
#define	mapin(bp)	bufmapin((struct buf *)(bp))
#define	mapout(bp)	(winheld = 0)
#define	bufhome(bp) \
	(ctob((long)bufclick) + (long)MAXBSIZE * (long)((bp) - buf))

/*
 * An interrupt routine on the PDP-11 saved the kernel's mapping of segments
 * 5 and 6 and put the normal one back before touching kernel data. Nothing
 * remaps the 286 kernel's data, so there is nothing to save: pdp/seg.h's
 * interface stays, so that its callers do too, and does nothing.
 */
typedef	int	mapinfo;

/*
 * What the PDP-11 mapped in, the 286 copies, through a descriptor re-aimed
 * per copy (sys/ia16/vm286.c): kernel data to and from core outside the
 * data segment, at a physical address.
 */
kcopyin();
kcopyout();
#define	savemap(map)
#define	restormap(map)
#endif /* !__amd64__ */

#endif
