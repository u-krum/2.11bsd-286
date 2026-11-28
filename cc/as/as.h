/*
 * as.h -- the 286 assembler: what the parts share.
 *
 * The assembler reads the nasm subset cc/c1 writes (docs/ABI.md section
 * 7) and what hand-written kernel assembly needs, and writes a BSD286
 * object (docs/OBJECT.md) or, with -f bin, a flat image.
 *
 * It is K&R C with the declarations at the head of each block, because
 * the point of the exercise is that the 286 can build it with its own
 * compiler one day (docs/ABI.md section 8).
 */
#define MAXSEC	8

/* section flags, as in the object file */
#define S_ALLOC	1
#define S_EXEC	2
#define S_WRITE	4
#define S_BSS	8
#define S_ICALL	16	/* has an indirect call: ld keeps it in segment 0 */

/* relocation types, as in the object file */
#define R_ABS16	1
#define R_REL8	2
#define R_REL16	3
#define R_SEG16	4
#define R_ABS8	5

struct sect {
	char	*name;
	int	flags;
	int	align;
	unsigned char *data;
	long	len;
	long	cap;
};

struct sym {
	struct sym *next;
	char	*name;
	int	sec;		/* -1 undefined, -2 common, -3 absolute */
	long	value;		/* offset, common size, or absolute value */
	int	global;
	int	common;
	int	align;
	int	everdef;	/* defined in some pass: its value is known */
	int	defpass;	/* the pass that last defined it */
	int idx;		/* symbol number in the object, -1 if none */
};

/* an expression is a constant and at most one symbol (OBJECT.md 3) */
struct expr {
	int ok;
	long val;
	struct sym *sym;
	int seg;		/* value is the segment of sym, not its offset */
};

struct reloc {
	struct reloc *next;
	long	off;		/* offset in the section */
	int	sec;
	int	type;
	struct sym *sym;
	long	addend;
};

extern struct sect sects[MAXSEC];
extern int nsec;
extern int cursec;
extern struct sym *syms;
extern struct reloc *relocs;
extern int pass;		/* 0.. layout passes, -1 the emitting pass */
extern int emitting;
extern long orgbase;
extern int binmode;
extern int errors;
extern char *filename;
extern int lineno;
extern char lastglobal[];
extern unsigned char *relaxed;	/* per source line: jump size decided */
extern long curline;
extern char *outname;

extern char *xmalloc();
extern char *savestr();
extern void error();
extern struct sect *getsect();
extern void setsect();
extern struct sym *lookup();
extern struct sym *define();
extern long here();
extern void outb();
extern void outw();
extern void outbuf();
extern void pad();
extern void addreloc();
extern struct expr evalexpr();
extern void evalsym();
extern int do_insn();

extern long sectbase[];
extern long nlines;
extern char **srclines;
extern int *srclineno;

/* ins.c */
extern int insn();
extern int regno();
extern int sregno();
extern int isregister();
