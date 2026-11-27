/*
 *  C compiler
 */

#include "c1.h"

degree(t)
register union tree *t;
{
	register union tree *t1;

	if (t==NULL || t->t.op==0)
		return(0);
	if (t->t.op == CON)
		return(-3);
	if (t->t.op == AMPER)
		return(-2);
	if (t->t.op==ITOL) {
		if ((t1 = isconstant(t)) && (t1->c.value>=0 || uns(t1)))
			return(-2);
		if (uns(t1 = t->t.tr1) && opdope[t1->t.op]&LEAF)
			return(-1);
	}
	if ((opdope[t->t.op] & LEAF) != 0) {
		if (t->t.type==CHAR || t->t.type==UNCHAR || t->t.type==FLOAT)
			return(1);
		return(0);
	}
	return(t->t.degree);
}

/*
 * Print an operand, in nasm syntax.
 *
 * flag is as on the PDP-11: more than 10 (A1+ in the tables) asks for
 * the second word of a long, which on the 286 is the high word, at +2
 * (docs/ABI.md section 2).  A double's words above it are A1++ (+4) and
 * A1+++ (+6): flag counts the 2-byte steps past the first word.  A
 * memory operand always carries its size, so that nasm never has to
 * guess it from a register that is not there.
 *
 * An expression of function type is a code address: a function's name
 * prints as the bare symbol, for "call _f", and *fp as the word fp
 * holds, for "call word [_fp]".  Otherwise the PDP-11's deferred mode,
 * *x, has no 286 form; dcalc() does not offer it to the tables.
 */
pname(p, flag)
register union tree *p;
{
	register tint i;	/* a target offset: +2 wraps at 16 bits */

	if ((p->t.type&XTYPE) == FUNC) {
		if (p->t.op==NAME && (p->n.class==EXTERN || p->n.class==STATIC)) {
			pbase(p);
			return;
		}
		if (p->t.op==STAR) {
			p = p->t.tr1;
			goto loop;
		}
		/*
		 * *r for a register variable r, which unoptim() has made
		 * an offset of 0 from r: the code address is r itself.
		 */
		if (p->t.op==NAME && p->n.class==OFFS && p->n.offset==0) {
			printf("%s", regname[p->n.regno]);
			return;
		}
	}
loop:
	switch(p->t.op) {

	case LCON:
		printf("%d", flag<=10? (tint)p->l.lvalue: (tint)(p->l.lvalue>>16));
		return;

	case SFCON:
	case CON:
		psoct(p->c.value);
		return;

	case FCON:
		printf("%s [L%d", psize(p),
			(p->c.value>0? p->c.value: -p->c.value));
		if (flag>10)
			poffs((tint)((flag-99)*2));
		putchar(']');
		return;

	case NAME:
		i = p->n.offset;
		if (flag>10)
			i += (flag-99)*2;
		if (p->n.class==REG) {
			if (i)
				error("Illegal use of register");
			printf("%s", regname[p->n.nloc]);
			return;
		}
		printf("%s [", psize(p));
		switch(p->n.class) {

		case SOFFS:
		case XOFFS:
			printf("%s+", regname[p->n.regno]);
			pbase(p);
			break;

		case OFFS:
			printf("%s", regname[p->n.regno]);
			break;

		case EXTERN:
		case STATIC:
			pbase(p);
			break;

		default:
			error("Compiler error: pname");
		}
		poffs(i);
		putchar(']');
		return;

	case AMPER:
		p = p->t.tr1;
		if (p->t.op==NAME && (p->n.class==EXTERN || p->n.class==STATIC)) {
			pbase(p);
			poffs(p->n.offset);
			return;
		}
		error("Illegal use of register");
		return;

	case STAR:
		/* an absolute address */
		if (p->t.tr1->t.op==CON) {
			printf("%s [", psize(p));
			psoct(p->t.tr1->c.value);
			putchar(']');
			return;
		}
	}
	error("compiler error: bad pname");
}

/*
 * The address of an operand, as an expression a helper can be given or
 * an lea can use: pname prints "word [<what this prints>]".  whole says
 * the pointer of a %n* operand was pushed as it stands (SS*, or FS* when
 * the table says so), and then there is no constant part to add.
 */
void
paddr(p, flag, whole)
register union tree *p;
{
	register tint i;

	switch (p->t.op) {

	case FCON:
		printf("L%d", (p->c.value>0? p->c.value: -p->c.value));
		return;

	case NAME:
		i = p->n.offset;
		if (flag>10)
			i += (flag-99)*2;
		switch (p->n.class) {

		case REG:
			printf("%s", regname[p->n.nloc]);
			return;

		case SOFFS:
		case XOFFS:
			printf("%s+", regname[p->n.regno]);
			pbase(p);
			poffs(i);
			return;

		case OFFS:
			printf("%s", regname[p->n.regno]);
			poffs(i);
			return;

		case EXTERN:
		case STATIC:
			pbase(p);
			poffs(i);
			return;
		}
		break;

	case AMPER:
		p = p->t.tr1;
		if (p->t.op==NAME && (p->n.class==EXTERN || p->n.class==STATIC)) {
			pbase(p);
			poffs(p->n.offset);
			return;
		}
		break;

	case STAR:
		if (p->t.tr1->t.op==CON) {
			psoct(p->t.tr1->c.value);
			return;
		}
		/* through bx, where Q put the pointer, and its constant part */
		printf("bx");
		if (!whole && collcon(p->t.tr1)) {
			p = p->t.tr1->t.tr2;
			if (p->t.op==CON)
				poffs(p->c.value);
			else if (p->t.op==AMPER) {
				putchar('+');
				pname(p, 0);
			}
		}
		return;
	}
	error("Compiler error: paddr");
}

