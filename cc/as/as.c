/*
 * as.c -- the 286 assembler: input, macros, statements, expressions.
 *
 * The assembly language is the nasm subset of docs/ABI.md section 7,
 * plus the macros and directives the runtime in cc/lib286 and the test
 * loader in tools/run286 use.  The output is docs/OBJECT.md.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "as.h"

struct sect sects[MAXSEC];
int nsec;
int cursec;
struct sym *syms;
FILE *relfile;
long nreloc;
int pass;
int emitting;
long orgbase;
int binmode;
int cpulevel = 2;
int forcecpu8086;
int msicall;
int errors;
char *filename;
int lineno;
char lastglobal[256];
unsigned char *relaxed;
long curline;
char *outname;
long nlines;
long sectbase[MAXSEC];		/* bin mode: where each section starts */

static char *outformat = "obj";

static char *xrealloc(p, n)
char *p;
unsigned n;
{
	if ((p = realloc(p, n)) == NULL) {
		fprintf(stderr, "as: out of memory\n");
		exit(1);
	}
	return (p);
}

char *xmalloc(n)
unsigned n;
{
	return (xrealloc(NULL, n));
}

char *savestr(s)
char *s;
{
	char *p;

	p = xmalloc(strlen(s) + 1);
	strcpy(p, s);
	return (p);
}

char *xstrcat(a, b)
char *a, *b;
{
	char *p;

	p = xmalloc(strlen(a) + strlen(b) + 1);
	strcpy(p, a);
	strcat(p, b);
	return (p);
}

