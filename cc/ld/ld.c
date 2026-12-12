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
 *
 * The 286 gives it 64K of data, so it keeps little: for each object where
 * it is and what its sections are, and the global symbols.  An object's
 * symbols, relocations and bytes are read from its file when they are
 * wanted, and the output is written as it goes, each relocation patched in
 * place.  The stubs ld makes are spooled to a temporary file.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#define MAXSEG	8
#define MAXSEC	8
#define MAXOBJ	512
#define MAXARCH	32
#define NHASH	128
#define MAXXCALL 512
/* levels of the shadow stack: the kernel's own, and a program's */
#define XCALL_KERNEL 64
#define XCALL_USER 256
#define FARENTRY 6	/* bytes in a far entry (buildstubs) */
#define FARCOMMON 110	/* and in the routine a segment's entries share */
#define THUNK	11	/* and in a thunk */
#define MAXSTUB	128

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
	char	flags;
	char	segof;		/* the segment it is placed in */
	char	pad;		/* bytes of fill before it there */
	int	align;
	unsigned size;
	long data;		/* its bytes, from the object's base */
	unsigned place;		/* its offset in the segment */
};

/* an object: a file, or an archive's member */
struct obj {
	char	*name;
	char	*path;		/* the file it is in */
	long	base;		/* where in that file */
	long symoff, reloff, stroff;	/* an object may pass 64K */
	unsigned nsym, nrel, strl;
	char	nsec;
	char	seg;		/* the code segment it is placed in */
	struct sec *sec;
};

/* a relocation */
struct rel {
	unsigned off;
	unsigned sym;
	long	addend;
	int	type;
	int	sec;
};

/* a symbol of the object whose symbols are loaded */
struct osym {
	char	*name;
	int	sec;		/* 1..nsec, 0 undef, -1 abs, -2 common */
	unsigned val;
	int	bind;
	int	align;
};

/*
 * A global name.  Every name an object refers to or defines has one, found
 * by hash; one that is listed has been given a meaning, and the list, newest
 * first, is the order the map and the image's symbols are in.
 */
struct gsym {
	struct gsym *next;
	struct gsym *hnext;
	char	*name;
	int	obj;		/* the defining object, -1 for none */
	unsigned val;		/* a value; a common's size, then address */
	char	align;
	char	sec;
	char	seg;
	unsigned listed : 1,
		common : 1,
		resolved : 1,	/* a common, placed */
		generated : 1,	/* linker-defined symbol in a segment */
		ref : 1,	/* an object refers to it */
		def : 1;	/* an object defines it */
};

struct dseg {
	int	type;		/* 0 code, 1 data */
	int	flags;		/* the image's: S_ALLOC and more */
	long	len;		/* the memory size, bss included */
	long	filelen;	/* what is in the file, bss excluded */
	unsigned align;
	long	load;		/* a physical address */
	unsigned tailroom;	/* the room for bytes ld makes */
	long	tailat;
	unsigned tailfileat;
};

struct xfunc {
	struct gsym *target;
	int	seg;
	unsigned entry;
	unsigned ptr;
};

struct xthunk {
	struct xfunc *target;
	int	seg;
	unsigned addr;
};

static struct obj *objs[MAXOBJ];
static int nobj;
static struct gsym *gsyms;
static struct gsym *ghash[NHASH];
static struct dseg segs[MAXSEG];
static int nseg;
static int dataseg;
static int errors;
static int verbose;
static char *outname = "a.out";
static char *mapname;
static char *recipe;
/* by default start for a program (crt0's: _start would be C's start()),
   and _start for a flat image or the kernel's */
static char *entryname;
static char *reloclog;
static char *format = "image";
static long loadbase;
static long selectorbase = -1;
static int realmode;
static long segtab = -1;	/* 8086 a.out: the code segments' paragraphs */
static int farcommonbytes = FARCOMMON;
static int farentrybytes = FARENTRY;
static int thunkbytes = THUNK;
static struct xfunc *xfuncs;
static int nxfunc;
static struct xthunk *xthunks;
static int nxthunk;
static unsigned stubbytes[MAXSEG];
static long localcret[MAXSEG];
static int tailfd = -1;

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

/* ------------------------------------------------------------ the input */

/* the file being read, kept open from one read to the next */
static FILE *inf;
static char *inpath;

static FILE *infile(path)
char *path;
{
	if (inf != NULL && strcmp(path, inpath) == 0)
		return (inf);
	if (inf != NULL)
		fclose(inf);
	inf = fopen(path, "rb");
	inpath = path;
	if (inf == NULL) {
		err2("cannot open ", path);
		exit(1);
	}
	return (inf);
}

static void readat(path, off, buf, n)
char *path;
long off;
unsigned char *buf;
unsigned n;
{
	FILE *f;

	if (n == 0)
		return;
	f = infile(path);
	if (fseek(f, off, 0) != 0 || fread(buf, 1, n, f) != n) {
		err2("cannot read ", path);
		exit(1);
	}
}

static long filesize(path)
char *path;
{
	FILE *f;

	f = infile(path);
	fseek(f, 0L, 2);
	return (ftell(f));
}

/*
 * The symbols of one object at a time, six bytes each of the file's twelve,
 * and the strings.  symobj is the object they are of, or -1.  One buffer
 * holds them all, made before anything else for the largest input
 * (sizeinputs): taken and freed object by object, what else is allocated
 * would break up the room it needs.
 */
struct csym {
	unsigned name;
	unsigned val;
	char	sec;
	char	info;		/* bind, and the alignment above it */
};

static char *symbuf;
static unsigned symcap;
static struct csym *syms;
static char *strtab;
static unsigned cnsym, cstrl;
static int symobj = -1;

static void symroom(n)
unsigned n;
{
	if (n <= symcap)
		return;
	if (symbuf != NULL)
		free(symbuf);
	symcap = n;
	symbuf = xmalloc(n);
}

static void readsyms(o)
struct obj *o;
{
	unsigned char p[12];
	unsigned k;
	FILE *f;
	int align;

	symobj = -1;
	cnsym = o->nsym;
	cstrl = o->strl;
	symroom((unsigned)sizeof(struct csym) * cnsym + cstrl + 1);
	syms = (struct csym *)symbuf;
	strtab = symbuf + sizeof(struct csym) * cnsym;
	f = infile(o->path);
	fseek(f, o->base + o->symoff, 0);
	for (k = 0; k < cnsym; k++) {
		if (fread((char *)p, 1, 12, f) != 12) {
			err2("cannot read ", o->path);
			exit(1);
		}
		syms[k].name = get16(p);
		syms[k].val = get16(p + 2);
		syms[k].sec = (short)get16(p + 4);
		align = get16(p + 8);
		if (align > 63) {
			err2("an alignment over 63 in ", o->path);
			exit(1);
		}
		syms[k].info = (p[7] != 0) | (align < 1 ? 1 : align) << 1;
	}
	readat(o->path, o->base + o->stroff, (unsigned char *)strtab, cstrl);
	strtab[cstrl] = 0;
}

static void loadsyms(i)
int i;
{
	if (symobj == i)
		return;
	readsyms(objs[i]);
	symobj = i;
}

/* symbol k of those loaded */
static void getsym(k, s)
unsigned k;
struct osym *s;
{
	struct csym *c;

	if (k >= cnsym) {
		error("a relocation names a symbol that is not there");
		exit(1);
	}
	c = &syms[k];
	s->name = c->name < cstrl ? strtab + c->name : "";
	s->val = c->val;
	s->sec = c->sec;
	s->bind = c->info & 1;
	s->align = (c->info & 0377) >> 1;
}

/* relocations are read in turn, through a stream of their own */
static FILE *relf;
static char *relpath;