/*
 * Push the address of operand p, for a helper: the assembler can push a
 * constant address, and for a %n* operand the pointer is in bx, which is
 * free to be adjusted.  So no register c1 is holding a value in is
 * touched.
 */
void
pushadr(p, whole)
register union tree *p;
{
	register union tree *q;

	if (p->t.op==STAR && p->t.tr1->t.op!=CON) {
		if (!whole && collcon(p->t.tr1)) {
			q = p->t.tr1->t.tr2;
			if (q->t.op==CON) {
				if (q->c.value)
					printf("add\tbx,%d\n", (tint)q->c.value);
			} else if (q->t.op==AMPER) {
				printf("add\tbx,");
				pname(q, 0);
				putchar('\n');
			}
		}
		printf("push\tbx\n");
		return;
	}
	if (p->t.op==NAME && (p->n.class==OFFS || p->n.class==SOFFS
	   || p->n.class==XOFFS)) {
		/* an address in a register: bx, which no value is kept in */
		printf("lea\tbx,[");
		paddr(p, 0, whole);
		printf("]\npush\tbx\n");
		return;
	}
	printf("push\tword ");
	paddr(p, 0, whole);
	putchar('\n');
}

/*
 * The size word for a memory operand of the type of p.
 */
char *
psize(p)
register union tree *p;
{
	if (p->t.type==CHAR || p->t.type==UNCHAR)
		return("byte");
	return("word");
}

/*
 * An offset added to an address, signed: nothing for 0.
 */
poffs(i)
{
	if (i > 0)
		printf("+%d", i);
	else if (i < 0)
		printf("%d", i);
}

pbase(p)
register union tree *p;
{

	if (p->n.class==SOFFS || p->n.class==STATIC)
		printf("L%d", p->n.nloc);
	else
		printf("%s", p->x.name);
}

xdcalc(p, nrleft)
register union tree *p;
{
	register d;

	if (p==NULL)
		return(0);
	d = dcalc(p, nrleft);
	if (d<20 && (p->t.type==CHAR || p->t.type==UNCHAR)) {
		if (nrleft>=1)
			d = 20;
		else
			d = 24;
	}
	return(d);
}

dcalc(p, nrleft)
register union tree *p;
{
	register union tree *p1;

	if (p==NULL)
		return(0);
	switch (p->t.op) {

	/*
	 * A name in memory is addressable, 12; a register variable 9.
	 * (On the PDP-11 this fell through to the case below, when every
	 * case there was 12.)
	 */
	case NAME:
		if (p->n.class==REG && p->n.type!=CHAR && p->n.type!=UNCHAR)
			return(9);
		return(12);

	/*
	 * On the 286 any constant is an immediate: a negative one, an
	 * address and each half of a long, all class c (8).  On the PDP-11
	 * a negative constant or an address cost a word, as memory did.
	 */
	case AMPER:
	case LCON:
		return(8);

	case FCON:
	case AUTOI:
	case AUTOD:
		return(12);

	case CON:
	case SFCON:
		if (p->c.value==0)
			return(4);
		if (p->c.value==1)
			return(5);
		return(8);

	case STAR:
		/*
		 * The 286 has no deferred mode: *x is addressable only as
		 * an absolute address, or as a code address in a call
		 * through a pointer held in memory.
		 */
		p1 = p->t.tr1;
		if (p1->t.op==CON
		 || (p->t.type&XTYPE)==FUNC && p1->t.op==NAME && p1->n.class!=REG)
			if (p->t.type!=LONG && p->t.type!=UNLONG)
				return(12);
	}
	if (p->t.type==LONG || p->t.type==UNLONG)
		nrleft--;
	return(p->t.degree <= nrleft? 20: 24);
}

notcompat(p, ast, deg, op)
register union tree *p;
{
	unsigned register at, st;

	at = p->t.type;
	/*
	 * an e or n UNCHAR is to be considered an UNSIGNED,
	 * as long as it is not pointed to.
	 */
	if (at==UNCHAR && deg<0100 && deg>=20)
		at = UNSIGN;
	st = ast;
	if (st==0)		/* word, byte */
		return(at!=CHAR && at!=INT && at!=UNSIGN && at<PTR);
	if (st==1)		/* word */
		return(at!=INT && at!=UNSIGN && at<PTR);
	if (st==9 && (at&XTYPE))
		return(0);
	st -= 2;
	if ((at&(~(TYPE+XTYPE))) != 0)
		at = 020;
	if ((at&(~TYPE)) != 0)
		at = at&TYPE | 020;
	if (st==FLOAT && at==DOUBLE)
		at = FLOAT;
	if (p->t.op==NAME && p->n.class==REG && op==ASSIGN && st==CHAR)
		return(0);
	return(st != at);
}