/* tolower() of a capital only: 2.11BSD's shifts whatever it is given */
int lowerc(c)
int c;
{
	return (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
}

int quiet;			/* layout passes say nothing; the last one does */

void error(s)
char *s;
{
	if (quiet) {
		errors++;
		return;
	}
	if (filename)
		fprintf(stderr, "%s:%d: %s\n", filename, lineno, s);
	else
		fprintf(stderr, "as: %s\n", s);
	errors++;
}

static void errnum(s, n)
char *s;
long n;
{
	char buf[200];

	sprintf(buf, "%s%ld", s, n);
	error(buf);
}

/* ---------------------------------------------------------- temporary files */

/* a file for the assembly's own use, gone when it ends */
FILE *tmpopen()
{
	char name[32];
	FILE *f;
	int fd;

	strcpy(name, "/tmp/asXXXXXX");
	if ((fd = mkstemp(name)) < 0 || (f = fdopen(fd, "w+")) == NULL) {
		fprintf(stderr, "as: cannot create a temporary file\n");
		exit(1);
	}
	unlink(name);
	return (f);
}

static void tmpcheck(f)
FILE *f;
{
	if (fflush(f) == EOF || ferror(f)) {
		fprintf(stderr, "as: cannot write a temporary file\n");
		exit(1);
	}
}

/* section s's bytes, to f */
void copysect(s, f)
struct sect *s;
FILE *f;
{
	long n;

	if (s->tmp == NULL)
		return;
	tmpcheck(s->tmp);
	rewind(s->tmp);
	for (n = 0; n < s->len; n++)
		putc(getc(s->tmp), f);
}

/* ---------------------------------------------------------------- sections */

struct sect *getsect(name)
char *name;
{
	int i;
	struct sect *s;

	for (i = 0; i < nsec; i++)
		if (strcmp(sects[i].name, name) == 0)
			return (&sects[i]);
	if (nsec == MAXSEC) {
		error("too many sections");
		return (&sects[0]);
	}
	s = &sects[nsec++];
	s->name = savestr(name);
	s->flags = S_ALLOC;
	if (strstr(name, ".text")) {
		s->flags |= S_EXEC;
		s->align = 16;		/* nasm's default, so images match */
	} else if (strstr(name, ".bss")) {
		s->flags |= S_WRITE | S_BSS;
		s->align = 4;
	} else {
		s->flags |= S_WRITE;
		s->align = 4;
	}
	s->len = 0;
	s->tmp = NULL;
	return (s);
}

void setsect(i)
int i;
{
	cursec = i;
}

long here()
{
	return (sects[cursec].len);
}

void outb(b)
int b;
{
	struct sect *s;

	s = &sects[cursec];
	if (emitting && !(s->flags & S_BSS)) {
		if (s->tmp == NULL)
			s->tmp = tmpopen();
		putc(b & 0xff, s->tmp);
	}
	s->len++;
}

void outw(w)
int w;
{
	outb(w & 0xff);
	outb((w >> 8) & 0xff);
}

void outbuf(p, n)
unsigned char *p;
long n;
{
	long i;

	for (i = 0; i < n; i++)
		outb(p[i]);
}

void pad(n, fill)
long n;
int fill;
{
	while (n-- > 0)
		outb(fill);
}

void addreloc(sec, off, type, sym, addend)
int sec, type;
long off, addend;
struct sym *sym;
{
	struct reloc r;

	if (!emitting)
		return;
	if (relfile == NULL)
		relfile = tmpopen();
	r.off = off;
	r.sec = sec;
	r.type = type;
	r.sym = sym;
	r.addend = addend;
	fwrite((char *)&r, sizeof(r), 1, relfile);
	nreloc++;
}

/* ----------------------------------------------------------------- symbols */

static char namebuf[512];

/* a name beginning with '.' is local to the last ordinary label (nasm) */
static char *fixname(n)
char *n;
{
	if (n[0] != '.')
		return (n);
	if (strlen(lastglobal) + strlen(n) + 1 >= sizeof(namebuf)) {
		error("name too long");
		return (n);
	}
	strcpy(namebuf, lastglobal);
	strcat(namebuf, n);
	return (namebuf);
}

#define	NHASH	128

static struct sym *symhash[NHASH];

static int hashof(n)
char *n;
{
	unsigned h;

	for (h = 0; *n; n++)
		h = h * 31 + (unsigned char)*n;
	return (h % NHASH);
}

static struct sym *newsym(n)
char *n;
{
	struct sym *s;
	int h;

	/* the name follows the symbol: one allocation, not two */
	s = (struct sym *)xmalloc(sizeof(*s) + strlen(n) + 1);
	s->name = (char *)(s + 1);
	strcpy(s->name, n);
	s->next = syms;
	h = hashof(n);
	s->hnext = symhash[h];
	symhash[h] = s;
	s->sec = -1;
	s->value = 0;
	s->global = 0;
	s->common = 0;
	s->align = 1;
	s->everdef = 0;
	s->defpass = -2;
	s->idx = -1;
	syms = s;
	return (s);
}

struct sym *lookup(n)
char *n;
{
	struct sym *s;
	char *f;

	f = fixname(n);
	for (s = symhash[hashof(f)]; s; s = s->hnext)
		if (strcmp(s->name, f) == 0)
			return (s);
	return (NULL);
}

struct sym *refsym(n)
char *n;
{
	struct sym *s;

	s = lookup(n);
	if (s == NULL)
		s = newsym(fixname(n));
	return (s);
}

static int known(s)
struct sym *s;
{
	return (s->everdef);
}

/* define a label here, in the current section */
static void deflabel(n)
char *n;
{
	struct sym *s;
	char *f;

	f = fixname(n);
	s = lookup(f);
	if (s == NULL)
		s = newsym(f);
	else if (s->defpass == pass) {
		error(xstrcat("redefined label ", f));
		return;
	}
	s->sec = cursec;
	s->value = here();
	s->defpass = pass;
	s->everdef = 1;
	s->common = 0;
	if (n[0] != '.' && strlen(f) < sizeof(lastglobal))
		strcpy(lastglobal, f);
}

/* a symbol's value as it goes into an expression */
static long symval(s)
struct sym *s;
{
	if (binmode && s->sec >= 0)
		return (sectbase[s->sec] + s->value);
	return (s->value);
}

/* ------------------------------------------------------------- expressions */

static char *skipws(p)
char *p;
{
	while (*p == ' ' || *p == '\t')
		p++;
	return (p);
}

static int isid(c)
int c;
{
	return (isalnum(c) || c == '_' || c == '.');
}

static int isidstart(c)
int c;
{
	return (isalpha(c) || c == '_' || c == '.');
}

static struct expr econst(v)
long v;
{
	struct expr e;

	e.ok = 1;
	e.val = v;
	e.sym = NULL;
	e.seg = 0;
	return (e);
}

static struct expr ebad()
{
	struct expr e;

	e.ok = 0;
	e.val = 0;
	e.sym = NULL;
	e.seg = 0;
	return (e);
}

/* combine two terms; only one may be relocatable, and only + and - keep it */
static struct expr ecomb(op, a, b)
int op;
struct expr a, b;
{
	struct expr r;

	r = econst(0L);
	r.ok = a.ok && b.ok;
	r.seg = a.seg || b.seg;
	if (!r.ok)
		return (ebad());
	if (a.sym && b.sym) {
		if (op == '-' && a.sym->sec == b.sym->sec && known(a.sym) &&
		    known(b.sym)) {
			r.val = (a.val + symval(a.sym)) - (b.val + symval(b.sym));
			r.sym = NULL;
			return (r);
		}
		error("expression has two symbols");
		return (ebad());
	}
	if (a.sym) {
		r.sym = a.sym;
		switch (op) {
		case '+': r.val = a.val + b.val; break;
		case '-': r.val = a.val - b.val; break;
		case '*': r.val = a.val * b.val; break;
		case '/':
			if (b.val == 0) return (ebad());
			r.val = a.val / b.val; break;
		case '%':
			if (b.val == 0) return (ebad());
			r.val = a.val % b.val; break;
		case '<': r.val = a.val << b.val; break;
		case '>': r.val = a.val >> b.val; break;
		case '&': r.val = a.val & b.val; break;
		case '|': r.val = a.val | b.val; break;
		case '^': r.val = a.val ^ b.val; break;
		default: return (ebad());
		}
		return (r);
	}
	if (b.sym) {
		r.sym = b.sym;
		switch (op) {
		case '+': r.val = a.val + b.val; break;
		case '*': r.val = a.val * b.val; break;
		default: return (ebad());
		}
		return (r);
	}
	r.val = a.val;
	switch (op) {
	case '+': r.val = a.val + b.val; break;
	case '-': r.val = a.val - b.val; break;
	case '*': r.val = a.val * b.val; break;
	case '/':
		if (b.val == 0) return (ebad());
		r.val = a.val / b.val; break;
	case '%':
		if (b.val == 0) return (ebad());
		r.val = a.val % b.val; break;
	case '<': r.val = a.val << b.val; break;
	case '>': r.val = a.val >> b.val; break;
	case '&': r.val = a.val & b.val; break;
	case '|': r.val = a.val | b.val; break;
	case '^': r.val = a.val ^ b.val; break;
	default: return (ebad());
	}
	return (r);
}

static struct expr e_or();
static struct expr e_un();

/* is the next token a register name, so not part of the expression? */
static int nextisreg(p)
char *p;
{
	char n[16];
	int i;

	p = skipws(p);
	i = 0;
	while (isid((unsigned char)*p) && i < 15)
		n[i++] = *p++;
	n[i] = 0;
	return (isregister(n));
}

static struct expr e_prim(pp)
char **pp;
{
	char *p, *s;
	struct expr e;
	long v;
	int base, d;

	p = skipws(*pp);
	if (*p == '(') {
		p++;
		e = e_or(&p);
		p = skipws(p);
		if (*p == ')')
			p++;
		else
			e = ebad();
		*pp = p;
		return (e);
	}
	if (*p == '\'') {
		p++;
		v = 0;
		if (*p == '\\') {
			p++;
			switch (*p) {
			case 'n': v = '\n'; break;
			case 't': v = '\t'; break;
			case 'r': v = '\r'; break;
			case '0': v = 0; break;
			case '\\': v = '\\'; break;
			case '\'': v = '\''; break;
			case 'b': v = '\b'; break;
			case 'f': v = '\f'; break;
			default: v = *p; break;
			}
			p++;
		} else
			v = (unsigned char)*p++;
		if (*p == '\'')
			p++;
		*pp = p;
		return (econst(v));
	}
	if (*p == '$') {
		if (p[1] == '$') {
			v = binmode ? sectbase[cursec] : 0;
			p += 2;
		} else {
			v = here() + (binmode ? sectbase[cursec] : 0);
			p++;
		}
		*pp = p;
		return (econst(v));
	}
	if (isdigit((unsigned char)*p)) {
		v = 0;
		if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
			p += 2;
			while (isxdigit((unsigned char)*p)) {
				d = isdigit((unsigned char)*p) ? *p - '0' :
				    (lowerc((unsigned char)*p) - 'a' + 10);
				v = v * 16 + d;
				p++;
			}
		} else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) {
			p += 2;
			while (*p == '0' || *p == '1')
				v = (v << 1) + (*p++ - '0');
		} else {
			base = 10;
			if (p[0] == '0' && isdigit((unsigned char)p[1])) {
				base = 8;
				p++;
			}
			while (isdigit((unsigned char)*p)) {
				d = *p - '0';
				if (d >= base)
					break;
				v = v * base + d;
				p++;
			}
		}
		*pp = p;
		return (econst(v));
	}
	if (!strncmp(p, "seg", 3) && !isid((unsigned char)p[3])) {
		p = skipws(p + 3);
		e = e_un(&p);
		if (!e.ok || !e.sym) {
			error("seg requires a symbol");
			e = ebad();
		} else
			e.seg = 1;
		*pp = p;
		return (e);
	}
	if (isidstart((unsigned char)*p)) {
		s = p;
		while (isid((unsigned char)*p))
			p++;
		{
			char save;

			save = *p;
			*p = 0;
			e = econst(0L);
			e.sym = refsym(s);
			if (e.sym->everdef && e.sym->sec == -3) {
				e.val = e.sym->value;
				e.sym = NULL;
			}
			*p = save;
		}
		*pp = p;
		return (e);
	}
	*pp = p;
	return (ebad());
}

