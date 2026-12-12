#ifndef _I286_MACHPARAM_H_
#define _I286_MACHPARAM_H_

#define LITTLE 1234
#define ENDIAN LITTLE

#define CHAR_BIT 8
#define CHAR_MAX 0x7f
#define CHAR_MIN 0x80
#define CLK_TCK 100
#define INT_MAX 0x7fff
#define INT_MIN 0x8000
#define LONG_MAX 2147483647L
#define LONG_MIN (-2147483647L-1L)
#define SCHAR_MAX 0x7f
#define SCHAR_MIN 0x80
#define SHRT_MAX 0x7fff
#define SHRT_MIN 0x8000
#define UCHAR_MAX 0xff
#define UINT_MAX ((unsigned int)0xffff)
#define ULONG_MAX 0xffffffffUL
#define USHRT_MAX ((unsigned short)0xffff)

#define NBPG 512
#define PGOFSET (NBPG - 1)
#define PGSHIFT 9

/*
 * The 2.11BSD file system block, as upstream: sys/fs.h derives the
 * superblock size and NINDIR from it, so it is the on-disk format. A
 * driver's b_blkno is still in 512-byte sectors (fsbtodb() doubles).
 */
#define DEV_BSIZE 1024
#define DEV_BSHIFT 10
#define DEV_BMASK 0x3ffL

#define CLSIZE 2
#define CLSIZELOG2 1

/*
 * A click is 64 bytes, as on the PDP-11, so a memaddr (an unsigned int of
 * clicks) reaches 4MB: the PDP-11's 22-bit reach, and the part of the 286's
 * 16MB that coremap manages. Memory allocation, process sizes and the swap
 * map are in clicks.
 */
#define ctob(x) ((x) << 6)
#define btoc(x) ((((unsigned)(x) + 63) >> 6))
#define ctod(x) (((x) + 7) >> 3)	/* clicks to 512-byte swap blocks */
#define ctok(x) (((x) >> 4) & 07777)

#define btodb(bytes) ((long)(bytes) >> DEV_BSHIFT)
#define dbtob(db) ((long)(db) << DEV_BSHIFT)

/*
 * The user area: the user structure, the shadow frames of the cross-segment
 * calls the process is inside, and its kernel stack. The running process's
 * is in the data segment (start286.asm's .uarea); each process's own copy
 * is USIZE clicks of core at p_addr, which swtch() copies it to and from.
 * The PDP-11's was the structure and a 1K stack, mapped in, not copied.
 * start286.asm has the layout and the same size.
 */
#define USIZE 80
/* Where a process's stack is, for ps and w: the top of its data's 64K. */
#define TXTRNDSIZ 8192L
#define stacktop(siz) (0x10000L)
#define stackbas(siz) (0x10000L-(siz))

/*
 * A 286 process's data and stack are one segment: the data at the bottom,
 * growing up, and the stack at the top, growing down, as in the PDP-11's
 * 64K data space; but a descriptor's segment is contiguous memory, so the
 * whole 64K is allocated (p_daddr) and p_saddr is where the stack's part
 * of it starts. SSIZE is the stack an exec starts with, SINCR how much it
 * grows by, both in clicks, as on the PDP-11.
 */
#define DSEG_CLICKS	1024		/* 64K: a process's data segment */
#define SSIZE		20		/* initial stack size (*64 bytes) */
#define SINCR		20		/* increment of stack (*64 bytes) */

/*
 * high int of a long
 * low int of a long
 * The low word is first on the 286; the PDP-11 stores the high word first.
 */
#define hiint(long) (((int *)&(long))[1])
#define loint(long) (((int *)&(long))[0])

/*
 * Core is given out in whole 4K units (subr_rmap.c), so that no two uses of
 * it share one.  A 286 does not care.  QEMU's processor, which the system
 * runs on, does: writing to a page that also holds code it has translated
 * goes the long way, and a program whose data fell beside another's text ran
 * forty times slower.  The 8086, short of core, gives the unit only to texts,
 * starting on one, and everything else by the click (subr_rmap.c).
 */
#define	CORECLICKS	64		/* the unit, 4K */
#define	coreround(n)	(((n) + CORECLICKS - 1) & ~(CORECLICKS - 1))

#endif