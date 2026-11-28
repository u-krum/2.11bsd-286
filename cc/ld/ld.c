/*
 * ld.c -- the 286 linker.
 *
 * Reads BSD286 objects (docs/OBJECT.md), places each module's code in
 * the code segment the recipe gives it, puts all data and bss in the one
 * data segment, applies relocations, and writes a flat pair of files or
 * an image with a segment table.
 *
 * The kernel's middle model is why a module and not a section chooses
 * the code segment: c1 emits one .text per object and knows nothing of
 * segments. Direct calls that cross one are redirected to generated
 * thunk/far-entry pairs (docs/OBJECT.md section 5).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXOBJ	512
#define MAXSEG	16
#define MAXSEC	8
#define MAXXCALL 512
/* levels of the shadow stack: the kernel's own, and a program's */
#define XCALL_KERNEL 40
#define XCALL_USER 256
#define FARENTRY 6	/* bytes in a far entry (buildstubs) */
#define FARCOMMON 110	/* and in the routine a segment's entries share */
#define THUNK	11	/* and in a thunk */

#define S_ALLOC	1
#define S_EXEC	2
#define S_WRITE	4
#define S_BSS	8
#define S_ICALL	16

#define R_ABS16	1
#define R_REL8	2
#define R_REL16	3
#define R_SEG16	4
#define R_ABS8	5

struct sec {
	int	flags;
	unsigned size;
	unsigned char *data;
	int	align;
};

struct osym {
	char	*name;
	int	sec;		/* 1..nsec, 0 undef, -1 abs, -2 common */
	unsigned val;
	int	bind;
	int	align;
};

struct rel {
	unsigned off;
	int	sym;
	long	addend;
	int	type;
	int	sec;
};

struct obj {
	char	*name;
	int	nsec;
	struct sec sec[MAXSEC];
	int	nsym;
	struct osym *sym;
	int	nrel;
	struct rel *rel;
	int	seg;		/* the code segment it is placed in */
};

struct gsym {
	struct gsym *next;
	char	*name;
	struct obj *obj;	/* the defining object, NULL for a placed common */
	int	sec;
	unsigned val;
	int	common;
	int	align;
	int	resolved;	/* a common, placed */
	unsigned addr;
	int	seg;
	int	generated;	/* linker-defined symbol in a segment */
};

struct dseg {
	int	type;		/* 0 code, 1 data */
	int	flags;
	unsigned char *data;
	unsigned len, cap;	/* the memory size, bss included */
	unsigned filelen;	/* what is in the file, bss excluded */
	unsigned align;
	unsigned load;
};

struct xfunc {
	struct gsym *target;
	char	*name;
	int	seg;
	unsigned entry;
	unsigned ptr;
};

struct xthunk {
	struct xfunc *target;
	int	seg;
	unsigned addr;
};

static struct obj objs[MAXOBJ];
static int nobj;
static struct gsym *gsyms;
static struct dseg segs[MAXSEG];
static int nseg;
static int dataseg;
static int errors;
static int verbose;
static char *outname = "a.out";
static char *mapname;
static char *recipe;
static char *entryname = "_start";
static char *reloclog;
static char *format = "image";
static long loadbase;
static long selectorbase = -1;
static struct xfunc xfuncs[MAXXCALL];
static int nxfunc;
static struct xthunk xthunks[MAXXCALL];
static int nxthunk;
static unsigned stubbytes[MAXSEG];
static long localcret[MAXSEG];

static unsigned place[MAXOBJ][MAXSEC];
static int segof[MAXOBJ][MAXSEC];

static void error(s)
char *s;
{
	fprintf(stderr, "ld: %s\n", s);
	errors++;
}

static void err2(a, b)
char *a, *b;
{
	fprintf(stderr, "ld: %s%s\n", a, b);
	errors++;
}

static char *xmalloc(n)
unsigned n;
{
	char *p;

	p = malloc(n);
	if (p == NULL) {
		fprintf(stderr, "ld: out of memory\n");
		exit(1);
	}
	return (p);
}

static char *savestr(s)
char *s;
{
	char *p;

	p = xmalloc(strlen(s) + 1);
	strcpy(p, s);
	return (p);
}

static int get16(p)
unsigned char *p;
{
	return (p[0] | (p[1] << 8));
}

static long get32(p)
unsigned char *p;
{
	return ((long)(unsigned char)p[0] | ((long)(unsigned char)p[1] << 8) |
		((long)(unsigned char)p[2] << 16) |
		((long)(unsigned char)p[3] << 24));
}

/* ------------------------------------------------------------ the objects */

static char *strtab;
static long strl;

static char *str(off)
long off;
{
	if (off < 0 || off >= strl)
		return ("");
	return (strtab + off);
}

/*
 * Parse the object in buf (size bytes) into o. 0 if it is not one.
 */
static int parseobj(o, name, buf, size)
struct obj *o;
char *name;
unsigned char *buf;
long size;
{
	long symoff, reloff, stroff;
	int nsec, nsym, nrel, i;

	if (size < 32 || memcmp(buf, "B286", 4) != 0) {
		err2("not a BSD286 object: ", name);
		return (0);
	}
	o->name = savestr(name);
	o->seg = 0;
	nsec = get16(buf + 8);
	nsym = get16(buf + 10);
	nrel = get16(buf + 12);
	strl = get16(buf + 14);
	symoff = get32(buf + 16);
	reloff = get32(buf + 20);
	stroff = get32(buf + 24);
	strtab = (char *)buf + stroff;
	if (nsec > MAXSEC)
		nsec = MAXSEC;
	o->nsec = nsec;
	for (i = 0; i < nsec; i++) {
		unsigned char *sh;

		sh = buf + 32 + 16 * i;
		o->sec[i].flags = get16(sh + 2);
		o->sec[i].size = get32(sh + 4);
		o->sec[i].align = get16(sh + 12);
		if (o->sec[i].align < 1)
			o->sec[i].align = 1;
		if (o->sec[i].flags & S_BSS) {
			o->sec[i].data = NULL;
			continue;
		}
		o->sec[i].data = (unsigned char *)xmalloc(o->sec[i].size + 1);
		memcpy(o->sec[i].data, buf + get32(sh + 8), o->sec[i].size);
	}
	o->nsym = nsym;
	o->sym = (struct osym *)xmalloc(sizeof(struct osym) * (nsym + 1));
	for (i = 0; i < nsym; i++) {
		unsigned char *p;

		p = buf + symoff + 12 * i;
		o->sym[i].name = savestr(str(get16(p)));
		o->sym[i].val = get16(p + 2);
		o->sym[i].sec = (short)get16(p + 4);
		o->sym[i].bind = p[7];
		o->sym[i].align = get16(p + 8);
		if (o->sym[i].align < 1)
			o->sym[i].align = 1;
	}
	o->nrel = nrel;
	o->rel = (struct rel *)xmalloc(sizeof(struct rel) * (nrel + 1));
	for (i = 0; i < nrel; i++) {
		unsigned char *p;

		p = buf + reloff + 12 * i;
		o->rel[i].off = get16(p);
		o->rel[i].sym = get16(p + 2);
		o->rel[i].addend = get32(p + 4);
		o->rel[i].type = p[8];
		o->rel[i].sec = p[9];
	}
	return (1);
}