static struct expr e_un(pp)
char **pp;
{
	char *p;
	int op;
	struct expr e;

	p = skipws(*pp);
	op = 0;
	if (*p == '-' || *p == '+' || *p == '~')
		op = *p++;
	e = e_prim(&p);
	if (!e.ok)
		return (e);
	switch (op) {
	case '-':
		if (e.sym)
			return (ebad());
		e.val = -e.val;
		break;
	case '~':
		if (e.sym)
			return (ebad());
		e.val = ~e.val;
		break;
	}
	*pp = p;
	return (e);
}

static struct expr e_mul(pp)
char **pp;
{
	char *p;
	struct expr a, b;
	int op;

	p = skipws(*pp);
	a = e_un(&p);
	for (;;) {
		p = skipws(p);
		if (*p != '*' && *p != '/' && *p != '%')
			break;
		op = *p++;
		b = e_un(&p);
		a = ecomb(op, a, b);
	}
	*pp = p;
	return (a);
}

static struct expr e_add(pp)
char **pp;
{
	char *p;
	struct expr a, b;
	int op;

	p = skipws(*pp);
	a = e_mul(&p);
	for (;;) {
		p = skipws(p);
		if (*p != '+' && *p != '-')
			break;
		if (nextisreg(p + 1))
			break;		/* [bx+si]: the register is not a term */
		op = *p++;
		b = e_mul(&p);
		a = ecomb(op, a, b);
	}
	*pp = p;
	return (a);
}

