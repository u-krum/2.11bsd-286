/*
 * b286.h - the 286 port's object and image files, as cc/as and cc/ld write
 * them (docs/OBJECT.md), for the programs that read them: nm, size, ranlib.
 * Their longs are the 286's, low word first, so the structures are read as
 * they are.
 */
#ifndef _B286_H_
#define	_B286_H_

#define	B286MAG		"B286"		/* an object's first four bytes */
#define	B286EXEMAG	"B286EXE"	/* an image's first eight, NUL last */
#define	B286SYMMAG	"B286SYM"	/* an image's symbol table trailer */

struct	b286hdr {			/* an object's header */
	char		magic[4];
	unsigned int	version, flags, nsec, nsym, nreloc;
	unsigned int	nstr;		/* the string table's bytes */
	long		symoff, reloff, stroff;
	long		secoff;		/* the sections' contents: their */
};					/* headers follow this one */

struct	b286sec {
	unsigned int	name, flags;
	long		size, off;
	unsigned int	align, resv;
};
#define	B286_ALLOC	1
#define	B286_EXEC	2
#define	B286_WRITE	4
#define	B286_BSS	8

struct	b286sym {
	unsigned int	name, value;
	int		sec;		/* 1 up, or one of these */
	char		type, bind;
	unsigned int	align, resv;
};
#define	B286_UNDEF	0
#define	B286_ABS	(-1)
#define	B286_COMMON	(-2)		/* value is its size */
#define	B286_SECTION	3		/* a symbol's type: a section's, */
#define	B286_FILE	4		/* or a file's name */
#define	B286_GLOBAL	1		/* bind */

struct	b286exe {			/* an image's header */
	char		magic[8];
	unsigned int	version, nseg, entryseg, entryoff;
};

struct	b286seg {
	unsigned int	number, flags;
	long		size, filesz, off, load;
};

struct	b286trl {			/* the last bytes of an image */
	char		magic[8];
	long		off, size;	/* of the symbol table */
};

#endif
