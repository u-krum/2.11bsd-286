#ifndef _AMD64_MACHPARAM_H_
#define _AMD64_MACHPARAM_H_

/* LP64 x86-64 (SysV): int 32, long/pointer 64. See docs/AMD64.md. */

#define LITTLE 1234
#define ENDIAN LITTLE

#define CHAR_BIT 8
#define CHAR_MAX 0x7f
#define CHAR_MIN 0x80
#define CLK_TCK 100
#define INT_MAX 0x7fffffff
#define INT_MIN (-0x7fffffff-1)
#define LONG_MAX 0x7fffffffffffffffL
#define LONG_MIN (-0x7fffffffffffffffL-1L)
#define SCHAR_MAX 0x7f
#define SCHAR_MIN 0x80
#define SHRT_MAX 0x7fff
#define SHRT_MIN 0x8000
#define UCHAR_MAX 0xff
#define UINT_MAX 0xffffffffU
#define ULONG_MAX 0xffffffffffffffffUL
#define USHRT_MAX ((unsigned short)0xffff)

/* A click is a 4K page: coremap (subr_rmap.c) allocates pages and
 * ctob/btoc convert page counts to bytes. daddr_t (1K filesystem
 * blocks, s32 on disk) is decoupled from clicks; see fs.h. */
#define NBPG 4096
#define PGOFSET (NBPG - 1)
#define PGSHIFT 12

/*
 * The 2.11BSD file system block, as upstream: sys/fs.h derives the
 * superblock size and NINDIR from it, so it is the on-disk format.
 * A driver's b_blkno is still in 512-byte sectors (fsbtodb doubles).
 */
#define DEV_BSIZE 1024
#define DEV_BSHIFT 10
#define DEV_BMASK 0x3ffL

#define CLSIZE 1
#define CLSIZELOG2 0

#define ctob(x) ((x) << 12)
#define btoc(x) ((((unsigned long)(x) + 4095) >> 12))
#define ctod(x) (((x) << 3))		/* clicks(pages) to 512-byte swap blocks */
#define ctok(x) (((x) << 2))		/* 4K page == 4 units of 1K */

#define btodb(bytes) ((long)(bytes) >> DEV_BSHIFT)
#define dbtob(db) ((long)(db) << DEV_BSHIFT)

/* hiint/loint are deleted on amd64 (no 16-bit word games); call sites
 * in conditional networking/swap code are excluded from the phase-1
 * build and later rewritten with shifts. */

/*
 * The user area: struct user plus the per-process kernel stack living
 * on USIZE pages allocated from coremap (the amd64 vm64.c layout).
 * USIZE is in clicks (pages) here, as everywhere on this port.
 */
#define USIZE 8			/* 8 pages: u area + kernel stack (Phase 2/4 tunes) */
/* User virtual layout (vm64.c): the kernel half is PML4[0] (identity
 * 0..4GB, supervisor leaves, shared by every process table); user
 * space starts at PML4[1] (512GB) -- anything under PML4[0] is denied
 * to ring 3 at level 1, supervisor bit or not. Text/data start at
 * UTEXT; the stack grows down from UADDRTOP. Userland links at UTEXT. */
#define UTEXT 0x8000000000UL
/* User stack top as the ELF loader (Phase 4) lays it out: just below
 * 2^47, page aligned. stacktop/stackbas keep the upstream names. */
#define UADDRTOP 0x00007ffffffff000UL
#define TXTRNDSIZ (((unsigned long)1) << 12)
#define stacktop(siz) (UADDRTOP)
#define stackbas(siz) (UADDRTOP - ((unsigned long)(siz) << PGSHIFT))

/*
 * User stack sizing in clicks (pages), as on the PDP-11.
 * SSIZE: stack an exec starts with. SINCR: growth increment.
 */
#define SSIZE		4	/* 4 pages = 16K initial stack */
#define SINCR		4

/* Core is given out in whole pages (subr_rmap.c granularity is the
 * click itself on amd64, so coreround is the identity. */
#define	CORECLICKS	1
#define	coreround(n)	(n)

#endif