static struct expr e_shift(pp)
char **pp;
{
	char *p;
	struct expr a, b;

	p = skipws(*pp);
	a = e_add(&p);
	for (;;) {
		p = skipws(p);
		if (p[0] == '<' && p[1] == '<') {
			p += 2;
			b = e_add(&p);
			a = ecomb('<', a, b);
		} else if (p[0] == '>' && p[1] == '>') {
			p += 2;
			b = e_add(&p);
			a = ecomb('>', a, b);
		} else
			break;
	}
	*pp = p;
	return (a);
}

static struct expr e_and(pp)
char **pp;
{
	char *p;
	struct expr a, b;

	p = skipws(*pp);
	a = e_shift(&p);
	for (;;) {
		p = skipws(p);
		if (*p != '&')
			break;
		p++;
		b = e_shift(&p);
		a = ecomb('&', a, b);
	}
	*pp = p;
	return (a);
}

static struct expr e_xor(pp)
char **pp;
{
	char *p;
	struct expr a, b;

	p = skipws(*pp);
	a = e_and(&p);
	for (;;) {
		p = skipws(p);
		if (*p != '^')
			break;
		p++;
		b = e_and(&p);
		a = ecomb('^', a, b);
	}
	*pp = p;
	return (a);
}

static struct expr e_or(pp)
char **pp;
{
	char *p;
	struct expr a, b;

	p = skipws(*pp);
	a = e_xor(&p);
	for (;;) {
		p = skipws(p);
		if (*p != '|')
			break;
		p++;
		b = e_xor(&p);
		a = ecomb('|', a, b);
	}
	*pp = p;
	return (a);
}

struct expr evalexpr(pp)
char **pp;
{
	return (e_or(pp));
}

/* ------------------------------------------------------------- the macros */

struct macro {
	struct macro *next;
	char *name;
	int nargs;
	char **body;
	int nbody;
};

struct define {
	struct define *next;
	char *name;
	char *text;
};

static struct macro *macros;
static struct define *defines;
static FILE *linefile;	/* a line: its number, two bytes; text; newline */
static int srcline;

static void emitline(s)
char *s;
{
	if (linefile == NULL)
		linefile = tmpopen();
	putc(srcline & 0xff, linefile);
	putc((srcline >> 8) & 0xff, linefile);
	fputs(s, linefile);
	putc('\n', linefile);
	nlines++;
}

/*
 * The next line of f without its newline, in a buffer that the next call
 * reuses; NULL at the end.
 */
static char *getrawline(f)
FILE *f;
{
	static char *buf;
	static unsigned cap;
	unsigned n;
	int c;

	n = 0;
	while ((c = getc(f)) != EOF && c != '\n') {
		if (n + 2 > cap) {
			cap = cap ? cap * 2 : 128;
			buf = buf ? xrealloc(buf, cap) : xmalloc(cap);
		}
		buf[n++] = c;
	}
	if (c == EOF && n == 0)
		return (NULL);
	if (cap == 0)
		buf = xmalloc(cap = 128);
	buf[n] = 0;
	return (buf);
}

/* the next expanded line, and its source line number into lineno */
static char *nextline()
{
	int lo, hi;

	lo = getc(linefile);
	hi = getc(linefile);
	lineno = lo | hi << 8;
	return (getrawline(linefile));
}

static struct macro *findmacro(n)
char *n;
{
	struct macro *m;

	for (m = macros; m; m = m->next)
		if (strcmp(m->name, n) == 0)
			return (m);
	return (NULL);
}

static struct define *finddefine(n)
char *n;
{
	struct define *d;

	for (d = defines; d; d = d->next)
		if (strcmp(d->name, n) == 0)
			return (d);
	return (NULL);
}

static void setdefine(n, t)
char *n, *t;
{
	struct define *d;

	d = finddefine(n);
	if (d == NULL) {
		d = (struct define *)xmalloc(sizeof(*d));
		d->next = defines;
		d->name = savestr(n);
		defines = d;
	} else
		free(d->text);
	d->text = savestr(t);
}

/*
 * Replace object-like macros (%define) in a line, outside quotes, until
 * nothing changes.  Only the runtime uses this, for constants.
 */
static char *applydefines(s)
char *s;
{
	char *buf, *p, *q, *start, *end, *prev;
	struct define *d;
	int depth, changed;
	long cap, n;

	if (defines == NULL)
		return (savestr(s));
	cap = strlen(s) + 64;
	buf = xmalloc((unsigned)cap);
	prev = NULL;
	for (depth = 0; depth < 32; depth++) {
		changed = 0;
		p = s;
		q = buf;
		end = buf + cap;
		while (*p) {
			if (*p == '"' || *p == '\'') {
				int c;

				c = *p;
				if (q + 1 < end)
					*q++ = *p;
				p++;
				while (*p && *p != c) {
					if (q < end)
						*q++ = *p;
					p++;
				}
				if (*p && q < end)
					*q++ = *p++;
				continue;
			}
			if (isidstart((unsigned char)*p)) {
				char save, *name;

				start = p;
				while (isid((unsigned char)*p))
					p++;
				save = *p;
				*p = 0;
				name = start;
				d = finddefine(name);
				*p = save;
				if (d) {
					char *t;

					for (t = d->text; *t; t++) {
						if (q < end)
							*q++ = *t;
					}
					changed = 1;
					continue;
				}
				while (start < p) {
					if (q < end)
						*q++ = *start;
					start++;
				}
				continue;
			}
			if (q < end)
				*q++ = *p;
			p++;
		}
		*q = 0;
		s = savestr(buf);
		if (prev)
			free(prev);
		prev = s;
		if (!changed)
			break;
		n = strlen(buf);
		if (n + 64 > cap)
			cap = n + 64;
	}
	free(buf);
	return (prev);
}

