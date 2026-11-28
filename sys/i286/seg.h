#ifndef _I286_SEG_H_
#define _I286_SEG_H_

/*
 * 80286 segment descriptors.
 *
 * The PDP-11's seg.h held the KT-11 page registers and the mapseg5() family,
 * which repointed kernel segment 5 at data outside the 64K kernel address
 * space. The port has neither: its kernel data is one shared data segment
 * (docs/PORT.md 3.3), and what the PDP-11 mapped through segment 5 lives in
 * it. What a 286 process has in place of its page registers is a pair of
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
 * The buffers are in the data segment (init_main.c, binit()), so a buffer is
 * always addressable: mapin() is its address and mapout() does nothing. The
 * PDP-11 mapped the buffer in through kernel segment 5 and back out again.
 * The cast is upstream's: trsingle() (ufs_inode.c) passes a buf as caddr_t.
 */
#define	mapin(bp)	(((struct buf *)(bp))->b_un.b_addr)
#define	mapout(bp)

/*
 * An interrupt routine on the PDP-11 saved the kernel's mapping of segments
 * 5 and 6 and put the normal one back before touching kernel data. Nothing
 * remaps the 286 kernel's data, so there is nothing to save: pdp/seg.h's
 * interface stays, so that its callers do too, and does nothing.
 */
typedef	int	mapinfo;

/*
 * What the PDP-11 mapped in, the 286 copies, through a descriptor re-aimed
 * per copy (sys/i286/vm286.c): kernel data to and from core outside the
 * data segment, at a physical address.
 */
kcopyin();
kcopyout();
#define	savemap(map)
#define	restormap(map)

#endif