prins(op, c, itable, lbl)
struct instab *itable;
{
	extern char	jmijne[];
	register struct instab	*insp;
	register char	*ip;
	register int	skip;

	skip = 0;
	for (insp = itable; insp->iop != 0; insp++) {
		if (insp->iop == op) {
			ip = c ? insp->str2: insp->str1;
			if (!ip)
				break;
			if (ip != jmijne) {
				printf(ip, lbl);
			}
			else {
				skip = isn++;
				printf(ip, skip);
			}
			return(skip);
		}
	}
	error("No match' for op %d", op);
 	return(skip);
}

collcon(p)
register union tree *p;
{
	register op;

	if (p==NULL)
		return(0);
	/* the PDP-11's *x(r) is deferred, which the 286 has not */
	if (p->t.op==STAR)
		return(0);
	if (p->t.op==PLUS) {
		op = p->t.tr2->t.op;
		if (op==CON || op==AMPER)
			return(1);
	}
	return(0);
}

isfloat(t)
register union tree *t;
{

	if ((opdope[t->t.op]&RELAT)!=0)
		t = t->t.tr1;
	if (t->t.type==FLOAT || t->t.type==DOUBLE) {
		nfloat = 1;
		return('f');
	}
	return(0);
}

/*
 * The PDP-11 multiplied in an odd register and divided in an even/odd
 * pair, and oddreg() moved reg up to suit.  The 286's fixed registers are
 * handled by the code tables (muldiv() and shiftn() in c10.c), so reg is
 * left where it is.
 */
oddreg(t, reg)
register union tree *t;
register reg;
{

	return(reg);
	if (!isfloat(t)) {
		if (opdope[t->t.op]&RELAT) {
			if (t->t.tr1->t.type==LONG || t->t.tr1->t.type==UNLONG)
				return((reg+1) & ~01);
			return(reg);
		}
		switch(t->t.op) {
		case ULLSHIFT:
		case UASLSHL:
		case LLSHIFT:
		case ASLSHL:
		case PTOI:
			return((reg+1)&~01);

		case DIVIDE:
		case MOD:
		case ASDIV:
		case ASMOD:
		case ULSH:
		case ASULSH:
			reg++;

		case TIMES:
		case ASTIMES:
			return(reg|1);
		}
	}
	return(reg);
}

arlength(t)
{
	if (t>=PTR)
		return(2);
	switch(t) {

	case INT:
	case CHAR:
	case UNSIGN:
	case UNCHAR:
		return(2);

	case UNLONG:
	case LONG:
		return(4);

	case FLOAT:
	case DOUBLE:
		return(8);
	}
	error("botch: peculiar type %d", t);
	return(1024);
}

/*
 * Strings for switch code.
 */

/*
 * Modified Memorial day May 80 to uniquely identify switch tables
 * (as on Vax) so a shell script can optionally include them in RO code.
 * This is useful in overlays to reduce the size of data space load.
 * wfj 5/80 
 */
/*
 * The value switched on is in r0, ax; these may use bx, cx and dx.  The
 * jump tables are in the data segment, as upstream's: their entries are
 * code addresses, read through ds.
 */
char	dirsw[] = {"\
cmp	ax,%u\n\
ja	L%d\n\
mov	bx,ax\n\
shl	bx,1\n\
jmp	word [L%d+bx]\n\
section	.data\n\
L%d:\
" };

char	hashsw[] = {"\
xor	dx,dx\n\
mov	cx,%u\n\
div	cx\n\
mov	bx,dx\n\
shl	bx,1\n\
jmp	word [L%d+bx]\n\
section	.data\n\
L%d:\
"};

/*
 * If the unsigned casts below won't compile,
 * try using the calls to lrem and ldiv.
 */

pswitch(afp, alp, deflab)
struct swtab *afp, *alp;
{
	int ncase, i, j, tabs, worst, best, range;
	register struct swtab *swp, *fp, *lp;
	int *poctab;

	fp = afp;
	lp = alp;
	if (fp==lp) {
		printf("jmp	L%d\n", deflab);
		return;
	}
	isn++;
	if (sort(fp, lp))
		return;
	ncase = lp-fp;
	lp--;
	range = (tint)(lp->swval - fp->swval);	/* wraps, as on the target */
	/* direct switch */
	if (range>0 && range <= 3*ncase) {
		if (fp->swval)
			printf("sub	ax,%d\n", fp->swval);
		printf(dirsw, UNS(range), deflab, isn, isn);
		isn++;
		for (i=fp->swval; ; i++) {
			if (i==fp->swval) {
				printf("dw	L%d\n", fp->swlab);
				if (fp==lp)
					break;
				fp++;
			} else
				printf("dw	L%d\n", deflab);
		}
		printf("section	.text\n");
		return;
	}
	/* simple switch */
	if (ncase<10) {
		for (fp = afp; fp<=lp; fp++)
			breq(fp->swval, fp->swlab);
		printf("jmp	L%d\n", deflab);
		return;
	}
	/* hash switch */
	best = 077777;
	poctab = (int *)getblk(((ncase+2)/2) * sizeof(*poctab));
	for (i=ncase/4; i<=ncase/2; i++) {
		for (j=0; j<i; j++)
			poctab[j] = 0;
		for (swp=fp; swp<=lp; swp++)
			/* lrem(0, swp->swval, i) */
			poctab[(tuint)swp->swval%i]++;
		worst = 0;
		for (j=0; j<i; j++)
			if (poctab[j]>worst)
				worst = poctab[j];
		if (i*worst < best) {
			tabs = i;
			best = i*worst;
		}
	}
	i = isn++;
	printf(hashsw, UNS(tabs), i, i);
	isn++;
	for (i=0; i<tabs; i++)
		printf("dw	L%d\n", isn+i);
	printf("section	.text\n");
	for (i=0; i<tabs; i++) {
		printf("L%d:", isn++);
		for (swp=fp; swp<=lp; swp++) {
			/* lrem(0, swp->swval, tabs) */
			if ((tuint)swp->swval%tabs == i) {
				/* ldiv(0, swp->swval, tabs) */
				breq((int)((tuint)swp->swval/tabs), swp->swlab);
			}
		}
		printf("jmp	L%d\n", deflab);
	}
}