/* split "name:  rest" or "name:" into label and rest */
static void splitlabel(line, label, rest, restlen)
char *line, *label, *rest;
int restlen;
{
	char *p;
	int n;

	p = skipws(line);
	n = 0;
	label[0] = 0;
	if (!isidstart((unsigned char)*p)) {
		strncpy(rest, line, restlen - 1);
		rest[restlen-1] = 0;
		return;
	}
	while (isid((unsigned char)*p) && n < 250)
		label[n++] = *p++;
	label[n] = 0;
	if (*p != ':') {
		label[0] = 0;
		strncpy(rest, line, restlen - 1);
		rest[restlen-1] = 0;
		return;
	}
	p++;
	while (*p == ' ' || *p == '\t')
		p++;
	strncpy(rest, p, restlen - 1);
	rest[restlen-1] = 0;
}

static void expand();

/* split macro arguments on top-level commas */
static int splitargs(s, argp, max)
char *s, **argp;
int max;
{
	int n, depth, c;
	char *p, *start;

	n = 0;
	depth = 0;
	start = p = skipws(s);
	if (*p == 0)
		return (0);
	for (;;) {
		if (*p == 0 || (*p == ',' && depth == 0)) {
			if (n < max) {
				char *a;
				int len;

				len = p - start;
				while (len > 0 && (start[len-1] == ' ' ||
						   start[len-1] == '\t'))
					len--;
				a = xmalloc(len + 1);
				strncpy(a, start, len);
				a[len] = 0;
				argp[n++] = a;
			}
			if (*p == 0)
				break;
			p++;
			start = skipws(p);
			continue;
		}
		if (*p == '[' || *p == '(')
			depth++;
		else if (*p == ']' || *p == ')')
			depth--;
		else if (*p == '"' || *p == '\'') {
			c = *p++;
			while (*p && *p != c)
				p++;
		}
		if (*p)
			p++;
	}
	return (n);
}

/* substitute %1..%9 in a macro body line */
static char *substargs(s, args, nargs)
char *s;
char **args;
int nargs;
{
	char *buf, *p, *q;
	long cap;
	int i;

	cap = strlen(s) + 1;
	for (i = 0; i < nargs; i++)
		cap += strlen(args[i]) * (strlen(s) + 1);
	buf = xmalloc((unsigned)cap);
	p = s;
	q = buf;
	while (*p) {
		if (*p == '%' && isdigit((unsigned char)p[1])) {
			int n;

			n = p[1] - '0';
			p += 2;
			if (n >= 1 && n <= nargs) {
				char *a;

				for (a = args[n-1]; *a; a++)
					*q++ = *a;
			}
			continue;
		}
		*q++ = *p++;
	}
	*q = 0;
	return (buf);
}

/* emit "label:" */
static void emitlabel(label)
char *label;
{
	char *l;

	l = xmalloc(strlen(label) + 2);
	sprintf(l, "%s:", label);
	emitline(l);
	free(l);
}

static void expand(line, depth)
char *line;
int depth;
{
	char label[256], *rest, *p, *name, save, *joined, *a;
	struct macro *m;
	char *args[16];
	int nargs, i;

	if (depth > 32) {
		error("macro expansion too deep");
		return;
	}
	rest = xmalloc(strlen(line) + 1);
	splitlabel(line, label, rest, strlen(line) + 1);
	p = skipws(rest);
	if (*p == 0) {
		if (label[0])
			emitlabel(label);
		free(rest);
		return;
	}
	name = p;
	while (isid((unsigned char)*p))
		p++;
	save = *p;
	*p = 0;
	m = findmacro(name);
	*p = save;
	if (m == NULL) {
		a = applydefines(rest);
		joined = xmalloc(strlen(label) + strlen(a) + 8);
		if (label[0])
			sprintf(joined, "%s: %s", label, a);
		else
			strcpy(joined, a);
		emitline(joined);
		free(joined);
		free(a);
		free(rest);
		return;
	}
	nargs = splitargs(p, args, 16);
	if (nargs != m->nargs)
		errnum("macro arguments: expected ", (long)m->nargs);
	for (i = 0; i < m->nbody; i++) {
		char *b;

		b = substargs(m->body[i], args, nargs);
		if (i == 0 && label[0]) {
			joined = xmalloc(strlen(label) + strlen(b) + 8);
			sprintf(joined, "%s: %s", label, b);
			expand(joined, depth + 1);
			free(joined);
		} else
			expand(b, depth + 1);
		free(b);
	}
	if (m->nbody == 0 && label[0])
		emitlabel(label);
	for (i = 0; i < nargs; i++)
		free(args[i]);
	free(rest);
}

