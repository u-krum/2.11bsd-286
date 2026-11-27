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
 * segments.  A call that would cross a code segment is an error until
 * the stub generator exists (docs/OBJECT.md section 5).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXOBJ	512
#define MAXSEG	16
#define MAXSEC	8

#define S_ALLOC	1
#define S_EXEC	2
#define S_WRITE	4
#define S_BSS	8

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

static void readobj(name)
char *name;
{
	FILE *f;
	long size;
	unsigned char *buf;
	long symoff, reloff, stroff;
	int nsec, nsym, nrel, i;
	struct obj *o;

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
	if (size < 32 || memcmp(buf, "B286", 4) != 0) {
		err2("not a BSD286 object: ", name);
		return;
	}
	if (nobj == MAXOBJ) {
		error("too many objects");
		return;
	}
	o = &objs[nobj++];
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
		if (g && g->common && g->resolved) {
			*okp = 1;
			*segp = dataseg;
			return (g->addr);
		}
	}
	return (0);
}

static void put16(p, v)
unsigned char *p;
long v;
{
	p[0] = v & 0xff;
	p[1] = (v >> 8) & 0xff;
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
	for (g = gsyms; g; g = g->next) {
		if (g->common && g->resolved)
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

static void writeimage()
{
	FILE *f;
	int i;
	unsigned off;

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
	for (i = 0; i < nseg; i++) {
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
		fputc(off & 0xff, f);
		fputc((off >> 8) & 0xff, f);
		fputc((off >> 16) & 0xff, f);
		fputc(0, f);
		fputc(segs[i].load & 0xff, f);
		fputc((segs[i].load >> 8) & 0xff, f);
		fputc((segs[i].load >> 16) & 0xff, f);
		fputc(0, f);
		off += segs[i].filelen;
	}
	for (i = 0; i < nseg; i++) {
		if (segs[i].filelen)
			fwrite(segs[i].data, 1, segs[i].filelen, f);
	}
	fclose(f);
}

/* --------------------------------------------------------------- the link */

static void usage()
{
	fprintf(stderr, "usage: ld [-o out] [-f flat|image] [-m map] [-T recipe]"
			" [-e entry] [-l loadbase] [-v] obj...\n");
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
		else if (!strcmp(argv[i], "-R") && i + 1 < argc)
			reloclog = argv[++i];
		else if (!strcmp(argv[i], "-v"))
			verbose = 1;
		else if (argv[i][0] == '-')
			usage();
		else
			readobj(argv[i]);
	}
	if (nobj == 0)
		usage();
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
				fprintf(stderr,
					"ld: %s: %s crosses a segment without "
					"a stub\n", ob->name,
					ob->sym[r->sym].name);
				errors++;
				continue;
			}
			/*
			 * A near address of a function in another code
			 * segment is an offset in that segment, which the
			 * code taking it would use in its own: mov ax,_f
			 * and dw _f in code are as wrong as the call.
			 */
			if ((r->type == R_ABS16 || r->type == R_ABS8) &&
			    ob->sym[r->sym].sec != -1 && sseg != fseg &&
			    segs[sseg].type == 0 && segs[fseg].type == 0) {
				fprintf(stderr,
					"ld: %s: takes the address of %s in "
					"another code segment\n", ob->name,
					ob->sym[r->sym].name);
				errors++;
				continue;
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
				v = sseg;
				put16(segs[fseg].data + p, v);
				break;
			default:
				error("unknown relocation type");
			}
		}
	}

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
	else
		usage();

	if (verbose)
		for (i = 0; i < nseg; i++)
			fprintf(stderr, "ld: segment %d: %u bytes\n", i,
				segs[i].len);
	return (0);
}