breq(v, l)
{
	if (v==0)
		printf("test	ax,ax\n");
	else
		printf("cmp	ax,%d\n", v);
	printf("je	L%d\n", l);
}

sort(afp, alp)
struct swtab *afp, *alp;
{
	register struct swtab *cp, *fp, *lp;
	int intch, t;

	fp = afp;
	lp = alp;
	while (fp < --lp) {
		intch = 0;
		for (cp=fp; cp<lp; cp++) {
			if (cp->swval == cp[1].swval) {
				error("Duplicate case (%d)", cp->swval);
				return(1);
			}
			if (cp->swval > cp[1].swval) {
				intch++;
				t = cp->swval;
				cp->swval = cp[1].swval;
				cp[1].swval = t;
				t = cp->swlab;
				cp->swlab = cp[1].swlab;
				cp[1].swlab = t;
			}
		}
		if (intch==0)
			break;
	}
	return(0);
}

ispow2(tree)
register union tree *tree;
{
	register int d;

	if (!isfloat(tree) && tree->t.tr2->t.op==CON) {
		d = tree->t.tr2->c.value;
		if (d>1 && (d&(d-1))==0)
			return(d);
	}
	return(0);
}

union tree *
pow2(tree)
register union tree *tree;
{
	register int d, i;

	if (d = ispow2(tree)) {
		for (i=0; (d>>=1)!=0; i++);
		tree->t.tr2->c.value = i;
		switch (tree->t.op) {

		case TIMES:
			tree->t.op = LSHIFT;
			break;

		case ASTIMES:
			tree->t.op = ASLSH;
			break;

		case PTOI:
			if (i==1 && tree->t.tr1->t.op==MINUS && !isconstant(tree->t.tr1->t.tr2)) {
				tree->t.op = PTOI1;
				tree->t.tr1 = tnode(LTOI, INT, tree->t.tr1, TNULL);
				return(optim(tree));
			}
			/*
			 * The long difference shifted right by i, signed:
			 * the PDP-11 shifted it left by -i.
			 */
			tree->t.op = RSHIFT;
			i = tree->t.type;
			tree->t.type = LONG;
			tree = tnode(LTOI, i, tree, TNULL);
			break;

		/* uns(x)/2^i is x>>i, shr, ULSH on the 286 */
		case DIVIDE:
			tree->t.op = ULSH;
			break;

		case ASDIV:
			tree->t.op = ASULSH;
			break;

		case MOD:
			tree->t.op = AND;
			tree->t.tr2->c.value = (1<<i)-1;
			break;

		case ASMOD:
			tree->t.op = ASAND;
			tree->t.tr2->c.value = (1<<i)-1;
			break;

		default:
			error("pow2 botch");
		}
		tree = optim(tree);
	}
	return(tree);
}