/* ------------------------------------------------------------- statements */

static void do_data();

static char *getword(p, w)
char *p, *w;
{
	p = skipws(p);
	while (*p && *p != ' ' && *p != '\t' && *p != ',')
		*w++ = *p++;
	*w = 0;
	return (p);
}

static long constexpr(p)
char *p;
{
	struct expr e;
	long v;

	e = evalexpr(&p);
	if (!e.ok || e.sym) {
		error("constant expression required");
		v = 0;
	} else
		v = e.val;
	return (v);
}

/* one db/dw/dd item list */
static void do_data(mnem, text)
char *mnem, *text;
{
	char *p;
	int size;

	size = mnem[1] == 'b' ? 1 : mnem[1] == 'w' ? 2 : 4;
	p = text;
	for (;;) {
		p = skipws(p);
		if (*p == '"' || *p == '\'') {
			int q;

			q = *p++;
			while (*p && *p != q) {
				int v;

				v = (unsigned char)*p++;
				if (v == '\\' && *p) {
					v = *p++;
					if (v == 'n') v = '\n';
					else if (v == 't') v = '\t';
					else if (v == 'r') v = '\r';
					else if (v == '0') v = 0;
				}
				if (size != 1) {
					error("a string in dw or dd is not supported");
					break;
				}
				outb(v);
			}
			if (*p == q)
				p++;
		} else {
			struct expr e;
			long off;

			off = here();
			e = evalexpr(&p);
			if (!e.ok) {
				error("bad expression");
				e = econst(0L);
			}
			if (e.sym) {
				if (e.seg && binmode) {
					error("a segment expression is not available in bin output");
					e.sym = NULL;
				} else if (binmode) {
					if (!known(e.sym)) {
						if (emitting)
							error("undefined symbol in bin output");
						e.val = 0;
					} else
						e.val += symval(e.sym);
					e.sym = NULL;
				} else if (size == 1) {
					error("a byte of a label is not relocatable");
					e.sym = NULL;
				} else {
					addreloc(cursec, off, e.seg ?
						 R_SEG16 : R_ABS16, e.sym, e.val);
					e.val = 0;
				}
			}
			if (size == 1)
				outb(e.val & 0xff);
			else if (size == 2)
				outw(e.val & 0xffff);
			else {
				outw(e.val & 0xffff);
				outw((e.val >> 16) & 0xffff);
			}
		}
		p = skipws(p);
		if (*p != ',')
			break;
		p++;
	}
}

static void statement();

static void do_statement(line)
char *line;
{
	char *rest;

	rest = xmalloc(strlen(line) + 1);
	statement(line, rest);
	free(rest);
}