/*
 * Archives: the common "!<arch>" format, as the host's ar and 2.11BSD's
 * write it, with BSD's "#1/len" long names and GNU's "name/". A member
 * is linked if it defines a global some linked object refers to and
 * nothing defines yet (a common counts, as it did for upstream's ld), and so on until no more are wanted (loadarchives),
 * so the archives may come in any order on the command line.
 */
#define MAXAMEM	1024
#define ARMAG	"!<arch>\n"
#define SARMAG	8
#define ARHDR	60

static struct obj amems[MAXAMEM];
static int namem;
static char aused[MAXAMEM];

static void readarchive(name, buf, size)
char *name;
unsigned char *buf;
long size;
{
	long off, msize;
	unsigned char *h, *m;
	char mname[256], full[512];
	int i, nl;

	off = SARMAG;
	while (off + ARHDR <= size) {
		h = buf + off;
		if (h[58] != '`' || h[59] != '\n') {
			err2("bad archive member header in ", name);
			return;
		}
		msize = strtol((char *)h + 48, NULL, 10);
		m = h + ARHDR;
		if (memcmp(h, "#1/", 3) == 0) {
			nl = (int)strtol((char *)h + 3, NULL, 10);
			if (nl > 255)
				nl = 255;
			memcpy(mname, m, nl);
			mname[nl] = 0;
			m += nl;
			msize -= nl;
		} else {
			memcpy(mname, h, 16);
			mname[16] = 0;
			for (i = 15; i >= 0 && (mname[i] == ' ' ||
			    mname[i] == '/'); i--)
				mname[i] = 0;
		}
		if (off + ARHDR + strtol((char *)h + 48, NULL, 10) > size) {
			err2("truncated archive ", name);
			return;
		}
		if (mname[0] && strncmp(mname, "__.SYMDEF", 9) != 0) {
			if (namem == MAXAMEM) {
				error("too many archive members");
				return;
			}
			sprintf(full, "%s(%s)", name, mname);
			if (parseobj(&amems[namem], full, m, msize))
				namem++;
		}
		off += ARHDR + strtol((char *)h + 48, NULL, 10);
		if (off & 1)
			off++;
	}
}

static int definedg(name)
char *name;
{
	int i, k;

	for (i = 0; i < nobj; i++)
		for (k = 0; k < objs[i].nsym; k++)
			if (objs[i].sym[k].bind && objs[i].sym[k].sec != 0 &&
			    strcmp(objs[i].sym[k].name, name) == 0)
				return (1);
	return (0);
}

static int wanted(name)
char *name;
{
	int i, k;

	for (i = 0; i < nobj; i++)
		for (k = 0; k < objs[i].nsym; k++)
			if (objs[i].sym[k].sec == 0 &&
			    strcmp(objs[i].sym[k].name, name) == 0)
				return (!definedg(name));
	return (0);
}

static void loadarchives()
{
	int i, k, more;
	struct obj *a;

	do {
		more = 0;
		for (i = 0; i < namem; i++) {
			if (aused[i])
				continue;
			a = &amems[i];
			for (k = 0; k < a->nsym; k++)
				if (a->sym[k].bind && (a->sym[k].sec > 0 ||
				    a->sym[k].sec == -2) &&
				    wanted(a->sym[k].name))
					break;
			if (k == a->nsym)
				continue;
			if (nobj == MAXOBJ) {
				error("too many objects");
				return;
			}
			objs[nobj++] = *a;
			aused[i] = 1;
			more = 1;
		}
	} while (more);
}

static void readobj(name)
char *name;
{
	FILE *f;
	long size;
	unsigned char *buf;

	f = fopen(name, "rb");
	if (f == NULL) {
		err2("cannot open ", name);
		return;
	}
	fseek(f, 0, 2);
	size = ftell(f);
	fseek(f, 0, 0);
	buf = (unsigned char *)xmalloc(size + 1);
	if (fread(buf, 1, size, f) != (unsigned)size) {
		err2("cannot read ", name);
		fclose(f);
		return;
	}
	fclose(f);
	if (size >= SARMAG && memcmp(buf, ARMAG, SARMAG) == 0) {
		readarchive(name, buf, size);
		free((char *)buf);
		return;
	}
	if (nobj == MAXOBJ) {
		error("too many objects");
		return;
	}
	if (parseobj(&objs[nobj], name, buf, size))
		nobj++;
	free((char *)buf);
}

/* --------------------------------------------------------------- segments */

static unsigned segappend(s, p, n, align, flags)
struct dseg *s;
unsigned char *p;
unsigned n;
int align;
int flags;
{
	unsigned pad;

	if (align < 1)
		align = 1;
	pad = (unsigned)((align - (s->len % align)) % align);
	while (s->len + pad + n > s->cap) {
		s->cap = s->cap ? s->cap * 2 : 4096;
		s->data = (unsigned char *)realloc((char *)s->data, s->cap);
		if (s->data == NULL) {
			fprintf(stderr, "ld: out of memory\n");
			exit(1);
		}
	}
	if (pad) {
		if (flags & S_EXEC) {
			/* the no-op fill GNU ld uses in code, so images match */
			unsigned k;

			for (k = 0; k < pad; k++)
				s->data[s->len + k] = (k & 1) ? 0x90 : 0x66;
			if (pad & 1)
				s->data[s->len + pad - 1] = 0x90;
		} else
			memset(s->data + s->len, 0, pad);
	}
	s->len += pad;
	if (n) {
		if (p)
			memcpy(s->data + s->len, p, n);
		else
			memset(s->data + s->len, 0, n);
	}
	s->len += n;
	if (align > (int)s->align)
		s->align = align;
	s->flags |= flags;
	return (s->len - n);
}

static int newseg(type, flags)
int type, flags;
{
	struct dseg *s;

	if (nseg == MAXSEG) {
		error("too many segments");
		return (0);
	}
	s = &segs[nseg];
	s->type = type;
	s->flags = flags;
	s->data = NULL;
	s->len = s->cap = 0;
	s->filelen = 0;
	s->align = 1;
	s->load = 0;
	return (nseg++);
}

/* ---------------------------------------------------------- the recipe */