cbranch(atree, lbl, cond, reg)
union tree *atree;
register lbl, reg;
{
	int l1, op;
	register union tree *tree;

again:
	if ((tree=atree)==NULL)
		return;
	switch(tree->t.op) {

	case LOGAND:
		if (cond) {
			cbranch(tree->t.tr1, l1=isn++, 0, reg);
			cbranch(tree->t.tr2, lbl, 1, reg);
			label(l1);
		} else {
			cbranch(tree->t.tr1, lbl, 0, reg);
			cbranch(tree->t.tr2, lbl, 0, reg);
		}
		return;

	case LOGOR:
		if (cond) {
			cbranch(tree->t.tr1, lbl, 1, reg);
			cbranch(tree->t.tr2, lbl, 1, reg);
		} else {
			cbranch(tree->t.tr1, l1=isn++, 1, reg);
			cbranch(tree->t.tr2, lbl, 0, reg);
			label(l1);
		}
		return;

	case EXCLA:
		cbranch(tree->t.tr1, lbl, !cond, reg);
		return;

	case SEQNC:
		rcexpr(tree->t.tr1, efftab, reg);
		atree = tree->t.tr2;
		goto again;

	case ITOL:
		tree = tree->t.tr1;
		break;

	case QUEST:
		l1 = isn;
		isn += 2;
		cbranch(tree->t.tr1, l1, 0, reg);
		cbranch(tree->t.tr2->t.tr1, lbl, cond, reg);
		branch(l1+1, 0, 0);
		label(l1);
		cbranch(tree->t.tr2->t.tr2, lbl, cond, reg);
		label(l1+1);
		return;

	}
	op = tree->t.op;
	if (opdope[op]&RELAT
	 && tree->t.tr1->t.op==ITOL && tree->t.tr2->t.op==ITOL
	 && uns(tree->t.tr1->t.tr1) == uns(tree->t.tr2->t.tr1)) {
		tree->t.tr1 = tree->t.tr1->t.tr1;
		tree->t.tr2 = tree->t.tr2->t.tr1;
		if (op>=LESSEQ && op<=GREAT
		 && uns(tree->t.tr1))
			tree->t.op = op = op+LESSEQP-LESSEQ;
	}
	if (tree->t.type==LONG || tree->t.type==UNLONG
	  || opdope[op]&RELAT&&(tree->t.tr1->t.type==LONG || tree->t.tr1->t.type==UNLONG)) {
		longrel(tree, lbl, cond, reg);
		return;
	}
	rcexpr(tree, cctab, reg);
	op = tree->t.op;
	if ((opdope[op]&RELAT)==0)
		op = NEQUAL;
	else {
		/*
		 * The PDP-11's tables compared as "cmp A2,A1", whose flags
		 * are those of A2-A1, and the relation was swapped here to
		 * match.  The 286's tables compare as "cmp A1,A2".
		 */
		l1 = tree->t.tr2->t.op;
		if ((l1==CON || l1==SFCON) && tree->t.tr2->c.value==0)
			op += 200;		/* special for ptr tests */
	}
	/*
	 * A comparison of floats is a call to fcmp, whose sign in ax the
	 * table leaves the flags from (the = macro), as an int's cmp does.
	 */
	branch(lbl, op, !cond);
}

branch(lbl, aop, c)
{
	register int	op,
			skip;

	if(op = aop) {
		skip = prins(op, c, branchtab, lbl);
	} else {
		printf("jmp");
		skip = 0;
	}
	if (skip)
		printf("\tL%d\nL%d:\n", lbl, skip);
	else
		printf("\tL%d\n", lbl);
}

longrel(atree, lbl, cond, reg)
union tree *atree;
{
	int xl1, xl2, xo, xz;
	register int op, isrel;
	register union tree *tree;

	if (reg&01)
		reg++;
	reorder(&atree, cctab, reg);
	tree = atree;
	isrel = 0;
	if (opdope[tree->t.op]&RELAT) {
		isrel++;
		op = tree->t.op;
	} else
		op = NEQUAL;
	if (!cond)
		op = notrel[op-EQUAL];
	xl1 = xlab1;
	xl2 = xlab2;
	xo = xop;
	xlab1 = lbl;
	xlab2 = 0;
	xop = op;
	xz = xzero;
	xzero = !isrel || (tree->t.tr2->t.op==ITOL && tree->t.tr2->t.tr1->t.op==CON
		&& tree->t.tr2->t.tr1->c.value==0);
	if (tree->t.op==AND)
		tree->t.op = TAND;
	/*
	 * Otherwise the long is computed into registers and tested for
	 * zero: or-ing its halves sets the zero flag (the PDP-11's
	 * ashc $0 set the sign flag as well; here op is only == or !=).
	 */
	if (cexpr(tree, cctab, reg) < 0) {
		if (op != EQUAL && op != NEQUAL)
			error("compiler error: long relation %d", op);
		reg = rcexpr(tree, regtab, reg);
		printf("mov\tbx,%s\nor\tbx,%s\n", regname[reg+1], regname[reg]);
		branch(xlab1, op, 0);
	}
	xlab1 = xl1;
	xlab2 = xl2;
	xop = xo;
	xzero = xz;
}

/*
 * Tables for finding out how best to do long comparisons.
 * First dimen is whether or not the comparison is with 0.
 * Second is which test: e.g. a>b->
 *	cmp	a,b
 *	bgt	YES		(first)
 *	blt	NO		(second)
 *	cmp	a+2,b+2
 *	bhi	YES		(third)
 *  NO:	...
 * Note some tests may not be needed.
 *
 * EQUAL = 60
 * NEQUAL= 61
 * LESSEQ= 62
 * LESS  = 63
 * GREATEQ=64
 * GREAT  =65
 * LESSEQP=66
 * LESSP  =67
 * GREATQP=68
 * GREATP =69
 *
 * Third dimension (lrtab[][][x]) indexed by "x - EQUAL".
 */
char	lrtab[2][3][10] = {
	0, NEQUAL, LESS, LESS, GREAT, GREAT, LESSP, LESSP, GREATP, GREATP,
	NEQUAL,	0, GREAT, GREAT, LESS, LESS, GREATP, GREATP, LESSP, LESSP,
	EQUAL,NEQUAL,LESSEQP,LESSP, GREATQP,GREATP,LESSEQP,LESSP,GREATQP,GREATP,

	0, NEQUAL, LESS, LESS,	GREATEQ,GREAT, LESSP, LESSP, GREATQP, GREATP,
	NEQUAL,	0, GREAT, 0, 0,	LESS, GREATP, 0, 0, LESSP,
	EQUAL,	NEQUAL,	EQUAL,	0, 0, NEQUAL, EQUAL, 0, 0, NEQUAL,
};