static void startrels(i)
int i;
{
	struct obj *o;

	o = objs[i];
	if (relf == NULL || strcmp(o->path, relpath) != 0) {
		if (relf != NULL)
			fclose(relf);
		relf = fopen(o->path, "rb");
		relpath = o->path;
		if (relf == NULL) {
			err2("cannot open ", o->path);
			exit(1);
		}
	}
	fseek(relf, o->base + o->reloff, 0);
}

static void nextrel(r)
struct rel *r;
{
	unsigned char p[12];

	if (fread(p, 1, 12, relf) != 12) {
		err2("cannot read ", relpath);
		exit(1);
	}
	r->off = get16(p);
	r->sym = get16(p + 2);
	r->addend = get32(p + 4);
	r->type = p[8];
	r->sec = p[9];
}

static struct gsym *hashed(name, make)
char *name;
int make;
{
	struct gsym *g;
	unsigned h;
	char *p;

	h = 0;
	for (p = name; *p; p++)
		h = h * 31 + (unsigned char)*p;
	h %= NHASH;
	for (g = ghash[h]; g; g = g->hnext)
		if (strcmp(g->name, name) == 0)
			return (g);
	if (!make)
		return (NULL);
	g = (struct gsym *)xmalloc(sizeof(*g) + strlen(name) + 1);
	memset((char *)g, 0, sizeof(*g));
	g->name = (char *)(g + 1);
	strcpy(g->name, name);
	g->obj = -1;
	g->hnext = ghash[h];
	ghash[h] = g;
	return (g);
}

/*
 * The object at base in the file path, size bytes long, into o: its header
 * and sections.  0 if it is not one.
 */
static int readheader(o, name, path, base, size)
struct obj *o;
char *name, *path;
long base, size;
{
	unsigned char h[32], sh[16];
	int i;

	if (size >= 32)
		readat(path, base, h, 32);
	if (size < 32 || memcmp(h, "B286", 4) != 0) {
		err2("not a BSD286 object: ", name);
		return (0);
	}
	o->name = name;
	o->path = path;
	o->base = base;
	o->seg = 0;
	o->nsec = get16(h + 8) > MAXSEC ? MAXSEC : get16(h + 8);
	o->nsym = get16(h + 10);
	o->nrel = get16(h + 12);
	o->strl = get16(h + 14);
	o->symoff = get32(h + 16);
	o->reloff = get32(h + 20);
	o->stroff = get32(h + 24);
	o->sec = (struct sec *)xmalloc(sizeof(struct sec) * (o->nsec + 1));
	for (i = 0; i < o->nsec; i++) {
		readat(path, base + 32 + 16L * i, sh, 16);
		o->sec[i].flags = get16(sh + 2);
		o->sec[i].size = get32(sh + 4);
		o->sec[i].data = get32(sh + 8);
		o->sec[i].align = get16(sh + 12);
		if (o->sec[i].align < 1)
			o->sec[i].align = 1;
		o->sec[i].segof = 0;
		o->sec[i].pad = 0;
		o->sec[i].place = 0;
	}
	return (1);
}

/* link the object o, whose symbols are loaded */
static void addobj(o)
struct obj *o;
{
	struct osym s;
	struct gsym *g;
	unsigned k;

	if (nobj == MAXOBJ) {
		error("too many objects");
		return;
	}
	for (k = 0; k < cnsym; k++) {
		getsym(k, &s);
		if (s.sec == 0) {
			g = hashed(s.name, 1);
			g->ref = 1;
		} else if (s.bind) {
			g = hashed(s.name, 1);
			g->def = 1;
		}
	}
	symobj = nobj;
	objs[nobj] = (struct obj *)xmalloc(sizeof(struct obj));
	*objs[nobj++] = *o;
}

/*
 * Archives: the common "!<arch>" format, as the host's ar and 2.11BSD's
 * write it, with BSD's "#1/len" long names and GNU's "name/". A member
 * is linked if it defines a global some linked object refers to and
 * nothing defines yet (a common counts, as it did for upstream's ld), and
 * so on until no more are wanted (loadarchives), so the archives may come
 * in any order on the command line.
 */
#define ARMAG	"!<arch>\n"
#define SARMAG	8
#define ARHDR	60

struct arch {
	char	*path;
	char	*used;		/* a flag for each member */
	int	nused;
};

static struct arch archs[MAXARCH];
static int narch;

/* whether a member's symbols, which are loaded, define a name wanted */
static int wantedby()
{
	struct osym s;
	struct gsym *g;
	unsigned k;

	for (k = 0; k < cnsym; k++) {
		getsym(k, &s);
		if (!s.bind || (s.sec <= 0 && s.sec != -2))
			continue;
		g = hashed(s.name, 0);
		if (g != NULL && g->ref && !g->def)
			return (1);
	}
	return (0);
}

/*
 * The member of the archive path, size bytes long, at *offp: its name,
 * and where its contents are and how long.  *offp moves on to the next.
 * 0 at the end, or at a member that is not one.
 */
static int member(path, size, offp, mname, mp, msizep)
char *path;
long size, *offp, *mp, *msizep;
char *mname;
{
	unsigned char h[ARHDR + 1];
	long off, msize, whole, m;
	int i, nl;

	off = *offp;
	if (off + ARHDR > size)
		return (0);
	readat(path, off, h, ARHDR);
	h[ARHDR] = 0;
	if (h[58] != '`' || h[59] != '\n') {
		err2("bad archive member header in ", path);
		return (0);
	}
	whole = msize = strtol((char *)h + 48, (char **)0, 10);
	if (off + ARHDR + whole > size) {
		err2("truncated archive ", path);
		return (0);
	}
	m = off + ARHDR;
	if (memcmp((char *)h, "#1/", 3) == 0) {
		nl = (int)strtol((char *)h + 3, (char **)0, 10);
		if (nl > 255)
			nl = 255;
		readat(path, m, (unsigned char *)mname, nl);
		mname[nl] = 0;
		m += nl;
		msize -= nl;
	} else {
		memcpy(mname, (char *)h, 16);
		mname[16] = 0;
		for (i = 15; i >= 0 && (mname[i] == ' ' || mname[i] == '/');
		    i--)
			mname[i] = 0;
	}
	if (strncmp(mname, "__.SYMDEF", 9) == 0)
		mname[0] = 0;		/* a ranlib index: skipped */
	*offp = off + ARHDR + whole + (whole & 1);
	*mp = m;
	*msizep = msize;
	return (1);
}

/* whether the file path, size bytes long, is an archive */
static int isarchive(path, size)
char *path;
long size;
{
	unsigned char magic[SARMAG];

	if (size < SARMAG)
		return (0);
	readat(path, 0L, magic, SARMAG);
	return (memcmp((char *)magic, ARMAG, SARMAG) == 0);
}

/* the bytes of the symbols of the object at base in path, if it is one */
static unsigned symbytes(path, base, size)
char *path;
long base, size;
{
	unsigned char h[32];

	if (size < 32)
		return (0);
	readat(path, base, h, 32);
	if (memcmp((char *)h, "B286", 4) != 0)
		return (0);
	return ((unsigned)sizeof(struct csym) * (unsigned)get16(h + 10) +
	    (unsigned)get16(h + 14) + 1);
}

/* make the symbols' buffer, for the largest object among the inputs */
static void sizeinputs(names, n)
char **names;
int n;
{
	char mname[256];
	long size, off, m, msize;
	unsigned most, b;
	FILE *f;
	int i;

	most = 1;
	for (i = 0; i < n; i++) {
		f = fopen(names[i], "rb");
		if (f == NULL)
			continue;		/* readobj() says */
		fclose(f);
		size = filesize(names[i]);
		if (!isarchive(names[i], size)) {
			b = symbytes(names[i], 0L, size);
			if (b > most)
				most = b;
			continue;
		}
		off = SARMAG;
		while (member(names[i], size, &off, mname, &m, &msize)) {
			b = symbytes(names[i], m, msize);
			if (b > most)
				most = b;
		}
	}
	if (!errors)
		symroom(most);
}