static int modsegof(name)
char *name;
{
	char line[512], path[400];
	int n, i;
	FILE *f;

	if (recipe == NULL)
		return (0);
	f = fopen(recipe, "r");
	if (f == NULL) {
		err2("cannot open recipe ", recipe);
		return (0);
	}
	n = 0;
	while (fgets(line, sizeof(line), f)) {
		unsigned seg;

		if (line[0] == '#' || line[0] == '\n')
			continue;
		if (sscanf(line, "module %399s %u", path, &seg) == 2) {
			i = strlen(path);
			if (strlen(name) >= (unsigned)i &&
			    strcmp(name + strlen(name) - i, path) == 0)
				n = (int)seg;
		}
	}
	fclose(f);
	return (n);
}

/* --------------------------------------------------------------- symbols */

static struct gsym *findg(name)
char *name;
{
	struct gsym *g;

	for (g = gsyms; g; g = g->next)
		if (strcmp(g->name, name) == 0)
			return (g);
	return (NULL);
}

static void defglobal(name, o, sec, val)
char *name;
struct obj *o;
int sec;
unsigned val;
{
	struct gsym *g;

	g = findg(name);
	if (g == NULL) {
		g = (struct gsym *)xmalloc(sizeof(*g));
		g->next = gsyms;
		g->name = savestr(name);
		g->obj = o;
		g->sec = sec;
		g->val = val;
		g->common = 0;
		g->align = 1;
		g->resolved = 0;
		g->generated = 0;
		gsyms = g;
		return;
	}
	if (g->common) {		/* a definition beats a common */
		g->obj = o;
		g->sec = sec;
		g->val = val;
		g->common = 0;
		return;
	}
	if (g->obj == o && g->sec == sec && g->val == val)
		return;
	fprintf(stderr, "ld: %s defined twice\n", name);
	errors++;
}

static void defcommon(name, o, size, align)
char *name;
struct obj *o;
int size, align;
{
	struct gsym *g;

	g = findg(name);
	if (g == NULL) {
		g = (struct gsym *)xmalloc(sizeof(*g));
		g->next = gsyms;
		g->name = savestr(name);
		g->obj = o;
		g->sec = -2;
		g->val = size;
		g->common = 1;
		g->align = align;
		g->resolved = 0;
		g->generated = 0;
		gsyms = g;
		return;
	}
	if (g->common && (unsigned)size > g->val) {
		g->val = size;
		if (align > g->align)
			g->align = align;
	}
}

/*
 * A symbol's address in its segment, its segment, and whether it was
 * found at all.
 */
static long symaddr(o, i, segp, okp)
struct obj *o;
int i;
int *segp, *okp;
{
	struct osym *s;
	struct gsym *g;

	*okp = 0;
	*segp = 0;
	s = &o->sym[i];
	if (s->sec == -1) {			/* absolute */
		*okp = 1;
		return (s->val);
	}
	if (s->sec == 0) {			/* undefined: elsewhere */
		if (!s->bind)
			return (0);
		g = findg(s->name);
		if (g == NULL)
			return (0);
		if (g->common) {
			if (!g->resolved)
				return (0);
			*okp = 1;
			*segp = dataseg;
			return (g->addr);
		}
		if (g->generated) {
			*okp = 1;
			*segp = g->seg;
			return (g->addr);
		}
		if (g->obj == NULL || g->sec <= 0)
			return (0);
		*okp = 1;
		*segp = segof[g->obj - objs][g->sec - 1];
		return (place[g->obj - objs][g->sec - 1] + g->val);
	}
	if (s->sec > 0) {			/* defined here */
		if (s->bind) {
			g = findg(s->name);
			if (g && !g->common && g->obj && g->obj != o) {
				*okp = 1;
				*segp = segof[g->obj - objs][g->sec - 1];
				return (place[g->obj - objs][g->sec - 1] +
					g->val);
			}
		}
		*okp = 1;
		*segp = segof[o - objs][s->sec - 1];
		return (place[o - objs][s->sec - 1] + s->val);
	}
	if (s->sec == -2) {			/* common */
		g = findg(s->name);
		if (g && !g->common && g->obj != NULL) {
			*okp = 1;
			*segp = segof[g->obj - objs][g->sec - 1];
			return (place[g->obj - objs][g->sec - 1] + g->val);
		}
		if (g && g->common && g->resolved) {
			*okp = 1;
			*segp = dataseg;
			return (g->addr);
		}
	}
	return (0);
}

static void defgenerated(name, seg, addr)
char *name;
int seg;
unsigned addr;
{
	struct gsym *g;

	g = findg(name);
	if (g != NULL) {
		err2("linker symbol already defined: ", name);
		return;
	}
	g = (struct gsym *)xmalloc(sizeof(*g));
	g->next = gsyms;
	g->name = savestr(name);
	g->obj = NULL;
	g->sec = 0;
	g->val = 0;
	g->common = 0;
	g->align = 1;
	g->resolved = 1;
	g->addr = addr;
	g->seg = seg;
	g->generated = 1;
	gsyms = g;
}

static void put16(p, v)
unsigned char *p;
long v;
{
	p[0] = v & 0xff;
	p[1] = (v >> 8) & 0xff;
}

/*
 * A program's selectors, with RPL 3, as the kernel's table has them
 * (sys/i286/machine.h): code segment 0 and the data where they always
 * were, and the further code segments after the kernel's own descriptors.
 */
#define	USEL_CODE	0x0b
#define	USEL_DATA	0x13
#define	USEL_CODE1	0x7b	/* segment n >= 1 is 8 * (n - 1) on */
#define	USER_CSEGS	4	/* code segments a program may have */

/* what stands for segment seg in a selector field */
static long segvalue(seg)
int seg;
{
	if (selectorbase >= 0)
		return (selectorbase + 8 * seg);
	if (strcmp(format, "aout") == 0) {
		if (segs[seg].type == 1)
			return (USEL_DATA);
		return (seg == 0 ? USEL_CODE : USEL_CODE1 + 8 * (seg - 1));
	}
	return (seg);
}

static unsigned globaladdr(g)
struct gsym *g;
{
	return (place[g->obj - objs][g->sec - 1] + g->val);
}

static struct xfunc *xfuncfor(g)
struct gsym *g;
{
	int i;

	for (i = 0; i < nxfunc; i++)
		if (xfuncs[i].target == g)
			return (&xfuncs[i]);
	return (NULL);
}

static struct xthunk *xthunkfor(seg, x)
int seg;
struct xfunc *x;
{
	int i;

	for (i = 0; i < nxthunk; i++)
		if (xthunks[i].seg == seg && xthunks[i].target == x)
			return (&xthunks[i]);
	return (NULL);
}

/*
 * The caller's ordinary near call enters thunk with:
 *   [sp] caller return, [sp+2] arg1 ...
 * The thunk leaves the caller's near return on the stack and makes a far
 * return to a local continuation.  A far entry lifts the far IP, far CS
 * and near return into a shadow frame in DS, calls the real function with
 * an ordinary near frame, then restores the three words for retf.  The
 * continuation pops the near return.
 */
