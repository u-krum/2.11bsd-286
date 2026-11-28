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

/*
 * 286: no overlays. The PDP-11's overlay header (struct ovlhdr), the
 * extended header that carried it (struct xexec) and the overlay magic
 * numbers 0405, 0430 and 0431 are not part of the port. A 286 process always
 * has separate code and data segments, the shape of A_MAGIC3.
 */
#define	A_MAGIC1	0407	/* normal */
#define	A_MAGIC2	0410	/* read-only text */
#define	A_MAGIC3	0411	/* separated I&D */

#endif
