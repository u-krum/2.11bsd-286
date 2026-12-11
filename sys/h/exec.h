/*
 * Copyright (c) 1986 Regents of the University of California.
 * All rights reserved.  The Berkeley software License Agreement
 * specifies the terms and conditions for redistribution.
 *
 *	@(#)exec.h	1.2 (2.11BSD GTE) 10/31/93
 */

#ifndef _EXEC_
#define _EXEC_
/*
 * Header prepended to each a.out file.
 */
struct	exec {
	int	a_magic;	/* magic number */
unsigned int	a_text;		/* size of text segment */
unsigned int	a_data;		/* size of initialized data */
unsigned int	a_bss;		/* size of uninitialized data */
unsigned int	a_syms;		/* size of symbol table */
unsigned int	a_entry; 	/* entry point */
unsigned int	a_unused;	/* 286: fltstate's address, or 0 */
unsigned int	a_flag; 	/* relocation info stripped */
};

#define	A_MAGIC1	0407	/* normal */
#define	A_MAGIC2	0410	/* read-only text */
#define	A_MAGIC3	0411	/* separated I&D */
#if defined(__amd64__)
/* a.out.h's non-i286 N_BADMAG names these; amd64 binaries are ELF
 * and never match, but the macros must resolve (diffdir.c). */
#define	A_MAGIC4	0414	/* pure text (system) */
#define	A_MAGIC5	0415	/* overlays */
#endif
/*
 * 286: no overlays are switched.  0431, the PDP-11's overlaid separate
 * I&D, is a program of several code segments, all in core at once
 * (docs/MEDIUM.md): the "overlays" are segments 1 up.  A process always
 * has separate code and data.  0405 and 0430 are not part of the port.
 */
#define	A_MAGIC6	0431	/* separated I&D, several code segments */

#define	NOVL	15		/* sizes in the header */
struct	ovlhdr {
	int	max_ovl;	/* the largest of them */
unsigned int	ov_siz[NOVL];	/* code segment i+1's size, or 0 */
};

/* the header of a 0431 file */
struct	xexec {
	struct	exec	e;
	struct	ovlhdr	o;
};

#endif
