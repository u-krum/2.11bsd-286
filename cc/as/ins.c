/*
 * ins.c -- the 286 assembler: operands and instruction encoding.
 *
 * The mnemonics are the ones cc/c1 emits (docs/ABI.md section 7) and the
 * ones hand-written 286 assembly needs.  The encoder is the 8086's
 * ModRM scheme with the 186's and 286's additions, and it never emits a
 * 386-only form (docs/ABI.md section 6).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "as.h"

#define OP_NONE	0
#define OP_REG	1
#define OP_MEM	2
#define OP_IMM	3

struct op {
	int	kind;
	int	size;		/* 8, 16, or 0 */
	int	reg;		/* register number 0..7 */
	int	isseg;		/* OP_REG is a segment register */
	int	seg;		/* 0 es, 1 cs, 2 ss, 3 ds */
	int	base, index;	/* memory registers, or -1 */
	struct expr e;		/* immediate, or displacement */
	int	far;		/* immediate is seg:off */
	int	over;		/* [es:...]: 1 + the segment register, or 0 */
	struct expr sege;
};

static char *r16[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di" };
static char *r8[] = { "al", "cl", "dl", "bl", "ah", "ch", "dh", "bh" };
static char *rs[] = { "es", "cs", "ss", "ds" };

int regno(s)
char *s;
{
	int i;

	for (i = 0; i < 8; i++)
		if (strcmp(s, r16[i]) == 0)
			return (i);
	return (-1);
}

static int reg8no(s)
char *s;
{
	int i;

	for (i = 0; i < 8; i++)
		if (strcmp(s, r8[i]) == 0)
			return (i);
	return (-1);
}

int isregister(s)
char *s;
{
	return (regno(s) >= 0 || reg8no(s) >= 0 || sregno(s) >= 0);
}

int sregno(s)
char *s;
{
	int i;

	for (i = 0; i < 4; i++)
		if (strcmp(s, rs[i]) == 0)
			return (i);
	return (-1);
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

static void bad(s)
char *s;
{
	error(s);
}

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

static int fits8(v)
long v;
{
	return (v >= -128 && v <= 127);
}

/* a 16-bit constant as the signed value that 0x83 sign-extends */
static long signed16(v)
long v;
{
	/* L: where an int is 16 bits, 0xffff and 0x8000 are negative */
	v &= 0xffffL;
	if (v >= 0x8000L)
		v -= 0x10000L;
	return (v);
}

/* the value a symbol contributes to an absolute field, for -f bin */
static long absvalue(sym)
struct sym *sym;
{
	if (sym->sec >= 0)
		return (sectbase[sym->sec] + sym->value);
	return (sym->value);
}

static void emitimm(o, size)
struct op *o;
int size;
{
	struct expr e;
	long off;

	e = o->e;
	off = here();
	if (e.sym) {
		if (e.seg && binmode) {
			if (emitting)
				bad("a segment expression is not available in bin output");
			e.sym = NULL;
			e.val = 0;
		} else if (binmode) {
			if (!e.sym->everdef) {
				if (emitting)
					bad("undefined symbol in bin output");
				e.val = 0;
			} else
				e.val += absvalue(e.sym);
			e.sym = NULL;
		} else {
			if (e.seg && size == 8) {
				bad("a byte cannot hold a segment");
				e.seg = 0;
			}
			addreloc(cursec, off, e.seg ? R_SEG16 :
				 size == 8 ? R_ABS8 : R_ABS16,
				 e.sym, e.val);
			e.val = 0;
		}
	}
	if (size == 8)
		outb(e.val & 0xff);
	else
		outw(e.val & 0xffff);
}

static void emitdisp(o, size, off)
struct op *o;
int size;
long off;
{
	struct expr e;

	e = o->e;
	if (e.sym) {
		if (binmode) {
			if (!e.sym->everdef) {
				if (emitting)
					bad("undefined symbol in bin output");
				e.val = 0;
			} else
				e.val += absvalue(e.sym);
			e.sym = NULL;
		} else {
			addreloc(cursec, off, R_ABS16, e.sym, e.val);
			e.val = 0;
		}
	}
	if (size == 1)
		outb(e.val & 0xff);
	else
		outw(e.val & 0xffff);
}

/*
 * Emit a ModRM byte and its displacement for the r/m operand o, with
 * reg as the register field.
 */
static void modrm(o, reg)
struct op *o;
int reg;
{
	int rm, mod, size;
	long off, v;

	if (o->kind == OP_REG) {
		outb(0xc0 | ((reg & 7) << 3) | (o->reg & 7));
		return;
	}
	if (o->kind != OP_MEM) {
		bad("an operand must be a register or memory");
		outb(0xc0 | ((reg & 7) << 3));
		return;
	}
	rm = -1;
	if (o->base == 3 && o->index == 6) rm = 0;		/* bx+si */
	else if (o->base == 3 && o->index == 7) rm = 1;		/* bx+di */
	else if (o->base == 5 && o->index == 6) rm = 2;		/* bp+si */
	else if (o->base == 5 && o->index == 7) rm = 3;		/* bp+di */
	else if (o->base < 0 && o->index == 6) rm = 4;		/* si */
	else if (o->base < 0 && o->index == 7) rm = 5;		/* di */
	else if (o->base == 5 && o->index < 0) rm = 6;		/* bp */
	else if (o->base == 3 && o->index < 0) rm = 7;		/* bx */
	else if (o->base < 0 && o->index < 0) rm = 6;		/* absolute */
	else {
		bad("bad base and index registers");
		rm = 7;
	}
	v = o->e.val;
	if (o->base < 0 && o->index < 0) {
		mod = 0;
		size = 2;
	} else if (!o->e.sym && v == 0 && rm != 6) {
		mod = 0;
		size = 0;
	} else if (!o->e.sym && fits8(v)) {
		mod = 1;
		size = 1;
	} else {
		mod = 2;
		size = 2;
	}
	outb((mod << 6) | ((reg & 7) << 3) | rm);
	off = here();
	if (size)
		emitdisp(o, size, off);
}

static void parseop(p, o)
char **p;
struct op *o;
{
	char *s, *save, name[64], *q;
	int n, i;

	memset((char *)o, 0, sizeof(*o));
	o->kind = OP_NONE;
	o->base = o->index = -1;
	o->e = econst(0L);
	o->sege = econst(0L);
	s = skipws(*p);
	if (*s == 0) {
		*p = s;
		return;
	}
	if (!strncmp(s, "byte", 4) && !isid((unsigned char)s[4])) {
		o->size = 8;
		s += 4;
	} else if (!strncmp(s, "word", 4) && !isid((unsigned char)s[4])) {
		o->size = 16;
		s += 4;
	} else if (!strncmp(s, "dword", 5) && !isid((unsigned char)s[5])) {
		o->size = 32;
		bad("dword operands require a 386");
		s += 5;
	} else if (!strncmp(s, "short", 5) && !isid((unsigned char)s[5]))
		s += 5;
	else if (!strncmp(s, "near", 4) && !isid((unsigned char)s[4]))
		s += 4;
	else if (!strncmp(s, "far", 3) && !isid((unsigned char)s[3])) {
		o->far = 2;
		s += 3;
	}
	s = skipws(s);
	if (*s == '[') {
		s++;
		o->kind = OP_MEM;
		for (;;) {
			int sign;

			s = skipws(s);
			if (*s == 0) {
				bad("missing ]");
				break;
			}
			if (*s == ']') {
				s++;
				break;
			}
			sign = 1;
			while (*s == '+' || *s == '-') {
				if (*s++ == '-')
					sign = -sign;
				s = skipws(s);
			}
			save = s;
			i = 0;
			while (isid((unsigned char)*s) && i < 63)
				name[i++] = *s++;
			name[i] = 0;
			if (*s == ':' && sregno(name) >= 0) {
				/* a segment override, before the address */
				if (o->over)
					bad("two segment registers");
				o->over = 1 + sregno(name);
				s++;
				continue;
			}
			n = regno(name);
			if (n >= 0) {
				if (sign < 0) {
					bad("a register cannot be subtracted");
					continue;
				}
				if (n == 3 || n == 5) {		/* bx, bp */
					if (o->base >= 0) {
						bad("two base registers");
						continue;
					}
					o->base = n;
				} else if (n == 6 || n == 7) {	/* si, di */
					if (o->index >= 0) {
						bad("two index registers");
						continue;
					}
					o->index = n;
				} else
					bad("that register cannot address memory");
			} else {
				struct expr t;

				s = save;
				t = evalexpr(&s);
				if (!t.ok) {
					bad("bad expression in memory operand");
					t = econst(0L);
				}
				if (s == save) {
					/* nothing here to read: give up */
					bad("bad memory operand");
					s += strlen(s);
					break;
				}
				if (sign < 0) {
					if (t.sym) {
						bad("cannot subtract a label");
						sign = 1;
					} else
						t.val = -t.val;
				}
				if (o->e.sym && t.sym)
					bad("two symbols in a memory operand");
				else if (t.sym)
					o->e.sym = t.sym;
				o->e.val += t.val;
			}
		}
		*p = s;
		return;
	}
	save = s;
	i = 0;
	while (isid((unsigned char)*s) && i < 63)
		name[i++] = *s++;
	name[i] = 0;
	n = regno(name);
	if (n >= 0) {
		o->kind = OP_REG;
		o->size = 16;
		o->reg = n;
		*p = s;
		return;
	}
	n = reg8no(name);
	if (n >= 0) {
		o->kind = OP_REG;
		o->size = 8;
		o->reg = n;
		*p = s;
		return;
	}
	n = sregno(name);
	if (n >= 0) {
		o->kind = OP_REG;
		o->size = 16;
		o->isseg = 1;
		o->seg = n;
		o->reg = n;
		*p = s;
		return;
	}
	s = save;
	o->kind = OP_IMM;
	o->e = evalexpr(&s);
	if (!o->e.ok) {
		bad("bad expression");
		o->e = econst(0L);
	}
	q = skipws(s);
	if (*q == ':') {
		q++;
		o->far = 1;
		o->sege = evalexpr(&q);
		s = q;
		if (!o->sege.ok || o->sege.sym) {
			bad("bad far address");
			o->sege = econst(0L);
		}
	} else if (o->far == 2) {
		bad("far needs seg:off");
		o->far = 1;
	}
	*p = s;
}

static void parseops(args, a, b, c, np)
char *args;
struct op *a, *b, *c;
int *np;
{
	char *p;
	int n;

	n = 0;
	p = args;
	for (;;) {
		struct op *o;

		o = n == 0 ? a : n == 1 ? b : c;
		parseop(&p, o);
		if (o->kind != OP_NONE)
			n++;
		p = skipws(p);
		if (*p != ',')
			break;
		p++;
		if (n == 3) {
			bad("too many operands");
			break;
		}
	}
	if (*p)
		bad("trailing characters in instruction");
	*np = n;
}

static int isr(o)
struct op *o;
{
	return (o->kind == OP_REG && !o->isseg);
}

static int isr16(o)
struct op *o;
{
	return (isr(o) && o->size == 16);
}

static int isr8(o)
struct op *o;
{
	return (isr(o) && o->size == 8);
}

static int ism(o)
struct op *o;
{
	return (o->kind == OP_MEM);
}

static int isi(o)
struct op *o;
{
	return (o->kind == OP_IMM);
}

static void cpuneed(level, name)
int level;
char *name;
{
	char msg[96];

	if (cpulevel < level) {
		sprintf(msg, "%s requires an %s CPU", name,
		    level == 2 ? "80286" : "80186");
		bad(msg);
	}
}

static int iss(o)
struct op *o;
{
	return (o->kind == OP_REG && o->isseg);
}

static int rm(o)
struct op *o;
{
	return (isr(o) || ism(o));
}

static int size2(a, b)
struct op *a, *b;
{
	int s;

	s = 0;
	if (a->kind == OP_REG && !a->isseg)
		s = a->size;
	else if (a->size)
		s = a->size;
	if (b->kind == OP_REG && !b->isseg)
		s = b->size;
	else if (!s && b->size)
		s = b->size;
	if (!s) {
		bad("operand size is not known");
		s = 16;
	}
	return (s);
}

/* ------------------------------------------------------------------- mov */

static void do_mov(a, b, n)
struct op *a, *b;
int n;
{
	int s;

	if (n != 2) {
		bad("mov needs two operands");
		return;
	}
	if (iss(a) && rm(b)) {		/* mov sreg, r/m16 */
		outb(0x8e);
		modrm(b, a->seg);
		return;
	}
	if (iss(b) && rm(a)) {		/* mov r/m16, sreg */
		outb(0x8c);
		modrm(a, b->seg);
		return;
	}
	if (isr(a) && isi(b)) {
		outb((a->size == 8 ? 0xb0 : 0xb8) + a->reg);
		emitimm(b, a->size);
		return;
	}
	if (isr(a) && a->reg == 0 && ism(b) && b->base < 0 && b->index < 0) {
		outb(a->size == 8 ? 0xa0 : 0xa1);	/* the moffs form */
		emitdisp(b, 16, here());
		return;
	}
	if (isr(b) && b->reg == 0 && ism(a) && a->base < 0 && a->index < 0) {
		outb(b->size == 8 ? 0xa2 : 0xa3);
		emitdisp(a, 16, here());
		return;
	}
	if (ism(a) && isi(b)) {
		s = a->size ? a->size : b->size;
		if (!s) {
			bad("mov needs a size");
			return;
		}
		outb(s == 8 ? 0xc6 : 0xc7);
		modrm(a, 0);
		emitimm(b, s);
		return;
	}
	if (rm(a) && isr(b)) {		/* the r/m-register form, as nasm picks */
		s = size2(a, b);
		outb(s == 8 ? 0x88 : 0x89);
		modrm(a, b->reg);
		return;
	}
	if (isr(a) && ism(b)) {
		s = size2(a, b);
		outb(s == 8 ? 0x8a : 0x8b);
		modrm(b, a->reg);
		return;
	}
	bad("bad operands for mov");
}

/* -------------------------------------------------------------- arithmetic */

static void do_alu(b0, a, b, n)
int b0;
struct op *a, *b;
int n;
{
	int s, digit;

	digit = (b0 >> 3) & 7;
	if (n != 2) {
		bad("two operands needed");
		return;
	}
	s = size2(a, b);
	if (isi(b) && rm(a)) {
		if (s == 8 && isr(a) && a->reg == 0) {
			outb((b0 & ~7) | 4);
			emitimm(b, 8);
		} else if (s == 8) {
			outb(0x80);
			modrm(a, digit);
			emitimm(b, 8);
		} else if (!b->e.sym && fits8(signed16(b->e.val))) {
			outb(0x83);
			modrm(a, digit);
			outb(b->e.val & 0xff);
		} else if (isr(a) && a->reg == 0) {
			outb((b0 & ~7) | 5);
			emitimm(b, 16);
		} else {
			outb(0x81);
			modrm(a, digit);
			emitimm(b, 16);
		}
		return;
	}
	if (rm(a) && isr(b)) {		/* the r/m-register form, as nasm picks */
		outb((b0 & ~7) | (s == 8 ? 0 : 1));
		modrm(a, b->reg);
		return;
	}
	if (isr(a) && ism(b)) {
		outb((b0 & ~7) | (s == 8 ? 2 : 3));
		modrm(b, a->reg);
		return;
	}
	bad("bad arithmetic operands");
}

static void do_test(a, b, n)
struct op *a, *b;
int n;
{
	int s;

	if (n != 2) {
		bad("test needs two operands");
		return;
	}
	s = size2(a, b);
	if (isi(b) && rm(a)) {
		if (isr(a) && a->reg == 0) {
			outb(s == 8 ? 0xa8 : 0xa9);
			emitimm(b, s);
		} else {
			outb(s == 8 ? 0xf6 : 0xf7);
			modrm(a, 0);
			emitimm(b, s);
		}
		return;
	}
	if (rm(a) && isr(b)) {
		outb(s == 8 ? 0x84 : 0x85);
		modrm(a, b->reg);
		return;
	}
	if (isr(a) && ism(b)) {		/* commutative: nasm takes it too */
		outb(s == 8 ? 0x84 : 0x85);
		modrm(b, a->reg);
		return;
	}
	bad("bad test operands");
}

static void do_unary(digit, a, n)
int digit;
struct op *a;
int n;
{
	int s;

	if (n != 1 || !rm(a)) {
		bad("one register or memory operand needed");
		return;
	}
	s = a->size ? a->size : 16;
	if (ism(a) && !a->size)
		s = 16;
	outb(s == 8 ? 0xf6 : 0xf7);
	modrm(a, digit);
}

static void do_incdec(digit, a, n)
int digit;
struct op *a;
int n;
{
	int s;

	if (n != 1) {
		bad("one operand needed");
		return;
	}
	if (isr16(a)) {
		outb((digit ? 0x48 : 0x40) + a->reg);
		return;
	}
	if (!rm(a)) {
		bad("bad inc/dec operand");
		return;
	}
	s = a->size ? a->size : 16;
	outb(s == 8 ? 0xfe : 0xff);
	modrm(a, digit);
}

static void do_shift(digit, a, b, n)
int digit;
struct op *a, *b;
int n;
{
	int s;

	if (n < 1 || !rm(a)) {
		bad("bad shift operand");
		return;
	}
	s = a->size ? a->size : 16;
	if (n == 1 || (n == 2 && isi(b) && !b->e.sym && b->e.val == 1)) {
		outb(s == 8 ? 0xd0 : 0xd1);
		modrm(a, digit);
		return;
	}
	if (n == 2 && isr8(b) && b->reg == 1) {		/* cl */
		outb(s == 8 ? 0xd2 : 0xd3);
		modrm(a, digit);
		return;
	}
	if (n == 2 && isi(b)) {
		if (!b->e.sym && cpulevel == 0) {
			int k;

			if (b->e.val < 0 || b->e.val > 255) {
				bad("shift count out of range");
				return;
			}
			for (k = 0; k < b->e.val; k++) {
				outb(s == 8 ? 0xd0 : 0xd1);
				modrm(a, digit);
			}
			return;
		}
		cpuneed(1, "immediate shift");
		outb(s == 8 ? 0xc0 : 0xc1);
		modrm(a, digit);
		emitimm(b, 8);
		return;
	}
	bad("bad shift count");
}

static void do_imul(a, b, c, n)
struct op *a, *b, *c;
int n;
{
	if (n == 1) {
		do_unary(5, a, 1);
		return;
	}
	if (n == 2 && isr16(a) && isi(b)) {
		*c = *b;
		*b = *a;
		n = 3;
	}
	if (n == 3 && isr16(a) && rm(b) && isi(c)) {
		cpuneed(1, "three-operand imul");
		if (!c->e.sym && fits8(signed16(c->e.val))) {
			outb(0x6b);
			modrm(b, a->reg);
			outb(c->e.val & 0xff);
		} else {
			outb(0x69);
			modrm(b, a->reg);
			emitimm(c, 16);
		}
		return;
	}
	bad("bad imul operands");
}

/* --------------------------------------------------------- push and pop */

static void do_push(a, n)
struct op *a;
int n;
{
	static int segopc[] = { 0x06, 0x0e, 0x16, 0x1e };

	if (n != 1) {
		bad("push needs one operand");
		return;
	}
	if (iss(a)) {
		outb(segopc[a->seg]);
		return;
	}
	if (isr16(a)) {
		outb(0x50 + a->reg);
		return;
	}
	if (ism(a)) {
		outb(0xff);
		modrm(a, 6);
		return;
	}
	if (isi(a)) {
		if (cpulevel == 0) {
			outb(0xb8);
			emitimm(a, 16);
			outb(0x50);
			return;
		}
		if (!a->e.sym && fits8(signed16(a->e.val))) {
			outb(0x6a);
			outb(a->e.val & 0xff);
		} else {
			outb(0x68);
			emitimm(a, 16);
		}
		return;
	}
	bad("bad push operand");
}

static void do_pop(a, n)
struct op *a;
int n;
{
	if (n != 1) {
		bad("pop needs one operand");
		return;
	}
	if (iss(a)) {
		if (a->seg == 1) {
			bad("cannot pop cs");
			return;
		}
		outb(a->seg == 0 ? 0x07 : a->seg == 2 ? 0x17 : 0x1f);
		return;
	}
	if (isr16(a)) {
		outb(0x58 + a->reg);
		return;
	}
	if (ism(a)) {
		outb(0x8f);
		modrm(a, 0);
		return;
	}
	bad("bad pop operand");
}

/* -------------------------------------------------------------- branches */

/* the field is at here(); size is the field's width */
static void rel(imm, size)
struct expr *imm;
int size;
{
	struct expr e;
	long off, v;

	e = *imm;
	off = here();
	if (e.sym && !binmode && e.sym->everdef && e.sym->sec == cursec) {
		/* same section: the distance cannot change when it is placed */
		v = e.sym->value + e.val - (off + size);
		e.sym = NULL;
		if (size == 1)
			outb(v & 0xff);
		else
			outw(v & 0xffff);
		return;
	}
	if (e.sym) {
		if (binmode) {
			if (!e.sym->everdef) {
				if (emitting)
					bad("undefined symbol in bin output");
				e.val = 0;
			} else
				e.val += e.sym->value;
			e.sym = NULL;
			v = e.val - (off + size);
		} else {
			addreloc(cursec, off, size == 1 ? R_REL8 : R_REL16,
				 e.sym, e.val);
			v = 0;
		}
	} else
		v = e.val - (off + size +
			     (binmode ? sectbase[cursec] : 0));
	if (size == 1)
		outb(v & 0xff);
	else
		outw(v & 0xffff);
}

/* the distance to a branch target in this section, if it has one */
static int sametarget(o, target)
struct op *o;
long *target;
{
	if (!o->e.sym) {
		*target = o->e.val - (binmode ? sectbase[cursec] : 0);
		return (1);
	}
	if (!o->e.sym->everdef)
		return (0);
	if (o->e.sym->sec == cursec) {
		*target = o->e.sym->value + o->e.val;
		return (1);
	}
	if (o->e.sym->sec < 0) {		/* absolute */
		*target = o->e.sym->value + o->e.val -
			  (binmode ? sectbase[cursec] : 0);
		return (1);
	}
	return (0);
}

/* a far pointer written seg:off is encoded offset first, then segment */
static void emitseg(o)
struct op *o;
{
	struct op t;

	t = *o;
	t.e = o->sege;
	emitimm(&t, 16);
	t.e = o->e;
	if (t.e.sym && !binmode && !(t.e.sym->everdef && t.e.sym->sec < 0)) {
		addreloc(cursec, here(), R_SEG16, t.e.sym, t.e.val);
		outw(0);
	} else
		emitimm(&t, 16);
}

static void do_call(a, n)
struct op *a;
int n;
{
	if (n != 1) {
		bad("call needs one operand");
		return;
	}
	if (isi(a) && a->far) {
		outb(0x9a);
		emitseg(a);		/* the operand is seg:off, the code off,seg */
		return;
	}
	if ((ism(a) || isr16(a)) && msicall) {
		/*
		 * The same call, made from segment 0, where the pointer
		 * means what it says: load it into bx, which holds nothing
		 * across a call (docs/ABI.md section 3), and call ___icall
		 * there, which jumps through it. ld bridges that direct
		 * call from any segment (docs/OBJECT.md section 5).
		 */
		struct expr e;

		if (!(isr16(a) && regno("bx") == a->reg)) {
			outb(0x8b);		/* mov bx,a */
			modrm(a, 3);
		}
		e.ok = 1;
		e.val = 0;
		e.seg = 0;
		e.sym = refsym("___icall");
		e.sym->global = 1;
		outb(0xe8);
		rel(&e, 2);
		return;
	}
	if (ism(a) || isr16(a)) {
		/*
		 * A call through a pointer: the kernel's function pointers
		 * are segment-0 offsets (docs/OBJECT.md section 5), so the
		 * linker must know which modules make one.
		 */
		sects[cursec].flags |= S_ICALL;
		outb(0xff);
		modrm(a, 2);
		return;
	}
	if (isi(a)) {
		outb(0xe8);
		rel(&a->e, 2);
		return;
	}
	bad("bad call operand");
}

static void do_jmp(a, n)
struct op *a;
int n;
{
	long target;

	if (n != 1) {
		bad("jmp needs one operand");
		return;
	}
	if (isi(a) && a->far) {
		outb(0xea);
		emitseg(a);
		return;
	}
	if (ism(a) || isr16(a)) {
		outb(0xff);
		modrm(a, 4);
		return;
	}
	if (!isi(a)) {
		bad("bad jmp operand");
		return;
	}
	if (!relaxed[curline] && sametarget(a, &target) &&
	    fits8(target - (here() + 2)))
		relaxed[curline] = 1;
	if (relaxed[curline]) {
		outb(0xeb);
		rel(&a->e, 1);
	} else {
		outb(0xe9);
		rel(&a->e, 2);
	}
}

static void do_jcc(a, n, opc)
struct op *a;
int n, opc;
{
	long target;

	if (n != 1 || !isi(a) || a->far) {
		bad("a conditional jump needs a label");
		return;
	}
	if (!relaxed[curline] && sametarget(a, &target) &&
	    fits8(target - (here() + 2)))
		relaxed[curline] = 1;
	if (relaxed[curline]) {
		outb(opc);
		rel(&a->e, 1);
		return;
	}
	/* a 286 has no near conditional jump: invert and jump (ABI 6) */
	outb(opc ^ 1);
	outb(0x03);		/* over the near jmp that follows */
	outb(0xe9);
	rel(&a->e, 2);
}

static void do_loop(a, n, opc)
struct op *a;
int n, opc;
{
	long target;

	if (n != 1 || !isi(a) || a->far) {
		bad("loop needs a label");
		return;
	}
	if (!sametarget(a, &target)) {
		/* a forward target in an early pass: assume it will fit */
		outb(opc);
		outb(0);
		if (emitting)
			bad("loop target out of range");
		return;
	}
	if (!fits8(target - (here() + 2)))
		bad("loop target out of range");
	outb(opc);
	rel(&a->e, 1);
}

/* --------------------------------------------------------------- tables */

struct jcc {
	char *name;
	int opc;
};

static struct jcc jcctab[] = {
	{ "jo", 0x70 }, { "jno", 0x71 }, { "jb", 0x72 }, { "jc", 0x72 },
	{ "jnae", 0x72 }, { "jae", 0x73 }, { "jnb", 0x73 }, { "jnc", 0x73 },
	{ "je", 0x74 }, { "jz", 0x74 }, { "jne", 0x75 }, { "jnz", 0x75 },
	{ "jbe", 0x76 }, { "jna", 0x76 }, { "ja", 0x77 }, { "jnbe", 0x77 },
	{ "js", 0x78 }, { "jns", 0x79 }, { "jp", 0x7a }, { "jpe", 0x7a },
	{ "jnp", 0x7b }, { "jpo", 0x7b }, { "jl", 0x7c }, { "jnge", 0x7c },
	{ "jge", 0x7d }, { "jnl", 0x7d }, { "jle", 0x7e }, { "jng", 0x7e },
	{ "jg", 0x7f }, { "jnle", 0x7f }, { NULL, 0 }
};

struct shift {
	char *name;
	int digit;
};

static struct shift shifttab[] = {
	{ "rol", 0 }, { "ror", 1 }, { "rcl", 2 }, { "rcr", 3 },
	{ "shl", 4 }, { "sal", 4 }, { "shr", 5 }, { "sar", 7 },
	{ NULL, 0 }
};

struct alu {
	char *name;
	int base;
};

static struct alu alutab[] = {
	{ "add", 0x00 }, { "or", 0x08 }, { "adc", 0x10 }, { "sbb", 0x18 },
	{ "and", 0x20 }, { "sub", 0x28 }, { "xor", 0x30 }, { "cmp", 0x38 },
	{ NULL, 0 }
};

struct simple {
	char *name;
	int opc;
};

static struct simple simpletab[] = {
	{ "nop", 0x90 }, { "hlt", 0xf4 }, { "cli", 0xfa }, { "sti", 0xfb },
	{ "cld", 0xfc }, { "std", 0xfd }, { "clc", 0xf8 }, { "stc", 0xf9 },
	{ "cmc", 0xf5 }, { "wait", 0x9b }, { "fwait", 0x9b },
	{ "lahf", 0x9f }, { "sahf", 0x9e }, { "cbw", 0x98 }, { "cwd", 0x99 },
	{ "xlat", 0xd7 }, { "xlatb", 0xd7 }, { "pushf", 0x9c },
	{ "popf", 0x9d }, { "pusha", 0x60 }, { "popa", 0x61 },
	{ "iret", 0xcf }, { "int3", 0xcc }, { "into", 0xce },
	{ "leave", 0xc9 }, { "clts", 0x0f06 },
	{ "movsb", 0xa4 }, { "movsw", 0xa5 }, { "cmpsb", 0xa6 },
	{ "cmpsw", 0xa7 }, { "stosb", 0xaa }, { "stosw", 0xab },
	{ "lodsb", 0xac }, { "lodsw", 0xad }, { "scasb", 0xae },
	{ "scasw", 0xaf },
	{ NULL, 0 }
};

/* the 286's protected-mode instructions: 0F xx /digit */
struct sysins {
	char *name;
	int opc;
	int digit;
};

static struct sysins systab[] = {
	{ "lgdt", 0x01, 2 }, { "lidt", 0x01, 3 }, { "sgdt", 0x01, 0 },
	{ "sidt", 0x01, 1 }, { "smsw", 0x01, 4 }, { "lmsw", 0x01, 6 },
	{ "lldt", 0x00, 2 }, { "ltr", 0x00, 3 }, { "verr", 0x00, 4 },
	{ "verw", 0x00, 5 },
	{ NULL, 0, 0 }
};

/* ------------------------------------------------------------------ insn */

int insn(mnem, args)
char *mnem;
char *args;
{
	struct op a, b, c;
	long start;
	int n, i;

	start = here();
	if (!strcmp(mnem, "rep") || !strcmp(mnem, "repe") ||
	    !strcmp(mnem, "repz") || !strcmp(mnem, "repne") ||
	    !strcmp(mnem, "repnz") || !strcmp(mnem, "lock")) {
		char *p, sub[64];
		int j;

		if (mnem[0] == 'l')
			outb(0xf0);
		else
			outb(mnem[3] == 'n' ? 0xf2 : 0xf3);
		p = skipws(args);
		j = 0;
		while (isid((unsigned char)*p) && j < 63)
			sub[j++] = *p++;
		sub[j] = 0;
		for (j = 0; sub[j]; j++)
			sub[j] = lowerc((unsigned char)sub[j]);
		insn(sub, p);
		return (here() - start);
	}
	parseops(args, &a, &b, &c, &n);
	/* the override of a memory operand goes before the instruction */
	for (i = 0; i < n; i++) {
		struct op *o = i == 0 ? &a : i == 1 ? &b : &c;

		if (o->over)
			outb(0x26 + 8 * (o->over - 1));	/* es cs ss ds */
	}

	for (i = 0; alutab[i].name; i++)
		if (strcmp(mnem, alutab[i].name) == 0) {
			do_alu(alutab[i].base, &a, &b, n);
			return (here() - start);
		}
	for (i = 0; shifttab[i].name; i++)
		if (strcmp(mnem, shifttab[i].name) == 0) {
			do_shift(shifttab[i].digit, &a, &b, n);
			return (here() - start);
		}
	for (i = 0; jcctab[i].name; i++)
		if (strcmp(mnem, jcctab[i].name) == 0) {
			do_jcc(&a, n, jcctab[i].opc);
			return (here() - start);
		}
	for (i = 0; simpletab[i].name; i++)
		if (strcmp(mnem, simpletab[i].name) == 0) {
			if (!strcmp(mnem, "pusha") || !strcmp(mnem, "popa") ||
			    !strcmp(mnem, "leave"))
				cpuneed(1, mnem);
			else if (!strcmp(mnem, "clts"))
				cpuneed(2, mnem);
			if (n)
				bad("this instruction takes no operands");
			if (simpletab[i].opc > 0xff)
				outb(simpletab[i].opc >> 8);
			outb(simpletab[i].opc & 0xff);
			return (here() - start);
		}
	for (i = 0; systab[i].name; i++)
		if (strcmp(mnem, systab[i].name) == 0) {
			cpuneed(2, mnem);
			if (n != 1) {
				bad("one operand needed");
				return (here() - start);
			}
			outb(0x0f);
			outb(systab[i].opc);
			modrm(&a, systab[i].digit);
			return (here() - start);
		}

	if (!strcmp(mnem, "mov"))
		do_mov(&a, &b, n);
	else if (!strcmp(mnem, "test"))
		do_test(&a, &b, n);
	else if (!strcmp(mnem, "xchg")) {
		int s;

		if (n == 2 && isr(&a) && ism(&b)) {	/* commutative */
			struct op t;

			t = a;
			a = b;
			b = t;
		}
		if (n != 2 || !rm(&a) || !isr(&b)) {
			bad("bad xchg");
			return (here() - start);
		}
		s = size2(&a, &b);
		/* ax with another word register, either way round, is 90+r */
		if (s == 16 && isr16(&a) && a.reg == 0 && isr16(&b))
			outb(0x90 + b.reg);
		else if (s == 16 && isr16(&b) && b.reg == 0 && isr16(&a))
			outb(0x90 + a.reg);
		else {
			outb(s == 8 ? 0x86 : 0x87);
			modrm(&a, b.reg);
		}
	} else if (!strcmp(mnem, "inc"))
		do_incdec(0, &a, n);
	else if (!strcmp(mnem, "dec"))
		do_incdec(1, &a, n);
	else if (!strcmp(mnem, "not"))
		do_unary(2, &a, n);
	else if (!strcmp(mnem, "neg"))
		do_unary(3, &a, n);
	else if (!strcmp(mnem, "mul"))
		do_unary(4, &a, n);
	else if (!strcmp(mnem, "imul"))
		do_imul(&a, &b, &c, n);
	else if (!strcmp(mnem, "div"))
		do_unary(6, &a, n);
	else if (!strcmp(mnem, "idiv"))
		do_unary(7, &a, n);
	else if (!strcmp(mnem, "push"))
		do_push(&a, n);
	else if (!strcmp(mnem, "pop"))
		do_pop(&a, n);
	else if (!strcmp(mnem, "lea")) {
		if (n != 2 || !isr16(&a) || !ism(&b))
			bad("bad lea");
		else {
			outb(0x8d);
			modrm(&b, a.reg);
		}
	} else if (!strcmp(mnem, "lds") || !strcmp(mnem, "les") ||
		   !strcmp(mnem, "lss")) {
		if (n != 2 || !isr16(&a) || !ism(&b))
			bad("bad lds/les");
		else {
			outb(mnem[1] == 'd' ? 0xc5 : mnem[1] == 'e' ? 0xc4 :
			     0xc6);
			modrm(&b, a.reg);
		}
	} else if (!strcmp(mnem, "call"))
		do_call(&a, n);
	else if (!strcmp(mnem, "jmp"))
		do_jmp(&a, n);
	else if (!strcmp(mnem, "loop"))
		do_loop(&a, n, 0xe2);
	else if (!strcmp(mnem, "loope") || !strcmp(mnem, "loopz"))
		do_loop(&a, n, 0xe1);
	else if (!strcmp(mnem, "loopne") || !strcmp(mnem, "loopnz"))
		do_loop(&a, n, 0xe0);
	else if (!strcmp(mnem, "jcxz"))
		do_loop(&a, n, 0xe3);
	else if (!strcmp(mnem, "ret")) {
		if (n == 1 && isi(&a)) {
			outb(0xc2);
			emitimm(&a, 16);
		} else
			outb(0xc3);
	} else if (!strcmp(mnem, "retf")) {
		if (n == 1 && isi(&a)) {
			outb(0xca);
			emitimm(&a, 16);
		} else
			outb(0xcb);
	} else if (!strcmp(mnem, "int")) {
		if (n != 1 || !isi(&a))
			bad("int needs a number");
		else {
			outb(0xcd);
			emitimm(&a, 8);
		}
	} else if (!strcmp(mnem, "enter")) {
		cpuneed(1, mnem);
		if (n != 2 || !isi(&a) || !isi(&b))
			bad("enter needs two numbers");
		else {
			outb(0xc8);
			emitimm(&a, 16);
			emitimm(&b, 8);
		}
	} else if (!strcmp(mnem, "bound")) {
		cpuneed(1, mnem);
		if (n != 2 || !isr16(&a) || !ism(&b))
			bad("bad bound");
		else {
			outb(0x62);
			modrm(&b, a.reg);
		}
	} else if (!strcmp(mnem, "arpl")) {
		cpuneed(2, mnem);
		if (n != 2 || !rm(&a) || !isr16(&b))
			bad("bad arpl");
		else {
			outb(0x63);
			modrm(&a, b.reg);
		}
	} else if (!strcmp(mnem, "lar") || !strcmp(mnem, "lsl")) {
		cpuneed(2, mnem);
		if (n != 2 || !isr16(&a) || !rm(&b))
			bad("bad lar/lsl");
		else {
			outb(0x0f);
			outb(mnem[1] == 'a' ? 0x02 : 0x03);
			modrm(&b, a.reg);
		}
	} else if (!strcmp(mnem, "in") || !strcmp(mnem, "out")) {
		struct op *acc, *port;
		int isin, s;

		isin = mnem[0] == 'i';
		acc = isin ? &a : &b;
		port = isin ? &b : &a;
		if (n != 2 || !isr(acc) || acc->reg != 0)
			bad("in/out need al or ax");
		else {
			s = acc->size;
			if (isr(port) && port->reg == 2)
				outb((isin ? 0xec : 0xee) + (s == 8 ? 0 : 1));
			else if (isi(port)) {
				outb((isin ? 0xe4 : 0xe6) + (s == 8 ? 0 : 1));
				emitimm(port, 8);
			} else
				bad("bad in/out port");
		}
	} else
		bad("unknown instruction");
	return (here() - start);
}