/* one pass over archive a; whether it gave anything */
static int scanarchive(a)
struct arch *a;
{
	long off, size, msize, m;
	char mname[256], full[512];
	struct obj o;
	int i, n, more;

	more = 0;
	size = filesize(a->path);
	off = SARMAG;
	n = 0;
	while (member(a->path, size, &off, mname, &m, &msize)) {
		if (!mname[0])
			continue;
		if (n == a->nused) {
			i = a->nused ? a->nused * 2 : 64;
			a->used = a->used ? realloc(a->used, i) : malloc(i);
			if (a->used == NULL) {
				fprintf(stderr, "ld: out of memory\n");
				exit(1);
			}
			memset(a->used + a->nused, 0, i - a->nused);
			a->nused = i;
		}
		if (a->used[n]) {
			n++;
			continue;
		}
		sprintf(full, "%s(%s)", a->path, mname);
		if (!readheader(&o, full, a->path, m, msize)) {
			a->used[n++] = 1;	/* said once */
			continue;
		}
		readsyms(&o);
		if (wantedby()) {
			o.name = savestr(full);
			addobj(&o);
			a->used[n] = 1;
			more = 1;
		} else
			free((char *)o.sec);
		n++;
	}
	return (more);
}

static void loadarchives()
{
	int i, more;

	do {
		more = 0;
		for (i = 0; i < narch; i++)
			more |= scanarchive(&archs[i]);
	} while (more);
}

static void readobj(name)
char *name;
{
	FILE *f;
	long size;
	struct obj o;

	f = fopen(name, "rb");
	if (f == NULL) {
		err2("cannot open ", name);
		return;
	}
	fclose(f);
	size = filesize(name);
	if (isarchive(name, size)) {
		if (narch == MAXARCH) {
			error("too many archives");
			return;
		}
		archs[narch++].path = name;
		return;
	}
	if (readheader(&o, name, name, 0L, size)) {
		readsyms(&o);
		addobj(&o);
	}
}

/* --------------------------------------------------------------- segments */

/*
 * Room for n bytes at align in segment s: their offset, and in *padp the
 * fill before them.
 */
static long segappend(s, n, align, padp)
struct dseg *s;
long n;
int align;
int *padp;
{
	int pad;

	if (align < 1)
		align = 1;
	pad = (int)((align - (s->len % align)) % align);
	s->len += pad;
	s->len += n;
	if (align > (int)s->align)
		s->align = align;
	if (padp)
		*padp = pad;
	return (s->len - n);
}

/* pad bytes of fill at p, for code or data */
static void fill(p, pad, code)
unsigned char *p;
int pad, code;
{
	int k;

	if (!code) {
		memset((char *)p, 0, pad);
		return;
	}
	/* the no-op fill GNU ld uses in code, so images match */
	for (k = 0; k < pad; k++)
		p[k] = (k & 1) ? 0x90 : 0x66;
	if (pad & 1)
		p[pad - 1] = 0x90;
}

/* write n generated bytes at a segment offset to the stub spool */
static void tailput(seg, off, p, n)
int seg;
long off;
unsigned char *p;
unsigned n;
{
	struct dseg *s;
	unsigned at;
	int w;
	extern int errno;

	if (n == 0)
		return;
	s = &segs[seg];
	at = s->tailfileat + (unsigned)(off - s->tailat);
	if (lseek(tailfd, (long)at, 0) != (long)at) {
		fprintf(stderr, "ld: cannot seek temporary file at %u\n", at);
		exit(1);
	}
	w = write(tailfd, (char *)p, n);
	if (w != (int)n) {
		fprintf(stderr, "ld: temporary file write at %u is %d of %u (errno %d)\n",
		    at, w, n, errno);
		exit(1);
	}
}

static void put16(p, v)
unsigned char *p;
long v;
{
	p[0] = v & 0xff;
	p[1] = (v >> 8) & 0xff;
}

static void tailput16(seg, off, v)
int seg;
long off, v;
{
	unsigned char b[2];

	put16(b, v);
	tailput(seg, off, b, sizeof(b));
}

static long stubappend(seg, p, n, align)
int seg;
unsigned char *p;		/* NULL: zeros */
unsigned n;
int align;
{
	struct dseg *s;
	long at, old;
	int pad;
	static unsigned char zeros[MAXSTUB];
	unsigned char fillbuf[16];

	s = &segs[seg];
	old = s->len;
	at = segappend(s, (long)n, align, &pad);
	if (s->len - s->tailat > (long)s->tailroom) {
		fprintf(stderr, "ld: no room for the stubs\n");
		exit(1);
	}
	if (pad > (int)sizeof(fillbuf)) {
		error("internal stub padding is too large");
		exit(1);
	}
	fill(fillbuf, pad, s->type == 0);
	tailput(seg, old, fillbuf, pad);
	if (p == NULL)
		p = zeros;
	if (n > MAXSTUB) {
		error("internal stub is too large");
		exit(1);
	}
	tailput(seg, at, p, n);
	return (at);
}

static int newseg(type)
int type;
{
	struct dseg *s;

	if (nseg == MAXSEG) {
		error("too many segments");
		return (0);
	}
	s = &segs[nseg];
	s->type = type;
	s->flags = S_ALLOC | (type ? S_WRITE : S_EXEC);
	s->len = 0;
	s->filelen = 0;
	s->align = 1;
	s->load = 0;
	s->tailroom = 0;
	s->tailat = 0;
	s->tailfileat = 0;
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
			/*
			 * An object named without a directory is one built
			 * where its source is, as a 2.11BSD Makefile builds
			 * it: the module's last part names it.
			 */
			if (strchr(name, '/') == NULL && i > (int)strlen(name) &&
			    path[i - strlen(name) - 1] == '/' &&
			    strcmp(path + i - strlen(name), name) == 0)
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

	g = hashed(name, 0);
	return (g != NULL && g->listed ? g : NULL);
}

/* give name a meaning: at the front of the list */
static struct gsym *newg(name)
char *name;
{
	struct gsym *g;

	g = hashed(name, 1);
	g->next = gsyms;
	gsyms = g;
	g->listed = 1;
	g->obj = -1;
	g->sec = 0;
	g->val = 0;
	g->common = 0;
	g->align = 1;
	g->resolved = 0;
	g->generated = 0;
	return (g);
}

/*
 * A name that one object uses as an uninitialized variable and another
 * defines as code is two things, not one: bound together, every store to
 * the variable lands in data at the function's offset.
 */
static void notdata(name, o)
char *name;
int o;
{
	fprintf(stderr, "ld: %s is a common in one object and code in %s\n",
	    name, objs[o]->name);
	errors++;
}