xlongrel(f)
{
	register int op, bno;

	op = xop;
	if (f==0) {
		if (bno = lrtab[xzero][0][op-EQUAL])
			branch(xlab1, bno, 0);
		if (bno = lrtab[xzero][1][op-EQUAL]) {
			xlab2 = isn++;
			branch(xlab2, bno, 0);
		}
		if (lrtab[xzero][2][op-EQUAL]==0)
			return(1);
	} else {
		branch(xlab1, lrtab[xzero][2][op-EQUAL], 0);
		if (xlab2)
			label(xlab2);
	}
	return(0);
}

/* on a line of its own: nasm takes one label to a line */
label(l)
{
	printf("L%d:\n", l);
}

popstk(a)
{
	if (a)
		printf("add	sp,%d\n", UNS(a));
}

werror(s)
char *s;
{

	fprintf(stderr, "%d: %s\n",line,s);
}

#ifdef	CCHOST
int
error(char *s, ...)
{
	va_list ap;

	nerror++;
	fprintf(stderr, "%d: ", line);
	va_start(ap, s);
	vfprintf(stderr, s, ap);
	va_end(ap);
	putc('\n', stderr);
	return(0);
}
#else
/* VARARGS1 */
error(s, p1, p2, p3, p4, p5, p6)
char *s;
{

	nerror++;
	fprintf(stderr, "%d: ", line);
	fprintf(stderr, s, p1, p2, p3, p4, p5, p6);
	putc('\n', stderr);
}
#endif

psoct(an)
{
	register int n;
	register char *sign;

	/* a target int, in decimal */
	sign = "";
	n = (tint)an;
	printf("%s%d", sign, n);
}

/*
 * Read in an intermediate file.
 */
#define	STKS	100
static outname();