static void addxcall(g, from)
struct gsym *g;
int from;
{
	struct xfunc *x;
	struct xthunk *t;

	x = xfuncfor(g);
	if (x == NULL) {
		if (nxfunc == MAXXCALL) {
			error("too many cross-segment callees");
			return;
		}
		x = &xfuncs[nxfunc++];
		x->target = g;
		x->name = g->name;
		x->seg = segof[g->obj - objs][g->sec - 1];
	}
	if (xthunkfor(from, x))
		return;
	if (nxthunk == MAXXCALL) {
		error("too many cross-segment call thunks");
		return;
	}
	t = &xthunks[nxthunk++];
	t->target = x;
	t->seg = from;
}

/* whether any object refers to name */
static int referenced(name)
char *name;
{
	int i, k;

	for (i = 0; i < nobj; i++)
		for (k = 0; k < objs[i].nsym; k++)
			if (objs[i].sym[k].sec == 0 &&
			    !strcmp(objs[i].sym[k].name, name))
				return (1);
	return (0);
}

static void buildstubs()
{
	/*
	 * A callee's far entry pushes the callee's address and jumps to this,
	 * which its segment has once.  It keeps every register but the
	 * flags: the runtime helpers (lmul and the rest) promise c1 that,
	 * and a call from another segment must not break it.  It moves the
	 * far return, the caller's near return and bx into a shadow frame of
	 * 8 bytes (the continuation's IP and CS, the near return, bx), and
	 * jumps to the callee so that it returns to cont with its arguments
	 * where a near callee has them.  A level is claimed before it is
	 * filled and released after it is emptied, so a signal handler that
	 * interrupts may cross too.
	 */
	static unsigned char farcommon[] = {
		0x53,				/* push bx */
		0x55,				/* push bp */
		0x89, 0xe5,			/* mov bp,sp */
		0x8b, 0x1e, 0x00, 0x00,		/* mov bx,[depth] */
		0x81, 0xfb, 0x00, 0x00,		/* cmp bx,levels */
		0x73, 0x5d,			/* jae overflow */
		0xff, 0x06, 0x00, 0x00,		/* inc word [depth]: claim */
		0xc1, 0xe3, 0x03,		/* shl bx,3 */
		0xff, 0x76, 0x06,		/* push [bp+6]: far IP */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames+bx] */
		0xff, 0x76, 0x08,		/* push [bp+8]: far CS */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames+2+bx] */
		0xff, 0x76, 0x0a,		/* push [bp+10]: near ret */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames+4+bx] */
		0xff, 0x76, 0x02,		/* push [bp+2]: bx */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames+6+bx] */
		0xc7, 0x46, 0x0a, 0x00, 0x00,	/* mov [bp+10],cont */
		0xff, 0x76, 0x04,		/* push [bp+4]: the callee */
		0x8f, 0x46, 0x08,		/* pop [bp+8] */
		0x8b, 0x5e, 0x02,		/* mov bx,[bp+2] */
		0xff, 0x76, 0x00,		/* push [bp]: the old bp */
		0x8f, 0x46, 0x06,		/* pop [bp+6] */
		0x8d, 0x66, 0x06,		/* lea sp,[bp+6] */
		0x5d,				/* pop bp */
		0xc3,				/* ret: to the callee */
		/* cont: */
		0x53,				/* push bx */
		0x8b, 0x1e, 0x00, 0x00,		/* mov bx,[depth] */
		0xc1, 0xe3, 0x03,		/* shl bx,3: ours is bx-8 */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames-2+bx]: bx */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-4+bx] */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-6+bx] */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-8+bx] */
		0x8b, 0x9f, 0x00, 0x00,		/* mov bx,[frames-2+bx] */
		0xff, 0x0e, 0x00, 0x00,		/* dec word [depth] */
		0xcb,				/* retf */
		0xcc, 0xeb, 0xfe		/* overflow: int 3; hang */
	};
	char farcommon_size_check[sizeof(farcommon) == FARCOMMON ? 1 : -1];
	static int depthat[] = { 6, 16, 77, 104 };
	static int frameat[][2] = {
		{ 26, 0 }, { 33, 2 }, { 40, 4 }, { 47, 6 }, { 84, -2 },
		{ 88, -4 }, { 92, -6 }, { 96, -8 }, { 100, -2 }
	};
	static unsigned char farentry[] = {
		0x68, 0x00, 0x00,		/* push callee */
		0xe9, 0x00, 0x00		/* jmp common */
	};
	char farentry_size_check[sizeof(farentry) == FARENTRY ? 1 : -1];
	long common[MAXSEG];
	int levels;
	static unsigned char ptr[4];
	static unsigned char thunk[] = {
		0x68, 0x00, 0x00,		/* push return selector */
		0x68, 0x00, 0x00,		/* push continuation */
		0xff, 0x2e, 0x00, 0x00,	/* jmp far [farptr] */
		0xc3				/* ret */
	};
	static unsigned char shadow[2 + 8 * XCALL_USER];
	int i, k;
	unsigned shadowoff;

	/*
	 * First collect every direct call that crosses.  Code placement is
	 * complete, so the opcode preceding a R_REL16 field can be checked.
	 */
	for (i = 0; i < nobj; i++) {
		struct obj *ob;
		int k;

		ob = &objs[i];
		for (k = 0; k < ob->nrel; k++) {
			struct rel *r;
			struct gsym *g;
			long p;

			r = &ob->rel[k];
			if (r->type != R_REL16 || r->sec < 1 ||
			    r->sec > ob->nsec)
				continue;
			if (ob->sym[r->sym].sec == -1 ||
			    ob->sym[r->sym].sec != 0)
				continue;
			g = findg(ob->sym[r->sym].name);
			if (g == NULL || g->common || g->obj == NULL)
				continue;
			if (segof[i][r->sec - 1] ==
			    segof[g->obj - objs][g->sec - 1])
				continue;
			p = place[i][r->sec - 1] + r->off;
			if (!strcmp(g->name, "cret")) {
				int from;

				from = segof[i][r->sec - 1];
				if (segs[from].type == 0 &&
				    segof[g->obj - objs][g->sec - 1] != from &&
				    p >= 1 && segs[from].data[p - 1] == 0xe9) {
					continue;
				}
			}
			if (p < 1 || segs[segof[i][r->sec - 1]].data[p - 1]
			    != 0xe8) {
				err2("cross-segment relative reference to ",
				     g->name);
				continue;
			}
			addxcall(g, segof[i][r->sec - 1]);
		}
	}

	/*
	 * Then every address of a function outside segment 0: a function
	 * pointer is a segment-0 offset wherever it was taken, so that any
	 * call through it (all of which are in segment 0, see placement)
	 * lands on the function, through a segment-0 thunk.
	 */
	for (i = 0; i < nobj; i++) {
		struct obj *ob;
		int k;

		ob = &objs[i];
		for (k = 0; k < ob->nrel; k++) {
			struct rel *r;
			struct gsym *g;
			struct osym *os;
			int sseg, ok;

			r = &ob->rel[k];
			if ((r->type != R_ABS16 && r->type != R_ABS8) ||
			    r->sec < 1 || r->sec > ob->nsec)
				continue;
			os = &ob->sym[r->sym];
			if (os->sec == -1)
				continue;
			(void)symaddr(ob, r->sym, &sseg, &ok);
			if (!ok || sseg == 0 || segs[sseg].type != 0)
				continue;
			if (os->name[0] != '_') {
				/*
				 * A label: c1's switch tables, which are
				 * in the data segment but are the module's
				 * own code addresses.
				 */
				if (ob->seg != sseg) {
					fprintf(stderr, "ld: %s: refers to "
						"%s in code segment %d from "
						"elsewhere\n", ob->name,
						os->name, sseg);
					errors++;
				}
				continue;
			}
			g = os->bind ? findg(os->name) : NULL;
			if (g == NULL || g->common || g->obj == NULL ||
			    r->type != R_ABS16) {
				fprintf(stderr, "ld: %s: the address of %s, "
					"which is not a global function in "
					"segment 0\n", ob->name, os->name);
				errors++;
				continue;
			}
			addxcall(g, 0);
		}
	}

	{
		static unsigned char epilogue[] = {
			0x8d, 0x66, 0xfc,	/* lea sp,[bp-4] */
			0x5f, 0x5e, 0x5d, 0xc3
		};
		int seg;

		for (seg = 0; seg < nseg; seg++)
			localcret[seg] = -1;
		for (i = 0; i < nobj; i++) {
			struct obj *ob;
			int k;

			ob = &objs[i];
			for (k = 0; k < ob->nrel; k++) {
				struct rel *r;
				struct gsym *g;
				int from, target;

				r = &ob->rel[k];
				if (r->type != R_REL16 || r->sec < 1 ||
				    strcmp(ob->sym[r->sym].name, "cret") != 0)
					continue;
				g = findg("cret");
				if (g == NULL || g->obj == NULL)
					continue;
				from = segof[i][r->sec - 1];
				target = segof[g->obj - objs][g->sec - 1];
				if (from != target && segs[from].type == 0 &&
				    localcret[from] < 0) {
					localcret[from] = segappend(
						&segs[from], epilogue,
						sizeof(epilogue), 1, S_EXEC);
					stubbytes[from] += sizeof(epilogue);
				}
			}
		}
	}

	/*
	 * Nothing crosses, but something (libc's setjmp) refers to the
	 * shadow stack: a depth that stays 0, and room for its one frame.
	 */
	if (nxfunc == 0 && !findg("_xcall_depth") &&
	    referenced("_xcall_depth")) {
		shadowoff = segappend(&segs[dataseg], shadow, 10, 2, S_WRITE);
		defgenerated("_xcall_depth", dataseg, shadowoff);
		defgenerated("_xcall_frames", dataseg, shadowoff + 2);
	}

	/*
	 * One far entry and pointer per callee, followed by one fixed-size
	 * near thunk per caller segment.
	 */
	shadowoff = 0;
	levels = XCALL_USER;
	if (nxfunc) {
		struct gsym *gd, *gf;

		gd = findg("_xcall_depth");
		gf = findg("_xcall_frames");
		if (gd && gf && gd->obj && gf->obj &&
		    segof[gd->obj - objs][gd->sec - 1] == dataseg &&
		    segof[gf->obj - objs][gf->sec - 1] == dataseg) {
			/* the kernel's, in its u area */
			levels = XCALL_KERNEL;
			shadowoff = globaladdr(gd);
			if (globaladdr(gf) != shadowoff + 2)
				error("_xcall_frames must follow _xcall_depth");
		} else if (gd || gf) {
			error("_xcall_depth and _xcall_frames must both be "
			      "defined in data");
		} else {
			shadowoff = segappend(&segs[dataseg], shadow,
					      sizeof(shadow), 2, S_WRITE);
			defgenerated("_xcall_depth", dataseg, shadowoff);
			defgenerated("_xcall_frames", dataseg, shadowoff + 2);
		}
	}
	for (k = 0; k < MAXSEG; k++)
		common[k] = -1;
	for (i = 0; i < nxfunc; i++) {
		struct xfunc *x;
		long target, sel;

		x = &xfuncs[i];
		if (common[x->seg] < 0) {
			unsigned char *c;
			long at;

			at = segappend(&segs[x->seg], farcommon,
				       sizeof(farcommon), 1, S_EXEC);
			common[x->seg] = at;
			c = segs[x->seg].data + at;
			for (k = 0; k < 4; k++)
				put16(c + depthat[k], shadowoff);
			for (k = 0; k < 9; k++)
				put16(c + frameat[k][0],
				      (long)shadowoff + 2 + frameat[k][1]);
			put16(c + 10, levels);
			put16(c + 52, at + 74);
			stubbytes[x->seg] += sizeof(farcommon);
		}
		x->entry = segappend(&segs[x->seg], farentry,
				     sizeof(farentry), 1, S_EXEC);
		target = globaladdr(x->target);
		put16(segs[x->seg].data + x->entry + 1, target);
		put16(segs[x->seg].data + x->entry + 4,
		      common[x->seg] - (long)(x->entry + FARENTRY));
		x->ptr = segappend(&segs[dataseg], ptr, sizeof(ptr), 2,
				   S_WRITE);
		sel = segvalue(x->seg);
		if (sel < 0 || sel > 0xffff)
			error("cross-segment selector does not fit in 16 bits");
		put16(segs[dataseg].data + x->ptr, x->entry);
		put16(segs[dataseg].data + x->ptr + 2, sel);
		stubbytes[x->seg] += sizeof(farentry);
	}
	for (i = 0; i < nxthunk; i++) {
		struct xthunk *t;

		t = &xthunks[i];
		t->addr = segappend(&segs[t->seg], thunk, sizeof(thunk),
				    1, S_EXEC);
		put16(segs[t->seg].data + t->addr + 1, segvalue(t->seg));
		put16(segs[t->seg].data + t->addr + 4, t->addr + 10);
		put16(segs[t->seg].data + t->addr + 8, t->target->ptr);
		stubbytes[t->seg] += sizeof(thunk);
	}
}