static void defglobal(name, o, sec, val)
char *name;
int o;
int sec;
unsigned val;
{
	struct gsym *g;

	g = findg(name);
	if (g == NULL) {
		g = newg(name);
		g->obj = o;
		g->sec = sec;
		g->val = val;
		return;
	}
	if (g->common) {		/* a definition beats a common */
		if (objs[o]->sec[sec - 1].flags & S_EXEC)
			notdata(name, o);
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
int o;
unsigned size;
int align;
{
	struct gsym *g;

	g = findg(name);
	if (g == NULL) {
		g = newg(name);
		g->obj = o;
		g->sec = -2;
		g->val = size;
		g->common = 1;
		g->align = align;
		return;
	}
	if (!g->common && g->obj >= 0 && g->sec > 0 &&
	    (objs[g->obj]->sec[g->sec - 1].flags & S_EXEC))
		notdata(name, g->obj);
	if (g->common && size > g->val) {
		g->val = size;
		if (align > g->align)
			g->align = align;
	}
}

/* the segment and address of the section a listed global is in */
static int gseg(g)
struct gsym *g;
{
	return (objs[g->obj]->sec[g->sec - 1].segof);
}

static unsigned globaladdr(g)
struct gsym *g;
{
	return ((unsigned)objs[g->obj]->sec[g->sec - 1].place + g->val);
}

/*
 * The address in its segment, and the segment, of s, a symbol of object o;
 * and whether it was found at all.
 */
static long symaddr(o, s, segp, okp)
int o;
struct osym *s;
int *segp, *okp;
{
	struct gsym *g;

	*okp = 0;
	*segp = 0;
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
			return (g->val);
		}
		if (g->generated) {
			*okp = 1;
			*segp = g->seg;
			return (g->val);
		}
		if (g->obj < 0 || g->sec <= 0)
			return (0);
		*okp = 1;
		*segp = gseg(g);
		return (globaladdr(g));
	}
	if (s->sec > 0) {			/* defined here */
		if (s->bind) {
			g = findg(s->name);
			if (g && !g->common && g->obj >= 0 && g->obj != o) {
				*okp = 1;
				*segp = gseg(g);
				return (globaladdr(g));
			}
		}
		*okp = 1;
		*segp = objs[o]->sec[s->sec - 1].segof;
		return ((unsigned)objs[o]->sec[s->sec - 1].place + s->val);
	}
	if (s->sec == -2) {			/* common */
		g = findg(s->name);
		if (g && !g->common && g->obj >= 0) {
			*okp = 1;
			*segp = gseg(g);
			return (globaladdr(g));
		}
		if (g && g->common && g->resolved) {
			*okp = 1;
			*segp = dataseg;
			return (g->val);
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
	g = newg(name);
	g->resolved = 1;
	g->val = addr;
	g->seg = seg;
	g->generated = 1;
}

/*
 * A program's selectors, with RPL 3, as the kernel's table has them
 * (sys/ia16/machine.h): code segment 0 and the data where they always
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
	if (realmode)
		return (segs[seg].load >> 4);
	if (selectorbase >= 0)
		return (selectorbase + 8 * seg);
	if (strcmp(format, "aout") == 0) {
		if (segs[seg].type == 1)
			return (USEL_DATA);
		return (seg == 0 ? USEL_CODE : USEL_CODE1 + 8 * (seg - 1));
	}
	return (seg);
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

/* the tables of what crosses segments, made once */
static void xtables()
{
	if (xfuncs != NULL)
		return;
	xfuncs = (struct xfunc *)xmalloc(MAXXCALL * sizeof(*xfuncs));
	xthunks = (struct xthunk *)xmalloc(MAXXCALL * sizeof(*xthunks));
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

	xtables();
	x = xfuncfor(g);
	if (x == NULL) {
		if (nxfunc == MAXXCALL) {
			error("too many cross-segment callees");
			return;
		}
		x = &xfuncs[nxfunc++];
		x->target = g;
		x->seg = gseg(g);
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
	struct gsym *g;

	g = hashed(name, 0);
	return (g != NULL && g->ref);
}

/* the byte before offset off of object o's section sec, or -1 */
static int byteat(o, sec, off)
int o, sec;
unsigned off;
{
	unsigned char c;

	if (off == 0 || (objs[o]->sec[sec].flags & S_BSS))
		return (-1);
	readat(objs[o]->path, objs[o]->base + objs[o]->sec[sec].data + off - 1,
	    &c, 1);
	return (c);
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
	static unsigned char farcommon86[] = {
		0x53,				/* push bx */
		0x55,				/* push bp */
		0x89, 0xe5,			/* mov bp,sp */
		0x8b, 0x1e, 0x00, 0x00,		/* mov bx,[depth] */
		0x81, 0xfb, 0x00, 0x00,		/* cmp bx,levels */
		0x73, 0x5d,			/* jae overflow */
		0xff, 0x06, 0x00, 0x00,		/* inc word [depth]: claim */
		0xd1, 0xe3, 0xd1, 0xe3, 0xd1, 0xe3, /* shl bx,1 x 3 */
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
		0xd1, 0xe3, 0xd1, 0xe3, 0xd1, 0xe3, /* shl bx,1 x 3 */
		0x8f, 0x87, 0x00, 0x00,		/* pop [frames-2+bx]: bx */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-4+bx] */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-6+bx] */
		0xff, 0xb7, 0x00, 0x00,		/* push [frames-8+bx] */
		0x8b, 0x9f, 0x00, 0x00,		/* mov bx,[frames-2+bx] */
		0xff, 0x0e, 0x00, 0x00,		/* dec word [depth] */
		0xcb,				/* retf */
		0xcc, 0xeb, 0xfe		/* overflow: int 3; hang */
	};
	static int depthat[] = { 6, 16, 77, 104 };
	static int depthat86[] = { 6, 16, 80, 110 };
	static int frameat[][2] = {
		{ 26, 0 }, { 33, 2 }, { 40, 4 }, { 47, 6 }, { 84, -2 },
		{ 88, -4 }, { 92, -6 }, { 96, -8 }, { 100, -2 }
	};
	static int frameat86[][2] = {
		{ 29, 0 }, { 36, 2 }, { 43, 4 }, { 50, 6 }, { 90, -2 },
		{ 94, -4 }, { 98, -6 }, { 102, -8 }, { 106, -2 }
	};
	static unsigned char farentry[] = {
		0x68, 0x00, 0x00,		/* push callee */
		0xe9, 0x00, 0x00		/* jmp common */
	};
	char farentry_size_check[sizeof(farentry) == FARENTRY ? 1 : -1];
	static unsigned char farentry86[] = {
		0xb8, 0x00, 0x00,		/* mov ax,callee */
		0x50,				/* push ax */
		0xe9, 0x00, 0x00		/* jmp common */
	};
	long common[MAXSEG];
	int levels;
	static unsigned char ptr[4];
	static unsigned char thunk[] = {
		0x68, 0x00, 0x00,		/* push return selector */
		0x68, 0x00, 0x00,		/* push continuation */
		0xff, 0x2e, 0x00, 0x00,	/* jmp far [farptr] */
		0xc3				/* ret */
	};
	static unsigned char thunk86[] = {
		0xb8, 0x00, 0x00,		/* mov ax,return selector */
		0x50,				/* push ax */
		0xb8, 0x00, 0x00,		/* mov ax,continuation */
		0x50,				/* push ax */
		0xff, 0x2e, 0x00, 0x00,	/* jmp far [farptr] */
		0xc3				/* ret */
	};
	/*
	 * An a.out's code segments are loaded wherever core was free,
	 * each where it fits (the 8086 kernel's xexpand()), so a baked
	 * paragraph is wrong: this thunk finds the callee's at run time,
	 * in the table of the code segments' paragraphs the kernel
	 * writes in the data segment at exec (segtab, whose offset is
	 * the header's max_ovl), and writes it into the callee's far
	 * pointer in the data segment before jumping, so every caller's
	 * thunk can share the pointer.  Fields ld fills in: the table's
	 * entry at 1, the pointer's segment word at 6, the continuation
	 * at 10 and the pointer at 15.  (The kernel's image is loaded at
	 * its linked paragraphs, so it keeps the briefer thunk86 above.)
	 */
	static unsigned char thunk86a[] = {
		0xa1, 0x00, 0x00,	/* mov ax,[segtab+2*callee's segment] */
		0x90, 0x90,		/* nop; nop: thunk86a's old length */
		0xa3, 0x00, 0x00,	/* mov [farptr+2],ax */
		0x0e,			/* push cs */
		0xb8, 0x00, 0x00,	/* mov ax,continuation */
		0x50,			/* push ax */
		0xff, 0x2e, 0x00, 0x00,	/* jmp far [farptr] */
		0xc3			/* ret */
	};
	static unsigned char epilogue[] = {
		0x8d, 0x66, 0xfc,		/* lea sp,[bp-4] */
		0x5f, 0x5e, 0x5d, 0xc3
	};
	int i, k;
	unsigned shadowoff;
	unsigned char *fc, *fe, *th;
	int *da;
	int (*fa)[2];

	fc = realmode ? farcommon86 : farcommon;
	fe = realmode ? farentry86 : farentry;
	th = !realmode ? thunk :
	    strcmp(format, "aout") == 0 ? thunk86a : thunk86;
	da = realmode ? depthat86 : depthat;
	fa = realmode ? frameat86 : frameat;
	farcommonbytes = realmode ? sizeof(farcommon86) : sizeof(farcommon);
	farentrybytes = realmode ? sizeof(farentry86) : sizeof(farentry);
	thunkbytes = th == thunk86a ? sizeof(thunk86a) :
	    th == thunk86 ? sizeof(thunk86) : sizeof(thunk);

	/*
	 * First collect every direct call that crosses.  Code placement is
	 * complete, so the opcode preceding a R_REL16 field can be checked.
	 */
	for (i = 0; i < nobj; i++) {
		unsigned n;

		loadsyms(i);
		startrels(i);
		for (n = 0; n < objs[i]->nrel; n++) {
			struct rel r;
			struct osym os;
			struct gsym *g;
			int from, op;

			nextrel(&r);
			if (r.type != R_REL16 || r.sec < 1 ||
			    r.sec > objs[i]->nsec)
				continue;
			getsym(r.sym, &os);
			if (os.sec != 0)
				continue;
			g = findg(os.name);
			if (g == NULL || g->common || g->obj < 0)
				continue;
			from = objs[i]->sec[r.sec - 1].segof;
			if (from == gseg(g))
				continue;
			op = byteat(i, r.sec - 1, r.off);
			if (!strcmp(g->name, "cret") &&
			    segs[from].type == 0 && op == 0xe9)
				continue;
			if (op != 0xe8) {
				err2("cross-segment relative reference to ",
				     g->name);
				continue;
			}
			addxcall(g, from);
		}
	}

	/*
	 * Then every address of a function outside segment 0: a function
	 * pointer is a segment-0 offset wherever it was taken, so that any
	 * call through it (all of which are in segment 0, see placement)
	 * lands on the function, through a segment-0 thunk.
	 */
	for (i = 0; i < nobj; i++) {
		unsigned n;

		loadsyms(i);
		startrels(i);
		for (n = 0; n < objs[i]->nrel; n++) {
			struct rel r;
			struct osym os;
			struct gsym *g;
			int sseg, ok;

			nextrel(&r);
			if ((r.type != R_ABS16 && r.type != R_ABS8) ||
			    r.sec < 1 || r.sec > objs[i]->nsec)
				continue;
			getsym(r.sym, &os);
			if (os.sec == -1)
				continue;
			(void)symaddr(i, &os, &sseg, &ok);
			if (!ok || sseg == 0 || segs[sseg].type != 0)
				continue;
			if (os.name[0] != '_') {
				/*
				 * A label: c1's switch tables, which are
				 * in the data segment but are the module's
				 * own code addresses.
				 */
				if (objs[i]->seg != sseg) {
					fprintf(stderr,
					    "ld: %s: refers to %s in code segment %d from elsewhere\n",
					    objs[i]->name, os.name, sseg);
					errors++;
				}
				continue;
			}
			g = os.bind ? findg(os.name) : NULL;
			if (g == NULL || g->common || g->obj < 0 ||
			    r.type != R_ABS16) {
				fprintf(stderr,
				    "ld: %s: the address of %s, which is not a global function in segment 0\n",
				    objs[i]->name, os.name);
				errors++;
				continue;
			}
			addxcall(g, 0);
		}
	}

	{
		struct gsym *g;
		int seg;

		for (seg = 0; seg < nseg; seg++)
			localcret[seg] = -1;
		g = findg("cret");
		for (i = 0; i < nobj && g != NULL && g->obj >= 0; i++) {
			unsigned n;

			loadsyms(i);
			startrels(i);
			for (n = 0; n < objs[i]->nrel; n++) {
				struct rel r;
				struct osym os;
				int from;

				nextrel(&r);
				if (r.type != R_REL16 || r.sec < 1 ||
				    r.sec > objs[i]->nsec)
					continue;
				getsym(r.sym, &os);
				if (strcmp(os.name, "cret") != 0)
					continue;
				from = objs[i]->sec[r.sec - 1].segof;
				if (from != gseg(g) && segs[from].type == 0 &&
				    localcret[from] < 0) {
					localcret[from] = 0;
				}
			}
		}
	}

	/* the most each segment's stubs can come to, spooled together */
	{
		char path[20];
		unsigned at;

		strcpy(path, "/tmp/ld.XXXXXX");
		at = 0;
		for (k = 0; k < nseg; k++) {
			unsigned n;

			n = localcret[k] >= 0 ? sizeof(epilogue) : 0;
			if (segs[k].type == 1) {
				if (nxfunc)
					n += 4 * nxfunc + 16;
				else if (!findg("_xcall_depth") &&
				    referenced("_xcall_depth"))
					n += 16;
			} else {
				for (i = 0; i < nxfunc; i++)
					if (xfuncs[i].seg == k)
						n += farentrybytes;
				for (i = 0; i < nxthunk; i++)
					if (xthunks[i].seg == k)
						n += thunkbytes;
				if (nxfunc)
					n += farcommonbytes + 16;
			}
			segs[k].tailroom = n;
			segs[k].tailfileat = at;
			at += n;
		}
		if (at) {
			tailfd = mkstemp(path);
			if (tailfd < 0) {
				fprintf(stderr, "ld: cannot create temporary file\n");
				exit(1);
			}
			if (unlink(path) < 0) {
				close(tailfd);
				fprintf(stderr, "ld: cannot remove temporary file\n");
				exit(1);
			}
		}
	}
	/*
	 * Real mode: pack the segments one after another from the load
	 * base, each at the next paragraph past its end including its
	 * stubs (tailroom bounds them), code first and the data segment
	 * last since .bss and commons, still to come, only grow it.  A
	 * 64K slot per segment, as before, wastes most of the 640K a
	 * real-mode machine has, and a process cannot fork for want of
	 * the difference.
	 */
	if (realmode) {
		long at;
		int pass;

		at = loadbase;
		for (pass = 0; pass < 2; pass++)
			for (k = 0; k < nseg; k++) {
				if ((segs[k].type == 1) != (pass == 1))
					continue;
				segs[k].load = at;
				at += (segs[k].len +
				    (long)segs[k].tailroom + 15) & ~15L;
			}
	}
	for (k = 0; k < nseg; k++)
		if (localcret[k] >= 0) {
			localcret[k] = stubappend(k, epilogue,
			    sizeof(epilogue), 1);
			stubbytes[k] += sizeof(epilogue);
		}

	/*
	 * Nothing crosses, but something (libc's setjmp) refers to the
	 * shadow stack: a depth that stays 0, and room for its one frame.
	 */
	if (nxfunc == 0 && !findg("_xcall_depth") &&
	    referenced("_xcall_depth")) {
		shadowoff = stubappend(dataseg, (unsigned char *)0, 10, 2);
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
		if (gd && gf && gd->obj >= 0 && gf->obj >= 0 &&
		    gseg(gd) == dataseg && gseg(gf) == dataseg) {
			/* the kernel's, in its u area */
			levels = XCALL_KERNEL;
			shadowoff = globaladdr(gd);
			if (globaladdr(gf) != shadowoff + 2)
				error("_xcall_frames must follow _xcall_depth");
		} else if (gd || gf) {
			error("_xcall_depth and _xcall_frames must both be defined in data");
		} else {
			/*
			 * Zeros, which the pointers written after them
			 * leave in the output: the tail starts past them.
			 */
			shadowoff = segappend(&segs[dataseg],
			    (long)(2 + 8 * XCALL_USER), 2, (int *)0);
			/* 8086 a.out: and the table of paragraphs */
			if (realmode && strcmp(format, "aout") == 0)
				segtab = segappend(&segs[dataseg],
				    (long)(2 * (nseg - 1)), 2, (int *)0);
			segs[dataseg].tailat = segs[dataseg].len;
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
			long at;

			at = stubappend(x->seg, fc, farcommonbytes, 1);
			common[x->seg] = at;
			for (k = 0; k < 4; k++)
				tailput16(x->seg, at + da[k], shadowoff);
			for (k = 0; k < 9; k++)
				tailput16(x->seg, at + fa[k][0],
				      (long)shadowoff + 2 + fa[k][1]);
			tailput16(x->seg, at + 10, levels);
			tailput16(x->seg, at + (realmode ? 55 : 52),
			    at + (realmode ? 77 : 74));
			stubbytes[x->seg] += farcommonbytes;
		}
		x->entry = stubappend(x->seg, fe, farentrybytes, 1);
		target = globaladdr(x->target);
		tailput16(x->seg, x->entry + 1, target);
		tailput16(x->seg, x->entry + (realmode ? 5 : 4),
		      common[x->seg] - (long)(x->entry + farentrybytes));
		x->ptr = stubappend(dataseg, ptr, sizeof(ptr), 2);
		sel = segvalue(x->seg);
		if (sel < 0 || sel > 0xffffL)
			error("cross-segment selector does not fit in 16 bits");
		tailput16(dataseg, x->ptr, (long)x->entry);
		tailput16(dataseg, x->ptr + 2, sel);
		stubbytes[x->seg] += farentrybytes;
	}
	for (i = 0; i < nxthunk; i++) {
		struct xthunk *t;

		t = &xthunks[i];
		t->addr = stubappend(t->seg, th, thunkbytes, 1);
		if (realmode && strcmp(format, "aout") == 0) {
			if (segtab < 0)
				error("no table of code segments for a thunk");
			tailput16(t->seg, t->addr + 1,
			    segtab + 2L * t->target->seg);
			tailput16(t->seg, t->addr + 6,
			    (long)t->target->ptr + 2);
			tailput16(t->seg, t->addr + 10,
			    (long)(t->addr + 17));
			tailput16(t->seg, t->addr + 15,
			    (long)t->target->ptr);
		} else if (realmode) {
			tailput16(t->seg, t->addr + 1, segvalue(t->seg));
			tailput16(t->seg, t->addr + 5,
			    (long)(t->addr + 12));
			tailput16(t->seg, t->addr + 10,
			    (long)t->target->ptr);
		} else {
			tailput16(t->seg, t->addr + 1, segvalue(t->seg));
			tailput16(t->seg, t->addr + 4,
			    (long)(t->addr + 10));
			tailput16(t->seg, t->addr + 8,
			    (long)t->target->ptr);
		}
		stubbytes[t->seg] += thunkbytes;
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
		fprintf(f, "segment %d %s size 0x%04lx load 0x%05lx\n", i,
			segs[i].type ? "data" : "code", segs[i].len,
			(long)segs[i].load);
	for (i = 0; i < nxfunc; i++)
		fprintf(f, "%d:0x%04x far %s (%d bytes)\n",
			xfuncs[i].seg, xfuncs[i].entry, xfuncs[i].target->name,
			farentrybytes);
	for (i = 0; i < nxthunk; i++)
		fprintf(f, "%d:0x%04x thunk %s from %d (%d bytes)\n",
			xthunks[i].seg, xthunks[i].addr,
			xthunks[i].target->target->name, xthunks[i].seg,
			thunkbytes);
	for (i = 0; i < nseg; i++)
		if (stubbytes[i])
			fprintf(f, "segment %d stubs 0x%04x bytes\n", i,
				stubbytes[i]);
	for (g = gsyms; g; g = g->next) {
		if (g->generated)
			fprintf(f, "%d:0x%04x %s\n", g->seg, g->val, g->name);
		else if (g->common && g->resolved)
			fprintf(f, "%d:0x%04x %s\n", dataseg, g->val, g->name);
		else if (!g->common && g->obj >= 0)
			fprintf(f, "%d:0x%04x %s\n", gseg(g), globaladdr(g),
				g->name);
	}
	fclose(f);
}

/*
 * Where each segment goes in the output: the stream, and the offset in it
 * of the segment's first byte.
 */
static FILE *segfile[MAXSEG];
static long segat[MAXSEG];

static FILE *create(name)
char *name;
{
	FILE *f;

	f = fopen(name, "wb");
	if (f == NULL) {
		err2("cannot create ", name);
		exit(1);
	}
	return (f);
}

/* n bytes to offset off of segment seg's place in the output */
static void putat(seg, off, p, n)
int seg;
long off;
unsigned char *p;
unsigned n;
{
	if (n == 0)
		return;
	fseek(segfile[seg], segat[seg] + off, 0);
	fwrite((char *)p, 1, n, segfile[seg]);
}

static void relocate();

/* every object's bytes and ld's own into place, and then relocated */
static void emit(relog)
FILE *relog;
{
	unsigned char buf[512];
	int i, k;

	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = objs[i];
		for (k = 0; k < ob->nsec; k++) {
			struct sec *sc;
			long n, at;
			unsigned c;

			sc = &ob->sec[k];
			if ((sc->flags & S_BSS) || !(sc->flags &
			    (S_ALLOC | S_EXEC)))
				continue;
			if (sc->pad) {
				fill(buf, sc->pad,
				    segs[sc->segof].type == 0);
				putat(sc->segof, (long)(sc->place - sc->pad), buf,
				    sc->pad);
			}
			for (n = 0, at = ob->base + sc->data; n < sc->size;
			    n += c) {
				c = sc->size - n > sizeof(buf) ?
				    sizeof(buf) : (unsigned)(sc->size - n);
				readat(ob->path, at + n, buf, c);
				putat(sc->segof, sc->place + n, buf, c);
			}
		}
	}
	for (i = 0; i < nseg; i++) {
		long at;
		unsigned c;

		if (segs[i].tailroom == 0)
			continue;
		if (lseek(tailfd, (long)segs[i].tailfileat, 0) !=
		    (long)segs[i].tailfileat) {
			err2("cannot seek temporary file for ", outname);
			exit(1);
		}
		for (at = segs[i].tailat; at < segs[i].filelen; at += c) {
			c = segs[i].filelen - at > sizeof(buf) ?
			    sizeof(buf) : (unsigned)(segs[i].filelen - at);
			if (read(tailfd, (char *)buf, c) != c) {
				err2("cannot read temporary file for ", outname);
				exit(1);
			}
			putat(i, at, buf, c);
		}
	}
	if (tailfd >= 0) {
		close(tailfd);
		tailfd = -1;
	}
	relocate(relog);
}

static void finish(f, name)
FILE *f;
char *name;
{
	if (fflush(f) != 0 || ferror(f)) {
		err2("cannot write ", name);
		errors++;
	}
	fclose(f);
}

static void writeflat(relog)
FILE *relog;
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
		segfile[i] = create(path);
		segat[i] = 0;
	}
	emit(relog);
	for (i = 0; i < nseg; i++)
		finish(segfile[i], outname);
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
		*valp = g->val;
	} else if (g->common) {
		if (!g->resolved)
			return 0;
		*segp = dataseg;
		*valp = g->val;
	} else if (g->obj >= 0 && g->sec > 0) {
		*segp = gseg(g);
		*valp = globaladdr(g);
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
long off;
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

static void writeimage(relog)
FILE *relog;
{
	FILE *f;
	int i;
	long off;
	long imgoff[MAXSEG];

	f = create(outname);
	fwrite("B286EXE\0", 1, 8, f);
	fputc(1, f);
	fputc(0, f);
	fputc(nseg & 0xff, f);
	fputc(nseg >> 8, f);
	{
		struct gsym *g;
		int e = 0, eseg = 0;

		g = findg(entryname);
		if (g && !g->common && g->obj >= 0) {
			eseg = gseg(g);
			e = globaladdr(g);
		}
		fputc(eseg & 0xff, f);
		fputc(eseg >> 8, f);
		fputc(e & 0xff, f);
		fputc(e >> 8, f);
	}
	off = 16 + 20 * nseg;
	off = (off + 511) & ~511L;
	for (i = 0; i < nseg; i++) {
		imgoff[i] = segs[i].filelen ? off : 0;
		if (segs[i].filelen)
			off = (off + segs[i].filelen + 511) & ~511L;
	}
	for (i = 0; i < nseg; i++) {
		fputc(i, f);
		fputc(0, f);
		fputc(segs[i].flags & 0xff, f);
		fputc(segs[i].flags >> 8, f);
		putlong((unsigned long)segs[i].len, f);
		putlong((unsigned long)segs[i].filelen, f);
		putlong((unsigned long)imgoff[i], f);
		putlong((unsigned long)segs[i].load, f);
	}
	for (i = 0; i < nseg; i++) {
		segfile[i] = f;
		segat[i] = imgoff[i];
	}
	emit(relog);
	writesyms(f, off);
	finish(f, outname);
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
	if (a == NULL || a->common || a->obj < 0 ||
	    b == NULL || b->common || b->obj < 0)
		return 0;
	lo = globaladdr(a);
	hi = globaladdr(b);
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
/* a program may be run, as far as the umask lets it */
static void executable(name)
char *name;
{
	int mask;

	mask = umask(0);
	(void)umask(mask);
	(void)chmod(name, 0777 & ~mask);
}

static void writeaout(relog)
FILE *relog;
{
	FILE *f;
	unsigned w[8], ov[NOVL + 1];
	unsigned len;
	long at;
	int i, ncode;
	struct gsym *g;

	ncode = nseg - 1;
	if (dataseg != ncode || ncode > USER_CSEGS) {
		error("-f aout is for at most four code segments and one data segment");
		return;
	}
	for (i = 0; i <= NOVL; i++)
		ov[i] = 0;
	for (i = 1; i < ncode; i++) {
		len = (unsigned)((segs[i].len + 1) & ~1L);
		ov[i] = len;
		if (len > ov[0])
			ov[0] = len;
	}
	/*
	 * 8086: max_ovl, which nothing reads on the 286, is where in the
	 * data segment the kernel writes the code segments' paragraphs
	 * for the thunks (thunk86a); 0 if none needs them.
	 */
	if (realmode && ncode > 1)
		ov[0] = segtab >= 0 ? (unsigned)segtab : 0;
	w[0] = ncode > 1 ? 0431 : 0411;
	w[1] = (unsigned)((segs[0].len + 1) & ~1L);
	w[2] = (unsigned)((segs[dataseg].filelen + 1) & ~1L);
	w[3] = (unsigned)segs[dataseg].len - w[2];
	if (segs[dataseg].len < (long)w[2])
		w[3] = 0;
	w[4] = 0;
	w[5] = 0;
	g = findg(entryname);
	if (g && !g->common && g->obj >= 0) {
		if (gseg(g) != 0)
			error("the entry must be in code segment 0");
		w[5] = globaladdr(g);
	}
	w[6] = fltoffset();
	w[7] = 1;			/* no relocation information */
	if (errors)
		exit(1);
	f = create(outname);
	for (i = 0; i < 8; i++)
		putword(w[i], f);
	if (ncode > 1)
		for (i = 0; i <= NOVL; i++)
			putword(ov[i], f);
	/* each segment's bytes in the file, made even */
	at = 16 + (ncode > 1 ? 2 * (NOVL + 1) : 0);
	for (i = 0; i < nseg; i++) {
		segfile[i] = f;
		segat[i] = at;
		at += (segs[i].filelen + 1) & ~1L;
	}
	for (i = 0; i < nseg; i++)
		if (segs[i].filelen & 1) {
			fseek(f, segat[i] + segs[i].filelen, 0);
			fputc(0, f);
		}
	emit(relog);
	finish(f, outname);
	if (!errors)
		executable(outname);
}

/*
 * Patch every relocation into the output.
 */
static void relocate(relog)
FILE *relog;
{
	int i;

	for (i = 0; i < nobj; i++) {
		unsigned n;

		loadsyms(i);
		startrels(i);
		for (n = 0; n < objs[i]->nrel; n++) {
			struct rel r;
			struct osym os;
			struct gsym *gx;
			struct xfunc *x;
			struct xthunk *t;
			unsigned char b[2];
			long s, p, v;
			int ok, sseg, fseg;

			nextrel(&r);
			if (r.sec < 1 || r.sec > objs[i]->nsec) {
				error("relocation has no section");
				continue;
			}
			fseg = objs[i]->sec[r.sec - 1].segof;
			getsym(r.sym, &os);
			s = symaddr(i, &os, &sseg, &ok);
			if (!ok) {
				fprintf(stderr, "ld: %s: undefined symbol %s\n",
					objs[i]->name, os.name);
				errors++;
				continue;
			}
			p = objs[i]->sec[r.sec - 1].place + r.off;
			if ((r.type == R_REL8 || r.type == R_REL16) &&
			    os.sec != -1 && sseg != fseg) {
				gx = r.type == R_REL16 ? findg(os.name) : NULL;
				x = gx ? xfuncfor(gx) : NULL;
				t = x ? xthunkfor(fseg, x) : NULL;
				if (r.type == R_REL16 &&
				    strcmp(os.name, "cret") == 0 &&
				    localcret[fseg] >= 0 &&
				    byteat(i, r.sec - 1, r.off) == 0xe9) {
					s = localcret[fseg];
					sseg = fseg;
				} else if (t) {
					s = t->addr;
					sseg = fseg;
				} else {
					fprintf(stderr,
					    "ld: %s: %s crosses a segment without a stub\n",
					    objs[i]->name, os.name);
					errors++;
					continue;
				}
			}
			/*
			 * A function's address is always a segment-0 one
			 * (buildstubs): its own, or a thunk's.
			 */
			if ((r.type == R_ABS16 || r.type == R_ABS8) &&
			    os.sec != -1 && sseg != 0 &&
			    segs[sseg].type == 0 && os.name[0] == '_') {
				gx = findg(os.name);
				x = gx ? xfuncfor(gx) : NULL;
				t = x ? xthunkfor(0, x) : NULL;
				if (t == NULL)
					continue;	/* reported already */
				s = t->addr;
				sseg = 0;
			}
			if (relog)
				fprintf(relog, "%d %ld %s\n", fseg, p,
					os.name);
			switch (r.type) {
			case R_ABS8:
				b[0] = (s + r.addend) & 0xff;
				putat(fseg, p, b, 1);
				break;
			case R_ABS16:
				put16(b, s + r.addend);
				putat(fseg, p, b, 2);
				break;
			case R_REL8:
				v = s + r.addend - (p + 1);
				if (v < -128 || v > 127)
					error("a short jump is out of range after linking");
				b[0] = v & 0xff;
				putat(fseg, p, b, 1);
				break;
			case R_REL16:
				put16(b, s + r.addend - (p + 2));
				putat(fseg, p, b, 2);
				break;
			case R_SEG16:
				v = segvalue(sseg) + r.addend;
				if (v < 0 || v > 0xffffL)
					error("segment selector relocation does not fit in 16 bits");
				put16(b, v);
				putat(fseg, p, b, 2);
				break;
			default:
				error("unknown relocation type");
			}
		}
	}
}

/* --------------------------------------------------------------- the link */

/*
 * An offset is 16 bits: a segment holds at most 64K.  An a.out's sizes
 * are words besides, so there it is a byte less.
 */
static void checksizes()
{
	long limit;
	char msg[96];
	int i;

	limit = strcmp(format, "aout") ? 0x10000L : 0xffffL;
	for (i = 0; i < nseg; i++) {
		if (segs[i].len <= limit)
			continue;
		sprintf(msg, "%s segment %d is %ld bytes, more than %ld",
		    segs[i].type == 1 ? "data" : "code", i, segs[i].len,
		    limit);
		error(msg);
	}
}

static void usage()
{
	fprintf(stderr,
	    "usage: ld [-8086] [-o out] [-f flat|image|aout] [-m map] [-T recipe] [-e entry] [-l loadbase] [-S selector-base] [-v] obj|archive...\n");
	exit(2);
}

int main(argc, argv)
int argc;
char **argv;
{
	int i, j, k;
	struct gsym *g;
	FILE *relog;
	int ninput;

	ninput = 0;
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-8086"))
			realmode = 1;
		else if (!strcmp(argv[i], "-o") && i + 1 < argc)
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
			argv[ninput++] = argv[i];
	}
	if (entryname == NULL)
		entryname = strcmp(format, "aout") ? "_start" : "start";
	sizeinputs(argv, ninput);
	/* a link with segments to cross wants its tables before the rest */
	if (recipe != NULL)
		xtables();
	for (i = 0; i < ninput; i++)
		readobj(argv[i]);
	loadarchives();
	if (nobj == 0)
		usage();
	if (selectorbase > 0xffffL || (selectorbase >= 0 &&
	    (selectorbase & 7)))
		error("-S selector base must be a 16-bit selector");
	relog = reloclog ? fopen(reloclog, "w") : NULL;
	if (reloclog && relog == NULL) {
		err2("cannot create ", reloclog);
		exit(1);
	}

	for (i = 0; i < nobj; i++)
		objs[i]->seg = modsegof(objs[i]->name);
	{
		int maxcode;

		maxcode = 0;
		for (i = 0; i < nobj; i++)
			if (objs[i]->seg > maxcode)
				maxcode = objs[i]->seg;
		for (i = 0; i <= maxcode; i++)
			newseg(0);
		dataseg = newseg(1);
	}

	/* globals first, so a common can give way to a definition */
	for (i = 0; i < nobj; i++) {
		unsigned n;

		loadsyms(i);
		for (n = 0; n < cnsym; n++) {
			struct osym os;

			getsym(n, &os);
			if (!os.bind)
				continue;
			if (os.sec == -2)
				defcommon(os.name, i, os.val, os.align);
			else if (os.sec > 0)
				defglobal(os.name, i, os.sec, os.val);
		}
	}

	/* code, then data, then bss, then commons */
	for (j = 0; j < nseg; j++) {
		if (segs[j].type != 0)
			continue;
		for (i = 0; i < nobj; i++) {
			struct obj *ob;

			ob = objs[i];
			if (ob->seg != j)
				continue;
			for (k = 0; k < ob->nsec; k++) {
				int pad;

				if (!(ob->sec[k].flags & S_EXEC))
					continue;
				if (ob->sec[k].flags & S_BSS)
					continue;
				if (j != 0 && (ob->sec[k].flags & S_ICALL)) {
					fprintf(stderr,
					    "ld: %s: calls through a pointer, so it must be in code segment 0, not %d\n",
					    ob->name, j);
					errors++;
				}
				ob->sec[k].place = segappend(&segs[j],
				    (long)ob->sec[k].size, ob->sec[k].align, &pad);
				ob->sec[k].pad = pad;
				ob->sec[k].segof = j;
			}
		}
	}
	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = objs[i];
		for (k = 0; k < ob->nsec; k++) {
			int pad;

			if (!(ob->sec[k].flags & S_ALLOC))
				continue;
			if (ob->sec[k].flags & (S_EXEC | S_BSS))
				continue;
			ob->sec[k].place = segappend(&segs[dataseg],
			    (long)ob->sec[k].size, ob->sec[k].align, &pad);
			ob->sec[k].pad = pad;
			ob->sec[k].segof = dataseg;
			segs[dataseg].flags |= ob->sec[k].flags;
		}
	}
	for (j = 0; j < nseg; j++)
		segs[j].tailat = segs[j].len;
	/*
	 * Real-mode far addresses need final segment values before stubs
	 * are made; buildstubs assigns them, packed (see there), once it
	 * knows each segment's stub room.
	 */
	if (realmode && loadbase == 0 && strcmp(format, "aout") != 0)
		error("-8086 requires a physical -l load base");
	buildstubs();
	segs[dataseg].filelen = segs[dataseg].len;
	for (i = 0; i < nobj; i++) {
		struct obj *ob;

		ob = objs[i];
		for (k = 0; k < ob->nsec; k++) {
			if (!(ob->sec[k].flags & S_BSS))
				continue;
			ob->sec[k].place = segappend(&segs[dataseg],
			    (long)ob->sec[k].size, ob->sec[k].align, (int *)0);
			ob->sec[k].segof = dataseg;
		}
	}
	for (g = gsyms; g; g = g->next) {
		if (!g->common)
			continue;
		g->val = segappend(&segs[dataseg], (long)g->val, g->align,
		    (int *)0);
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
		defgenerated("_etext", 0, (unsigned)segs[0].len);
	if (findg("_edata") == NULL)
		defgenerated("_edata", dataseg,
		    (unsigned)segs[dataseg].filelen);
	if (findg("_end") == NULL)
		defgenerated("_end", dataseg, (unsigned)segs[dataseg].len);

	if (strcmp(format, "flat"))
		checksizes();
	if (errors)
		exit(1);

	/*
	 * With -l, the segments are loaded one after another from there,
	 * each at the next 4K boundary (QEMU has been seen to misread code
	 * near the end of a segment that starts off one).
	 */
	{
		long at = loadbase;

		for (i = 0; i < nseg; i++) {
			if (!realmode)
				segs[i].load = loadbase ? at : 0;
			at += (segs[i].len + 0xfffL) & ~0xfffL;
		}
	}

	if (mapname)
		writemap();
	if (!strcmp(format, "flat"))
		writeflat(relog);
	else if (!strcmp(format, "image"))
		writeimage(relog);
	else if (!strcmp(format, "aout"))
		writeaout(relog);
	else
		usage();
	if (relog)
		fclose(relog);
	if (errors) {
		if (strcmp(format, "flat"))
			unlink(outname);
		exit(1);
	}

	if (verbose)
		for (i = 0; i < nseg; i++)
			fprintf(stderr, "ld: segment %d: %ld bytes\n", i,
				segs[i].len);
	return (0);
}