getree()
{
	union tree *expstack[STKS], **sp;
	register union tree *tp;
	union tree *p1;
	register int t, op;
	char s[80];		/* big for asm() stuff & long variable names */
	struct swtab *swp;
	long outloc;
	int lbl, cond, lbl2, lbl3;
	double atof();

	curbase = funcbase;
	sp = expstack;
	for (;;) {
		if (sp >= &expstack[STKS])
			error("Stack overflow botch");
		op = geti();
		if ((op&0177400) != 0177000) {
			error("Intermediate file error");
			exit(1);
		}
		lbl = 0;
		switch(op &= 0377) {

	case SINIT:
		printf("dw	%u\n", UNS(geti()));
		break;

	case EOFC:
		return;

	case BDATA:
		if (geti() == 1) {
			printf("db	");
			for (;;)  {
				printf("%u", UNS(geti()));
				if (geti() != 1)
					break;
				printf(",");
			}
			printf("\n");
		}
		break;

	case PROG:
		section('t');
		break;

	case DATA:
		section('d');
		break;

	case BSS:
		section('b');
		break;

	case SYMDEF:
		outname(s);
		if (*s)		/* c0 sends an empty one as a marker */
			printf("global\t%s\n", s);
		sfuncr.nloc = 0;
		break;

	case RETRN:
		printf("jmp\tcret\n");
		break;

	case CSPACE:
		outname(s);
		defname(s);
		printf("common\t%s %u\n", s, UNS(geti()));
		break;

	/* in the data segment space is zeros; in bss it is only reserved */
	case SSPACE:
		t = geti();
		if (cursect=='b')
			printf("resb\t%u\n", UNS(t));
		else
			printf("times\t%u db 0\n", UNS(t));
		totspace += (tuint)t;
		break;

	case EVEN:
		if (cursect=='b')
			printf("alignb\t2\n");
		else
			printf("align\t2, db 0\n");
		break;

	/* the prologue: docs/ABI.md section 4 */
	case SAVE:
		printf("push\tbp\nmov\tbp,sp\npush\tsi\npush\tdi\n");
		break;

	case SETSTK:
		t = geti();
		if (t != 0)
			printf("sub\tsp,%u\n", UNS(t));
		break;

	case PROFIL:
		t = geti();
		outname(s);
		printf("mov\tax,L%d\ncall\tmcount\n", t);
		printf("section\t.data\nL%d:\tdw\t%s+1\nsection\t.text\n", t, s);
		refname("mcount");
		break;

	case ASSEM:
		outname(s);
		printf("%s\n", s);
		break;

	/*
	 * Where locals live, for a debugger.  The PDP-11's as kept these
	 * as ~name symbols; here they are comments.
	 */
	case SNAME:
		outname(s);
		printf("; %s = L%d\n", s+1, geti());
		break;

	case ANAME:
		outname(s);
		printf("; %s = [bp%+d]\n", s+1, geti());
		break;

	case RNAME:
		outname(s);
		printf("; %s = %s\n", s+1, regname[geti()]);
		break;

	case SWIT:
		t = geti();
		line = geti();
		curbase = funcbase;
		while(swp=(struct swtab *)getblk(sizeof(*swp)), swp->swlab = geti())
			swp->swval = geti();
		pswitch((struct swtab *)funcbase, swp, t);
		break;

	case C3BRANCH:		/* for fortran [sic] */
		lbl = geti();
		lbl2 = geti();
		lbl3 = geti();
		goto xpr;

	case CBRANCH:
		lbl = geti();
		cond = geti();

	case EXPR:
	xpr:
		line = geti();
		if (sp != &expstack[1]) {
			error("Expression input botch");
			exit(1);
		}
		--sp;
		regpanic = 0;
		if (setjmp(jmpbuf)) {
			regpanic = 10;
			fseek(stdout, outloc, 0);
		}
		nstack = 0;
		panicposs = 0;
		*sp = tp = optim(*sp);
		if (regpanic==0 && panicposs)
			outloc = ftell(stdout);
		if (op==CBRANCH)
			cbranch(tp, lbl, cond, 0);
		else if (op==EXPR)
			rcexpr(tp, efftab, 0);
		else {
			/*
			 * Fortran's three-way branch: lbl if negative, lbl2
			 * if zero, lbl3 if positive.  A long's sign is its
			 * high word's; with that zero, the low word decides
			 * only zero or positive.
			 */
			if (tp->t.type==LONG || tp->t.type==UNLONG) {
				rcexpr(tnode(RFORCE, tp->t.type, tp, TNULL), efftab, 0);
				printf("cmp\tdx,0\njg\tL%d\njl\tL%d\n", lbl3, lbl);
				printf("test\tax,ax\njne\tL%d\njmp\tL%d\n", lbl3, lbl2);
			} else {
				rcexpr(tp, cctab, 0);
				printf("jg\tL%d\n", lbl3);
				printf("jl\tL%d\njmp\tL%d\n", lbl, lbl2);
			}
		}
		curbase = funcbase;
		break;

	case NAME:
		t = geti();
		if (t==EXTERN) {
			tp = getblk(sizeof(struct xtname));
			tp->t.type = geti();
			outname(s);
			tp->x.name = (char *)getblk(strlen(s) + 1);
			strcpy(tp->x.name, s);
			refname(s);
		} else {
			tp = getblk(sizeof(struct tname));
			tp->t.type = geti();
			tp->n.nloc = geti();
		}
		tp->t.op = NAME;
		tp->n.class = t;
		tp->n.regno = 0;
		tp->n.offset = 0;
		*sp++ = tp;
		break;

	case CON:
		t = geti();
		*sp++ = tconst(geti(), t);
		break;

	case LCON:
		geti();	/* ignore type, assume long */
		t = geti();
		op = geti();
		if (t==0 && op>=0 || t == -1 && op<0) {
			*sp++ = tnode(ITOL, LONG, tconst(op, INT), TNULL);
			break;
		}
		tp = getblk(sizeof(struct lconst));
		tp->t.op = LCON;
		tp->t.type = LONG;
		tp->l.lvalue = ((tlong)t<<16) + UNS(op);	/* nonportable */
		*sp++ = tp;
		break;

	case FCON:
		t = geti();
		outname(s);
		tp = getblk(sizeof(struct ftconst));
		tp->t.op = FCON;
		tp->t.type = t;
		tp->f.value = isn++;
		tp->f.fvalue = atof(s);
		*sp++ = tp;
		break;

	case FSEL:
		tp = tnode(FSEL, geti(), *--sp, TNULL);
		t = geti();
		tp->t.tr2 = tnode(COMMA, INT, tconst(geti(), INT), tconst(t, INT));
		if (tp->t.tr2->t.tr1->c.value==16)
			tp = paint(tp->t.tr1, tp->t.type);
		*sp++ = tp;
		break;

	case STRASG:
		tp = getblk(sizeof(struct fasgn));
		tp->t.op = STRASG;
		tp->t.type = geti();
		tp->F.mask = geti();
		tp->t.tr1 = *--sp;
		tp->t.tr2 = NULL;
		*sp++ = tp;
		break;

	case NULLOP:
		*sp++ = tnode(0, 0, TNULL, TNULL);
		break;

	case LABEL:
		label(geti());
		break;

	case NLABEL:
		outname(s);
		defname(s);
		printf("%s:\n", s);
		break;

	case RLABEL:
		outname(s);
		defname(s);
		printf("%s:\n", s);
		break;

	case BRANCH:
		branch(geti(), 0, 0);
		break;

	/* registers below the lowest register variable; never si or di */
	case SETREG:
		nreg = geti()-1;
		if (nreg > NSCRATCH-1)
			nreg = NSCRATCH-1;
		break;

	default:
		if (opdope[op]&BINARY) {
			if (sp < &expstack[1]) {
				error("Binary expression botch");
				exit(1);
			}
			/*
			 * Pop the right operand, then the left, push the node.
			 * This was *sp++ = tnode(op, geti(), *--sp, tp), which
			 * modifies sp twice; the PDP-11 compiler happened to
			 * evaluate the arguments first.
			 */
			tp = *--sp;
			p1 = *--sp;
			*sp++ = tnode(op, geti(), p1, tp);
		} else
			sp[-1] = tnode(op, geti(), sp[-1], TNULL);
		break;
	}
	}
}