static void statement(line, rest)
char *line, *rest;
{
	char *p, *m, mnem[256], low[64];
	int i;
	struct sym *s;

	splitlabel(line, mnem, rest, strlen(line) + 1);
	if (mnem[0] != 0) {
		deflabel(mnem);
		p = rest;
	} else
		p = line;
	p = skipws(p);
	if (*p == 0)
		return;
	p = getword(p, mnem);
	/* the mnemonic is case-insensitive, a symbol is not: keep both */
	for (i = 0; mnem[i] && i < 60; i++)
		low[i] = lowerc((unsigned char)mnem[i]);
	low[i] = 0;

	{
		char *q, w2[64];

		q = getword(p, w2);
		for (i = 0; w2[i]; i++)
			w2[i] = lowerc((unsigned char)w2[i]);
		if (strcmp(w2, "equ") == 0) {
			struct expr e;

			e = evalexpr(&q);
			s = lookup(mnem);
			if (s == NULL)
				s = newsym(fixname(mnem));
			else if (s->defpass == pass) {
				error(xstrcat("redefined symbol ", mnem));
				return;
			}
			if (e.sym) {
				error("equ of a label is not supported");
				e.val = 0;
			}
			s->sec = -3;
			s->value = e.val;
			s->defpass = pass;
			s->everdef = 1;
			return;
		}
	}

	m = low;
	if (strcmp(m, "section") == 0) {
		char w[64];

		p = getword(p, w);
		setsect((int)(getsect(w) - sects));
		return;
	}
	if (strcmp(m, "global") == 0 || strcmp(m, "public") == 0) {
		char w[256];

		for (;;) {
			p = getword(p, w);
			if (w[0] == 0)
				break;
			s = lookup(w);
			if (s == NULL)
				s = newsym(fixname(w));
			s->global = 1;
			p = skipws(p);
			if (*p != ',')
				break;
			p++;
		}
		return;
	}
	if (strcmp(m, "extern") == 0) {
		char w[256];

		for (;;) {
			p = getword(p, w);
			if (w[0] == 0)
				break;
			s = lookup(w);
			if (s == NULL)
				s = newsym(fixname(w));
			s->global = 1;
			p = skipws(p);
			if (*p != ',')
				break;
			p++;
		}
		return;
	}
	if (strcmp(m, "common") == 0) {
		char w[256];
		struct expr e;

		p = getword(p, w);
		s = lookup(w);
		if (s == NULL)
			s = newsym(fixname(w));
		p = skipws(p);
		e = evalexpr(&p);
		s->sec = -2;
		s->common = 1;
		s->global = 1;
		s->value = e.ok && !e.sym ? e.val : 0;
		s->align = s->value >= 2 ? 2 : 1;
		p = skipws(p);
		if (*p == ':') {
			p++;
			s->align = (int)constexpr(p);
		}
		return;
	}
	if (strcmp(m, "align") == 0) {
		long n, fill;
		char w[64], w2[64];

		n = constexpr(p);
		fill = (sects[cursec].flags & S_EXEC) ? 0x90 : 0;
		p = skipws(p);
		while (*p && *p != ',')
			p++;
		if (*p == ',') {
			char *q;

			p = skipws(getword(skipws(p + 1), w));
			if (strcmp(w, "db") == 0 || strcmp(w, "dw") == 0) {
				q = skipws(p);
				p = getword(q, w2);
				fill = constexpr(q);
			}
		}
		if (n >= 1 && (n & (n - 1)) == 0) {
			if ((int)n > sects[cursec].align)
				sects[cursec].align = (int)n;
			if (n > 1)
				pad((n - (here() % n)) % n, (int)fill);
		} else
			error("align needs a power of two");
		return;
	}
	if (strncmp(m, "res", 3) == 0) {
		long n;

		n = constexpr(p);
		if (m[3] == 'w')
			n *= 2;
		else if (m[3] == 'd')
			n *= 4;
		pad(n, 0);
		return;
	}
	if (strcmp(m, "times") == 0) {
		long n, i;
		char *restp;
		struct expr e;

		e = evalexpr(&p);
		n = e.ok && !e.sym ? e.val : 0;
		restp = skipws(p);
		for (i = 0; i < n; i++)
			do_statement(restp);
		return;
	}
	if (strcmp(m, "org") == 0) {
		if (!binmode)
			error("org is only for -f bin");
		orgbase = constexpr(p);
		return;
	}
	if (strcmp(m, "cpu") == 0 || strcmp(m, "bits") == 0) {
		char w[64];

		getword(p, w);
		if (strcmp(m, "bits") == 0 && strcmp(w, "16") != 0)
			error("only bits 16 is supported");
		if (strcmp(m, "cpu") == 0 && !forcecpu8086) {
			if (strcmp(w, "8086") == 0)
				cpulevel = 0;
			else if (strcmp(w, "186") == 0)
				cpulevel = 1;
			else if (strcmp(w, "286") == 0)
				cpulevel = 2;
			else
				error("cpu must be 8086, 186 or 286");
		}
		return;
	}
	if (strcmp(m, "db") == 0 || strcmp(m, "dw") == 0 ||
	    strcmp(m, "dd") == 0) {
		do_data(m, p);
		return;
	}
	insn(m, p);
}

/* reset the section offsets and the local-label context for a pass */
static void resetpass()
{
	int i;

	for (i = 0; i < nsec; i++)
		sects[i].len = 0;
	cursec = 0;
	lastglobal[0] = 0;
}

/* bin mode: sections follow one another from org */
static void setbases()
{
	int i;

	sectbase[0] = orgbase;
	for (i = 1; i < nsec; i++) {
		long base, a;

		base = sectbase[i-1] + sects[i-1].len;
		a = sects[i].align;
		if (a > 1)
			base = (base + a - 1) & ~(a - 1);
		sectbase[i] = base;
	}
}

static void runpass(p)
int p;
{
	long i;

	pass = p;
	quiet = 1;
	rewind(linefile);
	for (i = 0; i < nlines; i++) {
		curline = i;
		do_statement(nextline());
	}
	if (binmode)
		setbases();
}

static int converged()
{
	static long last[MAXSEC];
	static int first = 1;
	int i, same;

	same = first ? 0 : 1;
	for (i = 0; i < nsec; i++)
		if (last[i] != sects[i].len)
			same = 0;
	for (i = 0; i < nsec; i++)
		last[i] = sects[i].len;
	first = 0;
	return (same);
}

/* -------------------------------------------------------------- the input */

/* cut a comment and trailing blanks from a line, in place */
static void stripcomment(line)
char *line;
{
	char *q, *s;
	int n;

	for (q = line; *q; q++) {
		if (*q == ';')
			break;
		if (*q == '"' || *q == '\'') {
			s = q++;
			while (*q && *q != *s)
				q++;
			if (!*q)
				break;
		}
	}
	*q = 0;
	n = strlen(line);
	while (n > 0 && (line[n-1] == ' ' || line[n-1] == '\t'))
		line[--n] = 0;
}