/* --------------------------------------------------------------- output */

static void writemap()
{
	FILE *f;
	struct gsym *g;
	int i;

	f = fopen(mapname, "w");
	if (f == NULL) {
		err2("cannot create ", mapname);
		return;
	}
	for (i = 0; i < nseg; i++)
		fprintf(f, "segment %d %s size 0x%04x load 0x%05lx\n", i,
			segs[i].type ? "data" : "code", segs[i].len,
			(long)segs[i].load);
	for (i = 0; i < nxfunc; i++)
		fprintf(f, "%d:0x%04x far %s (%d bytes)\n",
			xfuncs[i].seg, xfuncs[i].entry, xfuncs[i].name,
			FARENTRY);
	for (i = 0; i < nxthunk; i++)
		fprintf(f, "%d:0x%04x thunk %s from %d (%d bytes)\n",
			xthunks[i].seg, xthunks[i].addr,
			xthunks[i].target->name, xthunks[i].seg,
			THUNK);
	for (i = 0; i < nseg; i++)
		if (stubbytes[i])
			fprintf(f, "segment %d stubs 0x%04x bytes\n", i,
				stubbytes[i]);
	for (g = gsyms; g; g = g->next) {
		if (g->generated)
			fprintf(f, "%d:0x%04x %s\n", g->seg, g->addr, g->name);
		else if (g->common && g->resolved)
			fprintf(f, "%d:0x%04x %s\n", dataseg, g->addr, g->name);
		else if (!g->common && g->obj)
			fprintf(f, "%d:0x%04x %s\n",
				segof[g->obj - objs][g->sec - 1],
				place[g->obj - objs][g->sec - 1] + g->val,
				g->name);
	}
	fclose(f);
}