geti()
{
	register short i;

	i = getchar() & 0xff;
	i |= (getchar() & 0xff) << 8;
	return(i);
}

/*
 * Switch sections, remembering which: SSPACE and EVEN are written
 * differently in bss, where nasm only reserves space.
 */
int	cursect = 't';

section(c)
{
	cursect = c;
	printf("section\t.%s\n", c=='t'? "text": c=='d'? "data": "bss");
}

/*
 * External names.  nasm wants an extern for every name a file refers to
 * and does not define, and refuses one for a name it does define; the
 * PDP-11's as took undefined names as external.  So c1 remembers each
 * name it sees referred to and each it sees defined, and doexterns()
 * declares the difference at the end of the file, with the helpers the
 * code tables call (helpers[] in c13.c).
 *
 * The names are kept in a fixed pool, as getblk's space is reused for
 * every expression.
 */
#define	NXNAMES	600
#define	XPOOL	8000
static	char	xpool[XPOOL];
static	char	*xpoolp = xpool;
static	char	*xname[NXNAMES];
static	char	xdef[NXNAMES];
static	int	nxname;

static
xlook(s, def)
char *s;
{
	register int i;

	for (i=0; i<nxname; i++)
		if (strcmp(xname[i], s) == 0)
			break;
	if (i==nxname) {
		if (nxname>=NXNAMES || xpoolp+strlen(s)+1 > xpool+XPOOL) {
			error("Too many external names");
			exit(1);
		}
		xname[nxname++] = strcpy(xpoolp, s);
		xpoolp += strlen(s)+1;
		xdef[i] = 0;
	}
	if (def)
		xdef[i] = 1;
}

defname(s)
char *s;
{
	xlook(s, 1);
}

refname(s)
char *s;
{
	xlook(s, 0);
}

doexterns()
{
	register int i;
	register char **hp;

	for (hp = helpers; *hp; hp++)
		refname(*hp);
	for (i=0; i<nxname; i++)
		if (!xdef[i])
			printf("extern\t%s\n", xname[i]);
}

static
outname(s)
register char *s;
{
	register int c;

	while (c = getchar())
		*s++ = c;
	*s++ = '\0';
}

strasg(atp)
union tree *atp;
{
	register union tree *tp;
	register nwords, i;

	nwords = atp->F.mask/sizeof(short);
	tp = atp->t.tr1;
	while (tp->t.op == SEQNC) {
		rcexpr(tp->t.tr1, efftab, 0);
		tp = tp->t.tr2;
	}
	if (tp->t.op != ASSIGN) {
		if (tp->t.op==RFORCE) {	/* function return */
			/* the static buffer of docs/ABI.md section 4 */
			if (sfuncr.nloc==0) {
				sfuncr.nloc = isn++;
				section('b');
				printf("L%d:\tresb\t%u\n", sfuncr.nloc,
					UNS(nwords*sizeof(short)));
				section('t');
			}
			atp->t.tr1 = tnode(ASSIGN, STRUCT, (union tree *)&sfuncr, tp->t.tr1);
			strasg(atp);
			printf("mov\tax,L%d\n", sfuncr.nloc);
			return;
		}
		if (tp->t.op==CALL) {
			rcexpr(tp, efftab, 0);
			return;
		}
		error("Illegal structure operation");
		return;
	}
	tp->t.tr2 = strfunc(tp->t.tr2);
	if (nwords==1)
		paint(tp, INT);
	else if (nwords==sizeof(short))
		paint(tp, LONG);
	else {
		if (tp->t.tr1->t.op!=NAME && tp->t.tr1->t.op!=STAR
		 || tp->t.tr2->t.op!=NAME && tp->t.tr2->t.op!=STAR) {
			error("unimplemented structure assignment");
			return;
		}
		tp->t.tr1 = tnode(AMPER, STRUCT+PTR, tp->t.tr1, TNULL);
		tp->t.tr2 = tnode(AMPER, STRUCT+PTR, tp->t.tr2, TNULL);
		tp->t.op = STRSET;
		tp->t.type = STRUCT+PTR;
		tp = optim(tp);
		/*
		 * STRSET (ci116) leaves the destination's address in ax and
		 * the source's in dx.  rep movsw copies from si to di, which
		 * are register variables, so they are kept around it; the
		 * direction flag is always clear (docs/ABI.md section 4).
		 */
		rcexpr(tp, efftab, 0);
		printf("push\tsi\npush\tdi\nmov\tdi,ax\nmov\tsi,dx\n");
		printf("mov\tcx,%u\nrep\tmovsw\npop\tdi\npop\tsi\n", UNS(nwords));
		return;
	}
	rcexpr(tp, efftab, 0);
}

/*
 * Reduce the degree-of-reference by one.
 * e.g. turn "ptr-to-int" into "int".
 */
decref(t)
register t;
{
	if ((t & ~TYPE) == 0) {
		error("Illegal indirection");
		return(t);
	}
	return(((unsigned)t>>TYLEN) & ~TYPE | t&TYPE);
}

/*
 * Increase the degree of reference by
 * one; e.g. turn "int" to "ptr-to-int".
 */
incref(t)
{
	return(((t&~TYPE)<<TYLEN) | (t&TYPE) | PTR);
}