static void preprocess(in)
FILE *in;
{
	char *line, *q, *s;
	struct macro *m;
	char w1[256], w2[256];
	int n;

	lineno = 0;
	while ((line = getrawline(in)) != NULL) {
		lineno++;
		srcline = lineno;
		stripcomment(line);

		if (strncmp(skipws(line), "%macro", 6) == 0) {
			q = getword(skipws(line) + 6, w1);
			getword(q, w2);
			m = (struct macro *)xmalloc(sizeof(*m));
			m->name = savestr(w1);
			m->nargs = atoi(w2);
			m->body = NULL;
			m->nbody = 0;
			while ((line = getrawline(in)) != NULL) {
				lineno++;
				stripcomment(line);
				if (strncmp(skipws(line), "%endmacro", 9) == 0)
					break;
				m->body = (char **)xrealloc((char *)m->body,
					    (m->nbody + 1) * sizeof(char *));
				m->body[m->nbody++] = savestr(line);
			}
			m->next = macros;
			macros = m;
			continue;
		}
		if (strncmp(skipws(line), "%define", 7) == 0) {
			q = getword(skipws(line) + 7, w1);
			setdefine(w1, skipws(q));
			continue;
		}
		if (strncmp(skipws(line), "%undef", 6) == 0) {
			struct define *d, **dp;

			getword(skipws(line) + 6, w1);
			for (dp = &defines; (d = *dp); dp = &d->next)
				if (strcmp(d->name, w1) == 0) {
					*dp = d->next;
					break;
				}
			continue;
		}
		if (skipws(line)[0] == 0)
			continue;
		s = savestr(line);
		expand(s, 0);
		free(s);
	}
}

/* ------------------------------------------------------------ the output */

extern void writeobj();
extern void writebin();

/* AS_SECTIONS=dir writes each section to dir/name, for the tests */
static void dumpsections()
{
	char *d, path[1024];
	int i;
	FILE *f;

	d = getenv("AS_SECTIONS");
	if (d == NULL)
		return;
	for (i = 0; i < nsec; i++) {
		if (sects[i].flags & S_BSS)
			continue;
		sprintf(path, "%s/%s", d, sects[i].name + 1);
		f = fopen(path, "w");
		if (f == NULL) {
			fprintf(stderr, "as: cannot write %s\n", path);
			exit(1);
		}
		copysect(&sects[i], f);
		fclose(f);
	}
}

static void usage()
{
	fprintf(stderr, "usage: as [-8] [-m] [-f obj|bin] [-o out] [-D name=value] file.s\n");
	exit(2);
}

int main(argc, argv)
int argc;
char **argv;
{
	char *infile, *p;
	FILE *in;
	int i;
	long n;

	infile = NULL;
	outname = NULL;
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-8") == 0) {
			forcecpu8086 = 1;
			cpulevel = 0;
		} else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
			outname = argv[++i];
		else if (strcmp(argv[i], "-m") == 0)
			msicall = 1;
		else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc)
			outformat = argv[++i];
		else if (strncmp(argv[i], "-D", 2) == 0) {
			char *d;

			d = argv[i][2] ? argv[i] + 2 :
			    (i + 1 < argc ? argv[++i] : NULL);
			if (d == NULL || (p = strchr(d, '=')) == NULL)
				usage();
			*p = 0;
			{
				struct sym *s;

				s = lookup(d);
				if (s == NULL)
					s = newsym(d);
				s->sec = -3;
				s->value = atol(p + 1);
				s->everdef = 1;
			}
		} else if (argv[i][0] == '-')
			usage();
		else
			infile = argv[i];
	}
	if (infile == NULL)
		usage();
	if (outname == NULL)
		outname = "a.o";

	filename = infile;
	if ((in = fopen(infile, "r")) == NULL) {
		fprintf(stderr, "as: cannot open %s\n", infile);
		exit(1);
	}
	preprocess(in);
	fclose(in);
	if (linefile == NULL)
		linefile = tmpopen();
	tmpcheck(linefile);
	if (nlines >= 0xfff0L) {
		fprintf(stderr, "as: too many lines\n");
		exit(1);
	}
	relaxed = (unsigned char *)xmalloc((unsigned)nlines + 1);
	memset(relaxed, 0, (unsigned)nlines + 1);

	if (getenv("AS_LIST")) {
		rewind(linefile);
		for (n = 0; n < nlines; n++) {
			p = nextline();
			fprintf(stderr, "%4ld %4d %s\n", n, lineno, p);
		}
		exit(0);
	}
	binmode = strcmp(outformat, "bin") == 0;
	sects[0].name = ".text";
	sects[0].flags = S_ALLOC | S_EXEC;
	sects[0].align = 16;
	nsec = 1;

	for (i = 0; i < 40; i++) {
		resetpass();
		runpass(i);
		if (converged())
			break;
	}
	{
		int unsettled;

		unsettled = (i == 40);
		errors = 0;
		quiet = 0;
		if (unsettled)
			error("addresses did not settle");
	}

	emitting = 1;
	pass = -1;
	resetpass();
	setbases();
	rewind(linefile);
	for (n = 0; n < nlines; n++) {
		curline = n;
		do_statement(nextline());
	}

	{
		struct sym *sy;

		for (sy = syms; sy; sy = sy->next)
			if (!sy->everdef && !sy->global)
				error(xstrcat("undefined symbol ", sy->name));
	}

	if (errors)
		exit(1);
	dumpsections();
	if (binmode)
		writebin();
	else
		writeobj();
	return (0);
}