static void writeone(name, p, n)
char *name;
unsigned char *p;
unsigned n;
{
	FILE *f;

	f = fopen(name, "wb");
	if (f == NULL) {
		err2("cannot create ", name);
		return;
	}
	if (n)
		fwrite(p, 1, n, f);
	fclose(f);
}

static void writeflat()
{
	char path[1024];
	int i;

	for (i = 0; i < nseg; i++) {
		if (segs[i].type == 0)
			if (i == 0)
				sprintf(path, "%s.text", outname);
			else
				sprintf(path, "%s.text%d", outname, i);
		else
			sprintf(path, "%s.data", outname);
		writeone(path, segs[i].data, segs[i].filelen);
	}
}

static void putlong(v, f)
unsigned long v;
FILE *f;
{
	int i;

	for (i = 0; i < 4; i++, v >>= 8)
		fputc((int)(v & 0xff), f);
}

/* A global symbol's address in the image, and nlist.h's type of it. */
static int imagesym(g, segp, valp)
struct gsym *g;
int *segp;
unsigned *valp;
{
	if (g->generated) {
		*segp = g->seg;
		*valp = g->addr;
	} else if (g->common) {
		if (!g->resolved)
			return 0;
		*segp = dataseg;
		*valp = g->addr;
	} else if (g->obj && g->sec > 0) {
		*segp = segof[g->obj - objs][g->sec - 1];
		*valp = place[g->obj - objs][g->sec - 1] + g->val;
	} else
		return 0;
	if (segs[*segp].type == 0)
		return 0x22;			/* N_TEXT | N_EXT */
	return *valp < segs[*segp].filelen ? 0x23 : 0x24;  /* data, bss */
}

/*
 * The symbols of an image, for nlist(3) (OBJECT.md section 4), from
 * offset off of the file to its end: an a.out symbol table, eight bytes
 * a global (the name's offset in the strings, the type, the segment
 * where a.out has the overlay, and the value), then the strings after
 * their own length, then a trailer that says where the table is, so that
 * a loader need know nothing of it.
 */
static void writesyms(f, off)
FILE *f;
unsigned off;
{
	struct gsym *g;
	unsigned long strx, nsyms;
	unsigned val;
	int seg, type;

	fseek(f, off, 0);
	strx = 4;
	nsyms = 0;
	for (g = gsyms; g; g = g->next) {
		type = imagesym(g, &seg, &val);
		if (!type)
			continue;
		putlong(strx, f);
		fputc(type, f);
		fputc(seg, f);
		fputc(val & 0xff, f);
		fputc((val >> 8) & 0xff, f);
		strx += strlen(g->name) + 1;
		nsyms++;
	}
	putlong(strx, f);
	for (g = gsyms; g; g = g->next)
		if (imagesym(g, &seg, &val))
			fwrite(g->name, 1, strlen(g->name) + 1, f);
	fwrite("B286SYM\0", 1, 8, f);
	putlong((unsigned long)off, f);
	putlong(nsyms * 8, f);
}

static void writeimage()
{
	FILE *f;
	int i;
	unsigned off;
	unsigned imgoff[MAXSEG];

	f = fopen(outname, "wb");
	if (f == NULL) {
		err2("cannot create ", outname);
		return;
	}
	fwrite("B286EXE\0", 1, 8, f);
	fputc(1, f);
	fputc(0, f);
	fputc(nseg & 0xff, f);
	fputc(nseg >> 8, f);
	{
		struct gsym *g;
		int e = 0, eseg = 0;

		g = findg(entryname);
		if (g && !g->common && g->obj) {
			eseg = segof[g->obj - objs][g->sec - 1];
			e = place[g->obj - objs][g->sec - 1] + g->val;
		}
		fputc(eseg & 0xff, f);
		fputc(eseg >> 8, f);
		fputc(e & 0xff, f);
		fputc(e >> 8, f);
	}
	off = 16 + 20 * nseg;
	off = (off + 511) & ~511;
	for (i = 0; i < nseg; i++) {
		imgoff[i] = segs[i].filelen ? off : 0;
		if (segs[i].filelen)
			off = (off + segs[i].filelen + 511) & ~511;
		fputc(i & 0xff, f);
		fputc(i >> 8, f);
		fputc(segs[i].flags & 0xff, f);
		fputc(segs[i].flags >> 8, f);
		fputc(segs[i].len & 0xff, f);
		fputc((segs[i].len >> 8) & 0xff, f);
		fputc(0, f);
		fputc(0, f);
		fputc(segs[i].filelen & 0xff, f);
		fputc((segs[i].filelen >> 8) & 0xff, f);
		fputc(0, f);
		fputc(0, f);
		fputc(imgoff[i] & 0xff, f);
		fputc((imgoff[i] >> 8) & 0xff, f);
		fputc((imgoff[i] >> 16) & 0xff, f);
		fputc(0, f);
		fputc(segs[i].load & 0xff, f);
		fputc((segs[i].load >> 8) & 0xff, f);
		fputc((segs[i].load >> 16) & 0xff, f);
		fputc(0, f);
	}
	for (i = 0; i < nseg; i++) {
		if (segs[i].filelen) {
			fseek(f, imgoff[i], 0);
			fwrite(segs[i].data, 1, segs[i].filelen, f);
		}
	}
	writesyms(f, off);
	fclose(f);
}

/*
 * Where the floating-point helpers' state is in the data segment, for the
 * header's seventh word: the kernel saves it around a signal handler
 * (ABI.md section 8).  0 if the program has no helpers.
 */
