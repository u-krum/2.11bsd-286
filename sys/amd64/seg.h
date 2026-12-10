/*
 * amd64 has no segments with limits and no window mappings: every
 * address is a flat 64-bit pointer under the identity map. This header
 * exists only so that shared headers naming <machine/seg.h> (the ia16
 * buffer-window machinery) still resolve; the amd64 machine layer does
 * not use it, and bufmapin/bunmap are no-ops there (see ahci.c).
 */
#ifndef _AMD64_SEG_H_
#define _AMD64_SEG_H_

/*
 * struct user (h/user.h) sizes itself with NCSEG/NUSEG and embeds
 * struct segd prototypes. amd64 has no descriptors: one code segment,
 * and segd is a dummy until Phase 4's vm64 redesigns the u area.
 * struct user is kernel-memory only (never on disk), so its amd64
 * layout may differ from ia16's.
 */
struct segd {
	unsigned long	_dummy[2];
};

#define	NCSEG	1
#define	NUSEG	(1 + NCSEG)
#define	USEG_CODE	0
#define	USEG_DATA	1
#define	USEG_CSEG(n)	((n) ? 1 + (n) : USEG_CODE)

/*
 * The buffer-window interface (ia16/seg.h), deleted as machinery and
 * kept as spelling: under the identity map a buffer's data is just
 * b_addr, mapout never held anything, and core copies are clicks of
 * pages. RO/RW are estabur()'s permission arguments until Phase 4's
 * vm64 gives estabur a page-table meaning.
 */
typedef	int	mapinfo;
extern	int	winheld;
extern	memaddr	bufclick;
#define	mapin(bp)	((caddr_t)((struct buf *)(bp))->b_phys)	/* 286: data is at b_phys (b_addr is NULL) */
#define	bufhome(bp) \
	(ctob((long)bufclick) + (long)MAXBSIZE * (long)((bp) - buf))
#define	mapout(bp)	(winheld = 0)
#define	savemap(map)
#define	restormap(map)
#define	segclicks(n)	btoc(n)
#define	RO	02
#define	RW	06
int	kcopyin();
int	kcopyout();

/*
 * DSEG_CLICKS (ia16/machparam.h: 1024 clicks of 64B = a process's data
 * segment) is referenced by kern_fork/kern_exec/kern_mman/vm_proc.
 * COMPILATION SHIM ONLY: Phase 4's vm64/ELF loader replaces every use
 * (per-process page tables have no fixed data segment); no code path
 * reached before the skeleton panic may rely on this value.
 */
#define	DSEG_CLICKS	1024

#endif