#define	FLTSIZE	100		/* the kernel's struct fps */

static unsigned fltoffset()
{
	struct gsym *a, *b;
	unsigned lo, hi;

	a = findg("fltstate");
	b = findg("fltstate_end");
	if (a == NULL || a->common || a->obj == NULL ||
	    b == NULL || b->common || b->obj == NULL)
		return 0;
	lo = place[a->obj - objs][a->sec - 1] + a->val;
	hi = place[b->obj - objs][b->sec - 1] + b->val;
	if (hi - lo != FLTSIZE || lo == 0) {
		error("fltstate is not where or what the kernel expects");
		return 0;
	}
	return lo;
}

static void putword(w, f)
unsigned w;
FILE *f;
{
	fputc(w & 0xff, f);
	fputc((w >> 8) & 0xff, f);
}

/* segment i's bytes in the file, made even */
static void putseg(i, f)
int i;
FILE *f;
{
	if (segs[i].filelen)
		fwrite(segs[i].data, 1, segs[i].filelen, f);
	if (segs[i].filelen & 1)
		fputc(0, f);
}

#define	NOVL	15		/* sys/h/exec.h's struct ovlhdr */

/*
 * A 2.11BSD separate I&D executable: the 16-byte header (sys/h/exec.h:
 * magic, text, data, bss, syms, entry, fltstate, flag, each a word),
 * then the text, then the initialized data, which starts at 0 in its
 * segment as on the PDP-11.  With one code segment it is 0411.  With more
 * it is 0431, upstream's overlaid separate I&D: struct ovlhdr (the
 * largest of the further segments, then the sizes of all fifteen) follows
 * the header, a_text is segment 0's, and the others' text follows it.
 * On the 286 they are all in core at once (docs/MEDIUM.md).
 */
static void writeaout()
{
	FILE *f;
	unsigned w[8], ov[NOVL + 1];
	unsigned len;
	int i, ncode;
	struct gsym *g;

	ncode = nseg - 1;
	if (dataseg != ncode || ncode > USER_CSEGS) {
		error("-f aout is for at most four code segments and one "
		      "data segment");
		return;
	}
	f = fopen(outname, "wb");
	if (f == NULL) {
		err2("cannot create ", outname);
		return;
	}
	for (i = 0; i <= NOVL; i++)
		ov[i] = 0;
	for (i = 1; i < ncode; i++) {
		len = (segs[i].len + 1) & ~1;
		ov[i] = len;
		if (len > ov[0])
			ov[0] = len;
	}
	w[0] = ncode > 1 ? 0431 : 0411;
	w[1] = (segs[0].len + 1) & ~1;
	w[2] = (segs[dataseg].filelen + 1) & ~1;
	w[3] = segs[dataseg].len - w[2];
	if (segs[dataseg].len < w[2])
		w[3] = 0;
	w[4] = 0;
	w[5] = 0;
	g = findg(entryname);
	if (g && !g->common && g->obj) {
		if (segof[g->obj - objs][g->sec - 1] != 0)
			error("the entry must be in code segment 0");
		w[5] = place[g->obj - objs][g->sec - 1] + g->val;
	}
	w[6] = fltoffset();
	w[7] = 1;			/* no relocation information */
	for (i = 0; i < 8; i++)
		putword(w[i], f);
	if (ncode > 1)
		for (i = 0; i <= NOVL; i++)
			putword(ov[i], f);
	for (i = 0; i < ncode; i++)
		putseg(i, f);
	putseg(dataseg, f);
	fclose(f);
	if (errors)
		exit(1);
}

/* --------------------------------------------------------------- the link */

/*
 * An offset is 16 bits: a segment holds at most 64K.  An a.out's sizes
 * are words besides, so there it is a byte less.
 */
static void checksizes()
{
	unsigned limit;
	char msg[96];
	int i;

	limit = strcmp(format, "aout") ? 0x10000 : 0xffff;
	for (i = 0; i < nseg; i++) {
		if (segs[i].len <= limit)
			continue;
		sprintf(msg, "%s segment %d is %u bytes, more than %u",
		    segs[i].type == 1 ? "data" : "code", i, segs[i].len,
		    limit);
		error(msg);
	}
}

static void usage()
{
	fprintf(stderr, "usage: ld [-o out] [-f flat|image|aout] [-m map] [-T recipe]"
			" [-e entry] [-l loadbase] [-S selector-base]"
			" [-v] obj|archive...\n");
	exit(2);
}

int main(argc, argv)
int argc;
char **argv;
{
	int i, j, k;
	struct gsym *g;
	FILE *relog;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-o") && i + 1 < argc)
			outname = argv[++i];
		else if (!strcmp(argv[i], "-f") && i + 1 < argc)
			format = argv[++i];
		else if (!strcmp(argv[i], "-m") && i + 1 < argc)
			mapname = argv[++i];
		else if (!strcmp(argv[i], "-T") && i + 1 < argc)
			recipe = argv[++i];
		else if (!strcmp(argv[i], "-e") && i + 1 < argc)
			entryname = argv[++i];
		else if (!strcmp(argv[i], "-l") && i + 1 < argc)
			loadbase = strtol(argv[++i], NULL, 0);
		else if (!strcmp(argv[i], "-S") && i + 1 < argc)
			selectorbase = strtol(argv[++i], NULL, 0);
		else if (!strcmp(argv[i], "-R") && i + 1 < argc)
			reloclog = argv[++i];
		else if (!strcmp(argv[i], "-v"))
			verbose = 1;
		else if (argv[i][0] == '-')
			usage();
		else
			readobj(argv[i]);
	}
	loadarchives();
	if (nobj == 0)
		usage();
	if (selectorbase > 0xffff || (selectorbase >= 0 &&
	    (selectorbase & 7)))
		error("-S selector base must be a 16-bit selector");
	relog = reloclog ? fopen(reloclog, "w") : NULL;
	if (reloclog && relog == NULL) {
		err2("cannot create ", reloclog);
		exit(1);
	}

	for (i = 0; i < nobj; i++)
		objs[i].seg = modsegof(objs[i].name);
	{
		int maxcode;

		maxcode = 0;
		for (i = 0; i < nobj; i++)
			if (objs[i].seg > maxcode)
				maxcode = objs[i].seg;
		for (i = 0; i <= maxcode; i++)
			newseg(0, S_ALLOC | S_EXEC);
		dataseg = newseg(1, S_ALLOC | S_WRITE);
	}

	/* globals first, so a common can give way to a definition */
	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = &objs[i];
		for (k = 0; k < ob->nsym; k++) {
			struct osym *s;

			s = &ob->sym[k];
			if (!s->bind)
				continue;
			if (s->sec == -2)
				defcommon(s->name, ob, s->val, s->align);
			else if (s->sec > 0)
				defglobal(s->name, ob, s->sec, s->val);
		}
	}

	/* code, then data, then bss, then commons */
	for (j = 0; j < nseg; j++) {
		if (segs[j].type != 0)
			continue;
		for (i = 0; i < nobj; i++) {
			struct obj *ob;

			ob = &objs[i];
			if (ob->seg != j)
				continue;
			for (k = 0; k < ob->nsec; k++) {
				if (!(ob->sec[k].flags & S_EXEC))
					continue;
				if (ob->sec[k].flags & S_BSS)
					continue;
				if (j != 0 && (ob->sec[k].flags & S_ICALL)) {
					fprintf(stderr, "ld: %s: calls through "
						"a pointer, so it must be in "
						"code segment 0, not %d\n",
						ob->name, j);
					errors++;
				}
				place[i][k] = segappend(&segs[j],
					  ob->sec[k].data, ob->sec[k].size,
					  ob->sec[k].align,
					  ob->sec[k].flags & S_EXEC);
				segof[i][k] = j;
			}
		}
	}
	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = &objs[i];
		for (k = 0; k < ob->nsec; k++) {
			if (!(ob->sec[k].flags & S_ALLOC))
				continue;
			if (ob->sec[k].flags & (S_EXEC | S_BSS))
				continue;
			place[i][k] = segappend(&segs[dataseg],
				  ob->sec[k].data, ob->sec[k].size,
				  ob->sec[k].align, ob->sec[k].flags);
			segof[i][k] = dataseg;
		}
	}
	buildstubs();
	segs[dataseg].filelen = segs[dataseg].len;
	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = &objs[i];
		for (k = 0; k < ob->nsec; k++) {
			if (!(ob->sec[k].flags & S_BSS))
				continue;
			place[i][k] = segappend(&segs[dataseg], NULL,
				  ob->sec[k].size, ob->sec[k].align, 0);
			segof[i][k] = dataseg;
		}
	}
	for (g = gsyms; g; g = g->next) {
		if (!g->common)
			continue;
		g->addr = segappend(&segs[dataseg], NULL, g->val, g->align, 0);
		g->resolved = 1;
	}
	for (j = 0; j < nseg; j++)
		if (segs[j].type == 0)
			segs[j].filelen = segs[j].len;
	/*
	 * The classic ends, for a program that asks for them: _etext of
	 * code segment 0, and _edata and _end of the data segment (sbrk's
	 * first break is _end).
	 */
	if (findg("_etext") == NULL)
		defgenerated("_etext", 0, segs[0].len);
	if (findg("_edata") == NULL)
		defgenerated("_edata", dataseg, segs[dataseg].filelen);
	if (findg("_end") == NULL)
		defgenerated("_end", dataseg, segs[dataseg].len);

	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = &objs[i];
		for (k = 0; k < ob->nrel; k++) {
			struct rel *r;
			long s, p, v;
			int ok, sseg, fseg;

			r = &ob->rel[k];
			if (r->sec < 1 || r->sec > ob->nsec) {
				error("relocation has no section");
				continue;
			}
			fseg = segof[i][r->sec - 1];
			s = symaddr(ob, r->sym, &sseg, &ok);
			if (!ok) {
				fprintf(stderr, "ld: %s: undefined symbol %s\n",
					ob->name, ob->sym[r->sym].name);
				errors++;
				continue;
			}
			p = place[i][r->sec - 1] + r->off;
			if ((r->type == R_REL8 || r->type == R_REL16) &&
			    ob->sym[r->sym].sec != -1 && sseg != fseg) {
				struct gsym *gx;
				struct xfunc *x;
				struct xthunk *t;

				gx = r->type == R_REL16 ?
					findg(ob->sym[r->sym].name) : NULL;
				x = gx ? xfuncfor(gx) : NULL;
				t = x ? xthunkfor(fseg, x) : NULL;
				if (r->type == R_REL16 &&
				    strcmp(ob->sym[r->sym].name, "cret") == 0 &&
				    p >= 1 && segs[fseg].data[p - 1] == 0xe9 &&
				    localcret[fseg] >= 0) {
					s = localcret[fseg];
					sseg = fseg;
				}
				else
				if (t) {
					s = t->addr;
					sseg = fseg;
				} else {
					fprintf(stderr,
						"ld: %s: %s crosses a segment "
						"without a stub\n", ob->name,
						ob->sym[r->sym].name);
					errors++;
					continue;
				}
			}
			/*
			 * A function's address is always a segment-0 one
			 * (buildstubs): its own, or a thunk's.
			 */
			if ((r->type == R_ABS16 || r->type == R_ABS8) &&
			    ob->sym[r->sym].sec != -1 && sseg != 0 &&
			    segs[sseg].type == 0 &&
			    ob->sym[r->sym].name[0] == '_') {
				struct gsym *gx;
				struct xfunc *x;
				struct xthunk *t;

				gx = findg(ob->sym[r->sym].name);
				x = gx ? xfuncfor(gx) : NULL;
				t = x ? xthunkfor(0, x) : NULL;
				if (t == NULL)
					continue;	/* reported already */
				s = t->addr;
				sseg = 0;
			}
			if (reloclog)
				fprintf(relog, "%d %ld %s\n", fseg, p,
					ob->sym[r->sym].name);
			switch (r->type) {
			case R_ABS8:
				v = s + r->addend;
				*(segs[fseg].data + p) = v & 0xff;
				break;
			case R_ABS16:
				v = s + r->addend;
				put16(segs[fseg].data + p, v);
				break;
			case R_REL8:
				v = s + r->addend - (p + 1);
				if (v < -128 || v > 127)
					error("a short jump is out of range "
					      "after linking");
				*(segs[fseg].data + p) = v & 0xff;
				break;
			case R_REL16:
				v = s + r->addend - (p + 2);
				put16(segs[fseg].data + p, v);
				break;
			case R_SEG16:
				v = segvalue(sseg) + r->addend;
				if (v < 0 || v > 0xffff)
					error("segment selector relocation "
					      "does not fit in 16 bits");
				put16(segs[fseg].data + p, v);
				break;
			default:
				error("unknown relocation type");
			}
		}
	}

	if (strcmp(format, "flat"))
		checksizes();
	if (errors)
		exit(1);

	for (i = 0; i < nseg; i++)
		segs[i].load = loadbase ? (unsigned)loadbase +
				(unsigned)(i * 0x10000L) : 0;

	if (relog)
		fclose(relog);
	if (mapname)
		writemap();
	if (!strcmp(format, "flat"))
		writeflat();
	else if (!strcmp(format, "image"))
		writeimage();
	else if (!strcmp(format, "aout"))
		writeaout();
	else
		usage();

	if (verbose)
		for (i = 0; i < nseg; i++)
			fprintf(stderr, "ld: segment %d: %u bytes\n", i,
				segs[i].len);
	return (0);
}
