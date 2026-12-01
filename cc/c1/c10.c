/*
 *		C compiler, part 2
 * 
 * (long)btodb(l) produced 'no code table error for op: >>(17) type: 6'
 * allow both long and ulong at line ~341.  1996/6/19
*/

#if	!defined(lint) && defined(DOSCCS)
static	char	sccsid[] = "@(#)c10.c	2.1 (2.11BSD GTE) 10/4/94";
#endif

#include "c1.h"

#ifdef	DEBUG
#define	dbprint(op)	printf("	/ %s", opntab[op])
#else
#define	dbprint(op)	/* */
#endif

static int debug = 0;

char	maprel[] = {	EQUAL, NEQUAL, GREATEQ, GREAT, LESSEQ,
			LESS, GREATQP, GREATP, LESSEQP, LESSP
};

char	notrel[] = {	NEQUAL, EQUAL, GREAT, GREATEQ, LESS,
			LESSEQ, GREATP, GREATQP, LESSP, LESSEQP
};

int	cpu8086;

struct tconst czero = { CON, INT, 0};
struct tconst cone  = { CON, INT, 1};

struct tname sfuncr = { NAME, STRUCT, STATIC, 0, 0, 0 };

struct	table	*cregtab;

int	nreg	= NSCRATCH-1;
int	isn	= 10000;

main(argc, argv)
int	argc;
char	*argv[];
{
	char	buf1[BUFSIZ],
		buf2[BUFSIZ];
	int	i;

	if (argc<4) {
		error("Arg count");
		exit(1);
	}
	if (freopen(argv[1], "r", stdin)==NULL) {
		error("Missing temp file");
		exit(1);
	}
	setbuf(stdin,buf1);	/* sbrk problems */
	if ((freopen(argv[3], "w", stdout)) == NULL) {
		error("Can't create %s", argv[3]);
		exit(1);
	}
	for (i = 4; i < argc; i++)
		if (strcmp(argv[i], "-8086") == 0)
			cpu8086 = 1;
	setbuf(stdout,buf2);	/* sbrk problems */
	funcbase = curbase = coremax = sbrk(0);
	/* nasm, 16-bit x86 code */
	printf("cpu\t%s\nbits\t16\n", cpu8086 ? "8086" : "286");
	section('t');
	getree();
	/*
	 * nfloat says a floating-point operation was compiled; the helpers
	 * are in cc/lib286/float.s, which is linked with every program, so
	 * there is no flag to reference as there was on the PDP-11.
	 */
	/*
	 * tack on the string file.
	 */
	section('d');
	if (*argv[2] != '-') {
		if (freopen(argv[2], "r", stdin)==NULL) {
			error("Missing temp file");
			exit(1);
		}
		setbuf(stdin,buf1);	/* sbrk problems */
		getree();
	}
	doexterns();
	if (totspace >= (unsigned)56000)
		werror("possibly too much data");
	exit(nerror!=0);
}

/*
 * Given a tree, a code table, and a
 * count of available registers, find the code table
 * for the appropriate operator such that the operands
 * are of the right type and the number of registers
 * required is not too large.
 * Return a ptr to the table entry or 0 if none found.
 */
/*
 * A shift whose width is its left operand's.  match() never takes the
 * conversion off that operand: its count is an int, so (long)n << 6 with
 * the ITOL gone would match a word entry and shift 16 bits.  For any
 * other operator the right operand's type keeps a word entry from
 * matching a long.
 */
lshift(op)
{
	switch (op) {
	case LSHIFT:
	case RSHIFT:
	case ULSH:
	case LLSHIFT:
	case ULLSHIFT:
		return(1);
	}
	return(0);
}

struct optab *
match(tree, table, nrleft, nocvt)
union tree *tree;
struct table *table;
{
#define	NOCVL	1
#define	NOCVR	2
	int op, d1, d2, dope;
	union tree *p2;
	register union tree *p1;
	register struct optab *opt;

	if (tree==NULL)
		return(NULL);
	if (table==lsptab)
		table = sptab;
	if ((op = tree->t.op)==0)
		return(0);
	dope = opdope[op];
	if ((dope&LEAF) == 0)
		p1 = tree->t.tr1;
	else
		p1 = tree;
	d1 = dcalc(p1, nrleft);
	if ((dope&BINARY)!=0) {
		p2 = tree->t.tr2;
		/*
		 * If a subtree starts off with a conversion operator,
		 * try for a match with the conversion eliminated.
		 * E.g. int = double can be done without generating
		 * the converted int in a register by
		 * movf double,fr0; movfi fr0,int .
		 */
		if (opdope[p2->t.op]&CNVRT && (nocvt&NOCVR)==0
			 && (opdope[p2->t.tr1->t.op]&CNVRT)==0) {
			tree->t.tr2 = p2->t.tr1;
			if (opt = match(tree, table, nrleft, NOCVL))
				return(opt);
			tree->t.tr2 = p2;
		} else if (opdope[p1->t.op]&CNVRT && (nocvt&NOCVL)==0
		 && (opdope[p1->t.tr1->t.op]&CNVRT)==0 && !lshift(op)) {
			tree->t.tr1 = p1->t.tr1;
			if (opt = match(tree, table, nrleft, NOCVR))
				return(opt);
			tree->t.tr1 = p1;
		}
		d2 = dcalc(p2, nrleft);
	}
	for (; table->tabop!=op; table++)
		if (table->tabop==0)
			return(0);
	for (opt = table->tabp; opt->tabdeg1!=0; opt++) {
		if (d1 > (opt->tabdeg1&077)
		 || (opt->tabdeg1 >= 0100 && (p1->t.op != STAR)))
			continue;
		if (notcompat(p1, opt->tabtyp1, opt->tabdeg1, op))
			continue;
		if ((opdope[op]&BINARY)!=0 && p2!=0) {
			if (d2 > (opt->tabdeg2&077)
			 || (opt->tabdeg2 >= 0100) && (p2->t.op != STAR) )
				continue;
			if (notcompat(p2,opt->tabtyp2, opt->tabdeg2, 0))
				continue;
			if ((opt->tabdeg2&077)==20 && xdcalc(p2,nrleft)>20)
				continue;
		}
		return(opt);
	}
	return(0);
}

/*
 * Given a tree, a code table, and a register,
 * produce code to evaluate the tree with the appropriate table.
 * Registers reg and upcan be used.
 * If there is a value, it is desired that it appear in reg.
 * The routine returns the register in which the value actually appears.
 * This routine must work or there is an error.
 * If the table called for is cctab, sptab, or efftab,
 * and tree can't be done using the called-for table,
 * another try is made.
 * If the tree can't be compiled using cctab, regtab is
 * used and a "tst" instruction is produced.
 * If the tree can't be compiled using sptab,
 * regtab is used and the register is pushed on the stack.
 * If the tree can't be compiled using efftab,
 * just use regtab.
 * Regtab must succeed or an "op not found" error results.
 *
 * A number of special cases are recognized, and
 * there is an interaction with the optimizer routines.
 */
rcexpr(atree, atable, reg)
union tree *atree;
struct table *atable;
{
	register r;
	int modf, nargs, recurf;
	int i;
	register union tree *tree;
	register struct table *table;

	table = atable;
	recurf = 0;
	if (reg<0) {
		recurf++;
		reg = ~reg;
		if (reg>=020) {
			reg -= 020;
			recurf++;
		}
	}
again:
	if((tree=atree)==0)
		return(0);
	if (tree->t.type==VOID) {
		if (table!=efftab)
			error("Illegal use of void");
		tree->t.type = INT;
	}
	if (opdope[tree->t.op]&RELAT && tree->t.tr2->t.op==CON
	    && tree->t.tr2->c.value==0
	    && table==cctab)
		tree = atree = tree->t.tr1;
	/*
	 * fieldselect(...) : in efftab mode,
	 * ignore the select, otherwise
	 * do the shift and mask.
	 */
	if (tree->t.op == FSELT) {
		if (table==efftab)
			atree = tree = tree->t.tr1;
		else {
			tree->t.op = FSEL;
			atree = tree = optim(tree);
		}
	}
	switch (tree->t.op)  {

	/*
	 * Structure assignments
	 */
	case STRASG:
		strasg(tree);
		return(0);

	/*
	 * An initializing expression
	 */
	case INIT:
		tree = optim(tree);
		doinit(tree->t.type, tree->t.tr1);
		return(0);

	/*
	 * Put the value of an expression in r0,
	 * for a switch or a return
	 */
	case RFORCE:
		tree = tree->t.tr1;
		r = rcexpr(tree, regtab, reg);
		if (isfloat(tree)) {
			/*
			 * A floating-point result goes in dx:cx:bx:ax, the
			 * highest word in dx (docs/ABI.md section 4).
			 */
			if (r != 0)
				movreg(r, 0, tree);
			printf("mov\tax,word [fltacc]\n");
			printf("mov\tcx,word [fltacc+2]\n");
			printf("mov\tbx,word [fltacc+4]\n");
			printf("mov\tdx,word [fltacc+6]\n");
		} else if (r != 0)
			movreg(r, 0, tree);
		return(0);

	/*
	 * sequential execution
	 */
	case SEQNC:
		r = nstack;
		rcexpr(tree->t.tr1, efftab, reg);
		nstack = r;
		atree = tree = tree->t.tr2;
		goto again;

	/*
	 * An & whose value is only tested is a test instruction, which
	 * leaves its operands alone (on the PDP-11, bit).
	 */
	case AND:
		if (table==cctab)
			tree->t.op = TAND;
		break;

	/*
	 * Handle a subroutine call. It has to be done
	 * here because if cexpr got called twice, the
	 * arguments might be compiled twice.
	 * There is also some fiddling so the
	 * first argument, in favorable circumstances,
	 * goes to (sp) instead of -(sp), reducing
	 * the amount of stack-popping.
	 */
	case CALL:
		r = 0;
		nargs = 0;
		modf = 0;
#ifdef notdef
		/*
		 * The following code would catch instances of foo(...) where
		 * "foo" was anything other than a simple name.  In particular
		 * f(...), (fp(...))(...) and (ffp(...))(...) where "f" is a
		 * pointer to a function, "fp" is a function returning a
		 * pointer to a function and "ffp" is a pointer to a function
		 * returning a pointer to a function.  The catch would among
		 * other things cause the (sp)/-(sp) stack optimization to
		 * stop working.  The compiler has been tested in all these
		 * different cases with the catch commented out and all the
		 * code generated was correct.  So what was it here for?
		 * If a strange error crops up, uncommenting the catch might
		 * be tried ...
		 */
		if (tree->t.tr1->t.op!=NAME || tree->t.tr1->n.class!=EXTERN) {
			nargs++;
			nstack++;
		}
#endif
		tree = tree->t.tr2;
		if(tree->t.op) {
			while (tree->t.op==COMMA) {
				r += comarg(tree->t.tr2, &modf);
				tree = tree->t.tr1;
				nargs++;
			}
			r += comarg(tree, &modf);
			nargs++;
		}
		tree = atree;
		tree->t.op = CALL2;
		if (modf && tree->t.tr1->t.op==NAME
		   && tree->t.tr1->n.class==EXTERN)
			tree->t.op = CALL1;
		if (cexpr(tree, regtab, reg)<0)
			error("compiler botch: call");
		popstk(r);
		nstack -= nargs;
		/*
		 * A floating-point result comes back in dx:cx:bx:ax.  It
		 * goes in accumulator 0, which is where the return below
		 * says it is, as an int result is said to be in ax; the
		 * caller moves it on from there.
		 */
		if (isfloat(tree)) {
			printf("mov\tword [fltacc],ax\n");
			printf("mov\tword [fltacc+2],cx\n");
			printf("mov\tword [fltacc+4],bx\n");
			printf("mov\tword [fltacc+6],dx\n");
		}
		if (table==efftab || table==regtab)
			return(0);
		r = 0;
		goto fixup;

	/*
	 * Longs need special treatment.
	 */
	/*
	 * Longs need special treatment: a long shift's count is an int,
	 * and the operator says so.  On the 286 ULSH is an unsigned >>
	 * (ULLSHIFT, UASLSHL for the long forms), RSHIFT and ASRSH are
	 * signed, LSHIFT and ASLSH are LLSHIFT and ASLSHL; none of them
	 * calls a helper, so none needs the PDP-11's & of the left operand.
	 */
	case ASULSH:	/* 18 */
	case ULSH:	/* 17 */
	case ASRSH:
	case RSHIFT:
	case ASLSH:
	case LSHIFT:
		if (tree->t.type != LONG && tree->t.type != UNLONG)
			break;
		if (tree->t.tr2->t.op==ITOL)
			tree->t.tr2 = tree->t.tr2->t.tr1;
		else if (tree->t.tr2->t.type==LONG || tree->t.tr2->t.type==UNLONG)
			tree->t.tr2 = optim(tnode(LTOI,INT,tree->t.tr2,TNULL));
		/*
		 * A count of 0 was (long)0 when optim() looked, so it is
		 * only seen now; a later optim() would make the shift its
		 * operand after this switch has been passed, and a call
		 * there would reach cexpr() undone.  The operand is the
		 * value, and is compiled from the top.
		 */
		if (tree->t.tr2->t.op==CON && tree->t.tr2->c.value==0) {
			atree = tree = tree->t.tr1;
			goto again;
		}
		switch (tree->t.op) {
		case ULSH:	tree->t.op = ULLSHIFT; break;
		case ASULSH:	tree->t.op = UASLSHL; break;
		case LSHIFT:	tree->t.op = LLSHIFT; break;
		case ASLSH:	tree->t.op = ASLSHL; break;
		}
		break;

	/*
	 * Try to change * to shift.
	 */
	case TIMES:
	case ASTIMES:
		tree = pow2(tree);
	}
	/*
	 * Try to find postfix ++ and -- operators that can be
	 * pulled out and done after the rest of the expression
	 */
	if (table!=cctab && table!=cregtab && recurf<2
	 && (opdope[tree->t.op]&LEAF)==0) {
		if (r=delay(&atree, table, reg)) {
			tree = atree;
			table = efftab;
			reg = r-1;
		}
	}
	/*
	 * Basically, try to reorder the computation
	 * so  reg = x+y  is done as  reg = x; reg += y
	 */
	if (recurf==0 && reorder(&atree, table, reg)) {
		if (table==cctab && atree->t.op==NAME)
			return(reg);
	}
	tree = atree;
	if (table==efftab && tree->t.op==NAME)
		return(reg);
	/*
	 * cregtab wants the value in a register and the flags set from
	 * it.  The PDP-11 got the flags from the last instruction, mov
	 * included; on the 286 they are set with a test.
	 */
	if ((r=cexpr(tree, table, reg))>=0) {
		if (table==cregtab && !setsflags(tree))
			goto fixup;
		return(r);
	}
	if (table!=regtab && (table!=cctab||(opdope[tree->t.op]&RELAT)==0)) {
		if((r=cexpr(tree, regtab, reg))>=0) {
	fixup:
			modf = isfloat(tree);
			dbprint(tree->t.op);
			/*
			 * A long pushed is high word first, so the low word
			 * ends at the lower address (docs/ABI.md section 4);
			 * a float is pushed as the double it was computed
			 * as, the same way.
			 */
			if (table==sptab || table==lsptab) {
				if (isfloat(tree)) {
					for (i=6; i>=0; i-=2) {
						printf("push\tword [fltacc+%d]\n",
							8*r+i);
						nstack++;
					}
				} else {
					if (tree->t.type==LONG
					 || tree->t.type==UNLONG) {
						printf("push\t%s\n", regname[r+1]);
						nstack++;
					}
					printf("push\t%s\n", regname[r]);
					nstack++;
				}
			}
			if (table==cctab || table==cregtab) {
				if (isfloat(tree)) {
					printf("push\tword 0\npush\tword 0\n");
					printf("push\tword 0\npush\tword 0\n");
					printf("push\tword fltacc+%d\n", 8*r);
					printf("call\tfcmp\nadd\tsp,10\n");
					printf("cmp\tword [fcmpres],0\n");
				} else if (tree->t.type==LONG
				    || tree->t.type==UNLONG)
					ltest(r);
				else
					printf("test\t%s,%s\n", regname[r],
						regname[r]);
			}
			return(r);
		}
	}
	/*
	 * Special grace for unsigned chars as right operands
	 */
	if (opdope[tree->t.op]&BINARY && tree->t.tr2->t.type==UNCHAR) {
		tree->t.tr2 = tnode(LOAD, UNSIGN, tree->t.tr2, TNULL);
		return(rcexpr(tree, table, reg));
	}
	/*
	 * There's a last chance for this operator
	 */
	/* the low word of a long in registers is the first of the pair */
	if (tree->t.op==LTOI) {
		r = rcexpr(tree->t.tr1, regtab, reg);
		if (r >= 0)
			goto fixup;
	}

	r = tree->t.op;
	if (tree->t.type == STRUCT)
		error("Illegal operation on structure");
	else if (r > 0 && r < UASLSHL && opntab[r])
		error("No code table for op: %s(%d) type: %d", opntab[r], r,
			tree->t.type);
	else
		error("No code table for op %d", r);
	return(reg);
}

/*
 * Try to compile the tree with the code table using
 * registers areg and up.  If successful,
 * return the register where the value actually ended up.
 * If unsuccessful, return -1.
 *
 * Most of the work is the macro-expansion of the
 * code table.
 */
cexpr(tree, table, areg)
register union tree *tree;
struct table *table;
{
	int c, r, m;
	register union tree *p, *p1;
	struct table *ctable;
	union tree *p2;
	char *string;
	int reg, reg1, rreg, flag, opd;
	int ptrwhole;
	struct optab *opt;

	reg = areg;
	ptrwhole = 0;
	p1 = tree->t.tr2;
	c = tree->t.op;
	opd = opdope[c];
	/*
	 * When the value of a relational or a logical expression is
	 * desired, more work must be done.
	 */
	if ((opd&RELAT||c==LOGAND||c==LOGOR||c==EXCLA) && table!=cctab) {
		cbranch(tree, c=isn++, 1, reg);
		rcexpr((union tree *)&czero, table, reg);
		branch(isn, 0, 0);
		label(c);
		rcexpr((union tree *)&cone, table, reg);
		label(isn++);
		return(reg);
	}
	if(c==QUEST) {
		if (table==cctab)
			return(-1);
		cbranch(tree->t.tr1, c=isn++, 0, reg);
		flag = nstack;
		rreg = rcexpr(p1->t.tr1, table, reg);
		nstack = flag;
		branch(r=isn++, 0, 0);
		label(c);
		reg = rcexpr(p1->t.tr2, table, rreg);
		if (rreg!=reg)
			movreg(reg, rreg, tree->t.tr2);
		label(r);
		return(rreg);
	}
	reg = oddreg(tree, reg);
	reg1 = reg+1;
	/*
	 * long values take 2 registers.
	 */
	if ((tree->t.type==LONG||tree->t.type==UNLONG||opd&RELAT&&(tree->t.tr1->t.type==LONG||tree->t.tr1->t.type==UNLONG))
	   && tree->t.op!=ITOL)
		reg1++;
	/*
	 * Leaves of the expression tree
	 */
	if ((r = chkleaf(tree, table, reg)) >= 0)
		return(r);
	/*
	 * x + (-1) is better done as x-1.
	 */
	if (tree->t.op==PLUS||tree->t.op==ASPLUS) {
		if ((p1=tree->t.tr2)->t.op==CON && p1->c.value==-1) {
			p1->c.value = -p1->c.value;
			tree->t.op += (MINUS-PLUS);
		}
	}
	/*
	 * Because of a peculiarity of the PDP11 table
	 * char = *intreg++ and *--intreg cannot go through.
 	 */
	if (tree->t.tr2 && (tree->t.tr2->t.op==AUTOI||tree->t.tr2->t.op==AUTOD)
	 && (tree->t.tr1->t.type==CHAR || tree->t.tr1->t.type==UNCHAR)
	 && tree->t.tr2->t.type!=CHAR && tree->t.tr2->t.type!=UNCHAR)
		tree->t.tr2 = tnode(LOAD, tree->t.tr2->t.type, tree->t.tr2, TNULL);
	/*
	 * Another peculiarity of the PDP11 table manifested itself when
	 * amplifying the move3: table.  The same case which optimizes
	 * u_char to char moves is used to move a u_char to a register. This
	 * is wrong, leading to sign extension.  Rather than lose the ability
	 * to generate better code when moving a u_char to a char, a check 
	 * is made here to prevent sign extension.
	 *
	 * If the opcode is assign, the destination is a register and the
	 * source is u_char then do a conversion.
	 *
	 * u_char handling in the compiler is a bit awkward, it would be nice
	 * if %aub in the tables had a more unique meaning.
	*/
	if (tree->t.tr2 && tree->t.tr1->t.op == NAME
	 && tree->t.tr1->n.class == REG && tree->t.op == ASSIGN
	 && tree->t.tr2->t.type == UNCHAR)
		tree->t.tr2 = tnode(LOAD, UNSIGN, tree->t.tr2, TNULL);
	if (table==cregtab)
		table = regtab;
	/*
	 * The following peculiar code depends on the fact that
	 * if you just want the codition codes set, efftab
	 * will generate the right code unless the operator is
	 * a shift or
	 * postfix ++ or --. Unravelled, if the table is
	 * cctab and the operator is not special, try first
	 * for efftab;  if the table isn't, if the operator is,
	 * or the first match fails, try to match
	 * with the table actually asked for.
	 */
	/*
	 * Account for longs and oddregs; below is really
	 * r = nreg - reg - (reg-areg) - (reg1-reg-1);
	 */
	r = nreg - reg + areg - reg1 + 1;
	/*
	 * The PDP-11 tried efftab first when only the condition codes
	 * were wanted, because its mov set them.  The 286's mov sets no
	 * flags, so cctab means cctab.
	 */
	if ((opt=match(tree, table, r, 0))==0)
		return(-1);
	string = opt->tabstring;
	p1 = tree->t.tr1;
	if (p1->t.op==FCON && p1->f.value>0) {
		pfcon(p1);
		p1->c.value = -p1->c.value;
	}
	p2 = 0;
	if (opdope[tree->t.op]&BINARY) {
		p2 = tree->t.tr2;
		if (p2->t.op==FCON && p2->f.value>0) {
			pfcon(p2);
			p2->f.value = -p2->f.value;
		}
	}
loop:
	/*
	 * The 0200 bit asks for a tab.
	 */
	if ((c = *string++) & 0200) {
		c &= 0177;
		putchar('\t');
	}
	switch (c) {

	case '\n':
		dbprint(tree->t.op);
		break;

	case '\0':
		/*
		 * The value of an assignment to a char is the char, sign
		 * extended, as on the PDP-11.
		 */
		if (table==regtab && (opdope[tree->t.op]&ASSGOP)) {
			if (tree->t.tr1->t.type==CHAR)
				psext(reg);
		}
		return(reg);

	/* A1 */
	case 'A':
		p = p1;
		goto adr;

	/* A2 */
	case 'B':
		p = p2;
		goto adr;

	adr:
		c = 0;
		while (*string=='\'') {
			c++;
			string++;
		}
		/*
		 * A1+ is a long's high word; for a double, A1++, A1+++ are
		 * the words above it (pname reads the count from flag).
		 */
		if (*string=='+') {
			c = 99;
			while (*string=='+') {
				c++;
				string++;
			}
		}
		pname(p, c);
		goto loop;

	/* I */
	case 'M':
		if ((c = *string)=='\'')
			string++;
		else
			c = 0;
		prins(tree->t.op, c, instab, 0);
		goto loop;

	/* B1 */
	case 'C':
		if ((opd&LEAF) != 0)
			p = tree;
		else
			p = p1;
		goto pbyte;

	/* BF */
	case 'P':
		p = tree;
		goto pb1;

	/* B2 */
	case 'D':
		p = p2;
	pbyte:
		if (p->t.type==CHAR || p->t.type==UNCHAR)
			putchar('b');
	pb1:
		if (isfloat(p))
			putchar('f');
		goto loop;

	/* BE */
	case 'L':
		if (p1->t.type==CHAR || p2->t.type==CHAR
		 || p1->t.type==UNCHAR || p2->t.type==UNCHAR)
			putchar('b');
		p = tree;
		goto pb1;

	/* F */
	case 'G':
		p = p1;
		flag = 01;
		goto subtre;

	/* S */
	case 'K':
		p = p2;
		flag = 02;
		goto subtre;

	/* H */
	case 'H':
		p = tree;
		flag = 04;

	subtre:
		ctable = regtab;
		if (flag&04)
			ctable = cregtab;
		c = *string++ - 'A';
		if (*string=='!') {
			string++;
			c |= 020;	/* force right register */
		}
		if (*string=='?') {
			string++;
			c |= 040;	/* force condition codes */
		}
		if ((c&02)!=0)
			ctable = sptab;
		if ((c&04)!=0)
			ctable = cctab;
		/*
		 * The PDP-11 wanted the left operand of a divide in a
		 * register with the flags set; a float has no flags to set,
		 * and cregtab is not a table the 286 has.
		 */
		if ((flag&01) && ctable==regtab && (c&01)==0 && !isfloat(tree)
		  && ((c&040)||tree->t.op==DIVIDE||tree->t.op==MOD
		   || tree->t.op==ASDIV||tree->t.op==ASMOD||tree->t.op==ITOL))
			ctable = cregtab;
		/*
		 * F* and S*: the pointer, less any constant part, which #1
		 * and #2 add as an offset; but a pointer pushed (FS*, SS*)
		 * is pushed whole, and then they must add nothing.
		 */
		if ((c&01)!=0) {
			p = p->t.tr1;
			ptrwhole = ctable==sptab;
			if(collcon(p) && ctable!=sptab) {
				if (p->t.op==STAR)
					p = p->t.tr1;
				p = p->t.tr1;
			}
		}
		if (table==lsptab && ctable==sptab)
			ctable = lsptab;
		if (c&010)
			r = reg1;
		else
			if (opdope[p->t.op]&LEAF || p->t.degree < 2)
				r = reg;
			else
				r = areg;
		rreg = rcexpr(p, ctable, r);
		if (ctable!=regtab && ctable!=cregtab)
			goto loop;
		if (c&010) {
			if (c&020 && rreg!=reg1)
				movreg(rreg, reg1, p);
			else
				reg1 = rreg;
		} else if (rreg!=reg)
			if ((c&020)==0 && oddreg(tree, 0)==0 && tree->t.type!=LONG
			&& tree->t.type!=UNLONG
			&& (flag&04
			  || flag&01&&xdcalc(p2,nreg-rreg-1)<=(opt->tabdeg2&077)
			  || flag&02&&xdcalc(p1,nreg-rreg-1)<=(opt->tabdeg1&077))) {
				reg = rreg;
				reg1 = rreg+1;
			} else
				movreg(rreg, reg, p);
		goto loop;

	/*
	 * R, R1, and R+, R1+ for a long's high word.  A '.' after them is
	 * the register's low byte and '^' its high byte (':' is cvopt's label
	 * syntax), which only r0-r3 have.
	 */
	case 'I':
		r = reg;
		if (*string=='-') {
			string++;
			r--;
		}
		goto preg;

	case 'J':
		r = reg1;
	preg:
		if (*string=='+') {
			string++;
			r++;
		}
		if (r>nreg) {
			if (regpanic)
				error("Register overflow: simplify expression");
			else
				longjmp(jmpbuf, 1);
		}
		if (*string=='.' || *string=='^') {
			if (r >= NSCRATCH)
				error("compiler error: no byte register r%d", r);
			printf("%s", *string++=='.'? bregname[r]: hregname[r]);
			goto loop;
		}
		printf("%s", regname[r]);
		goto loop;

	/*
	 * < and > count a word pushed and a word popped, for the stack
	 * depth c1 keeps; they print nothing.
	 */
	case '<':
		nstack++;
		goto loop;

	case '>':
		nstack--;
		goto loop;

	/*
	 * Q puts the pointer the subtree computed into R (Q1: into R1) in
	 * bx, so that #1 and #2 can address through it.  bx holds no value
	 * between code table entries, so nothing needs saving.
	 */
	case 'Q':
		r = reg;
		if (*string=='1') {
			string++;
			r = reg1;
		}
		printf("mov\tbx,%s\n", regname[r]);
		goto loop;

	/* sign-extend R's low byte into R */
	case 'Y':
		psext(reg);
		goto loop;

	/*
	 * W1, W2, Wb: R = R op R1, A2 or bx, for *, / and % (see muldiv).
	 * N1, N2: R = R shifted by R1, or by A2 (see shiftn).
	 */
	case 'W':
		c = *string++;
		muldiv(tree->t.op, reg, c=='1'? reg1: c=='b'? BXREG: -1, p2, areg,
		    uns(p1) || uns(p2));
		goto loop;

	case 'N':
		c = *string++;
		cexprtype = tree->t.type;
		shiftn(tree->t.op, reg, c=='1'? reg1: c=='b'? BXREG: -1, p2);
		goto loop;

	/*
	 * #1, #2: the memory operand p1 or p2 (a *, in a %n* entry), as
	 * addressed through bx with the subtree's constant part as the
	 * offset; Q has put the pointer in bx.  #1+ is the high word of a
	 * long.
	 */
	case '#':
		p = p1;
		goto nmbr;

	case '"':
		p = p2;

	nmbr:
		printf("%s [bx", psize(p));
		c = 0;
		while (*string=='+') {
			c += 2;
			string++;
		}
		p = p->t.tr1;
		if (!ptrwhole && collcon(p)) {
			if ((p = p->t.tr2)->t.op == CON)
				c += p->c.value;
			else if (p->t.op==AMPER) {
				putchar('+');
				pname(p, 0);	/* the address, not the word */
			}
		}
		poffs((tint)c);
		putchar(']');
		goto loop;

	/*
	 * @ and &: the accumulator of R or R1, fltacc+0, +8 and so on, which
	 * is passed to the floating-point helpers; a '+' adds a later word
	 * of the value, as A1+++ does for an operand.
	 */
	case '@':
	case '&':
		r = (c=='@'? reg: reg1) * 8;
		while (*string=='+') {
			r += 2;
			string++;
		}
		printf("fltacc+%d", r);
		goto loop;

	/*
	 * $1, $2: the address of operand A1 or A2 pushed, to store through
	 * or to hand to a helper.  ~1, ~2: operand A1 or A2 loaded into
	 * accumulator R or R1, widened if it is a float.  {1, {2:
	 * accumulator R or R1 stored to A1 or A2, narrowed if it is a float.
	 */
	case '$':
		p = *string++=='1'? p1: p2;
		pushadr(p, ptrwhole);
		goto loop;

	case '~':
	case '{':
		m = c;
		c = *string++;
		p = c=='1'? p1: p2;
		r = (c=='1'? reg: reg1) * 8;
		pushadr(p, ptrwhole);
		printf("push\tword fltacc+%d\n", r);
		if (m=='~')
			printf("call\t%s\n", p->t.type==FLOAT? "fldf": "fldd");
		else
			printf("call\t%s\n", p->t.type==FLOAT? "fstf": "fstd");
		printf("add\tsp,4\n");
		goto loop;

	/*
	 * `: the floating-point helper for this operator, on accumulator R
	 * and the second operand, which the table has pushed at [bp+6]; `1
	 * on accumulator R1 instead; `i on the address the table pushed, to
	 * store through.
	 * = is ` for a comparison, with the flags set from its result.
	 */
	case '`':
		if (*string=='i')
			string++;
		else if (*string=='1') {
			string++;
			printf("push\tword fltacc+%d\n", reg1*8);
		} else
			printf("push\tword fltacc+%d\n", reg*8);
		printf("call\t%s\nadd\tsp,10\n", fhelp(tree->t.op));
		nstack -= 4;
		goto loop;

	case '=':
		printf("push\tword fltacc+%d\n", reg*8);
		printf("call\tfcmp\nadd\tsp,10\ncmp\tword [fcmpres],0\n");
		nstack -= 4;
		goto loop;

	/*
	 * |, |1: the int, or the long, a helper returned in ax (dx:ax),
	 * into R (R:R+); nothing to do when that is where it already is.
	 */
	case '|':
		printf("mov\t%s,word [fres]\n", regname[reg]);
		if (*string=='1') {
			string++;
			printf("mov\t%s,word [fres+2]\n", regname[reg+1]);
		}
		goto loop;


	/*
	 * Certain adjustments for / %
	 */
	/* T: extend the dividend in ax into dx:ax, as div and idiv want */
	case 'T':
		if (uns(p1) || uns(p2))
			printf("xor\tdx,dx\n");
		else
			printf("cwd\n");
		goto loop;

	/* V: adc or sbb, for the high word of a long + or - */
	case 'V':
		switch(tree->t.op) {
		case PLUS:
		case ASPLUS:
		case INCBEF:
		case INCAFT:
			printf("adc");
			break;

		case MINUS:
		case ASMINUS:
		case DECBEF:
		case DECAFT:
			printf("sbb");
			break;

		default:
			error("compiler error: V for op %d", tree->t.op);
		}
		goto loop;

	/*
	 * U1: R = the long in R:R+ divided by the int A2, for a pointer
	 * difference (see ldivi).  U2: the long a helper returned in ax:dx
	 * moved to R:R+.
	 */
	case 'U':
		if (*string++ == '1')
			ldivi(reg, p2, areg);
		else if (reg != 0)
			movreg(0, reg, tree);
		goto loop;

	/*
	 * Mask used in field assignments
	 */
	/*
	 * Z: the complement of a field's mask, to clear the field with
	 * and; only its low byte for a byte (the PDP-11 cleared with bic,
	 * by the mask itself).
	 */
	case 'Z':
		if (tree->t.tr1->t.type==CHAR || tree->t.tr1->t.type==UNCHAR)
			printf("%u", UNS(~tree->F.mask) & 0377);
		else
			printf("%u", UNS(~tree->F.mask));
		goto loop;

	/*
	 * Relational on long values.
	 * Might bug out early. E.g.,
	 * (long<0) can be determined with only 1 test.
	 */
	case 'X':
		if (xlongrel(*string++ - '0'))
			return(reg);
		goto loop;
	}
	putchar(c);
	goto loop;
}

/*
 * Put a floating constant in the data segment, as the label that
 * the FCON's value numbers.
 */
pfcon(p)
register union tree *p;
{
#ifdef	CCHOST
	tuint w[4];

	ieeed(p->f.fvalue, w);
	printf("section\t.data\nL%d:\n", p->f.value);
	printf("\tdw\t%u,%u,%u,%u\nsection\t.text\n", w[0], w[1], w[2], w[3]);
#else
/* nonportable */
	printf("section\t.data\nL%d:\n", p->f.value);
	printf("\tdw\t%u,%u,%u,%u\nsection\t.text\n",
		((unsigned short *)&(p->f.fvalue))[0],
		((unsigned short *)&(p->f.fvalue))[1],
		((unsigned short *)&(p->f.fvalue))[2],
		((unsigned short *)&(p->f.fvalue))[3] );
#endif
}

/*
 * This routine just calls sreorder (below)
 * on the subtrees and then on the tree itself.
 * It returns non-zero if anything changed.
 */
reorder(treep, table, reg)
union tree **treep;
struct table *table;
{
	register r, o;
	register union tree *p;

	p = *treep;
	o = p->t.op;
	if (opdope[o]&LEAF||o==LOGOR||o==LOGAND||o==SEQNC||o==QUEST||o==COLON)
		return(0);
	while(sreorder(&p->t.tr1, regtab, reg, 1))
		;
	if (opdope[o]&BINARY) 
		while(sreorder(&p->t.tr2, regtab, reg, 1))
			;
	r = 0;
	if (table!=cctab)
	while (sreorder(treep, table, reg, 0))
		r++;
	*treep = optim(*treep);
	return(r);
}

/*
 * Basically this routine carries out two kinds of optimization.
 * First, it observes that "x + (reg = y)" where actually
 * the = is any assignment op is better done as "reg=y; x+reg".
 * In this case rcexpr is called to do the first part and the
 * tree is modified so the name of the register
 * replaces the assignment.
 * Moreover, expressions like "reg = x+y" are best done as
 * "reg = x; reg += y" (so long as "reg" and "y" are not the same!).
 */
sreorder(treep, table, reg, recurf)
union tree **treep;
struct table *table;
{
	register union tree *p, *p1;

	p = *treep;
	if (opdope[p->t.op]&LEAF)
		return(0);
	if (p->t.op==PLUS && recurf)
		if (reorder(&p->t.tr2, table, reg))
			*treep = p = optim(p);
	if ((p1 = p->t.tr1)==TNULL)
		return(0);
	if (p->t.op==STAR || p->t.op==PLUS) {
		if (recurf && reorder(&p->t.tr1, table, reg)) {
			*treep = p = optim(p);
			if (opdope[p->t.op]&LEAF)
				return(0);
		}
		p1 = p->t.tr1;
	}
	if (p1->t.op==NAME) switch(p->t.op) {
		case ASLSH:
		case ASRSH:
		case ASSIGN:
			if (p1->n.class != REG || p1->n.type==CHAR
			  || isfloat(p->t.tr2))
				return(0);
			if (p->t.op==ASSIGN) switch (p->t.tr2->t.op) {
			case RSHIFT:
				if (p->t.type==UNSIGN)
					return(0);
				goto caseGEN;
			case TIMES:
				if (!ispow2(p->t.tr2))
					break;
				p->t.tr2 = pow2(p->t.tr2);
			case PLUS:
			case MINUS:
			case AND:
			case ANDN:
			case OR:
			case EXOR:
			case LSHIFT:
			caseGEN:
				p1 = p->t.tr2->t.tr2;
				if (xdcalc(p1, 16) > 12
				 || p1->t.op==NAME
				 &&(p1->n.nloc==p->t.tr1->n.nloc
				  || p1->n.regno==p->t.tr1->n.nloc))
					return(0);
				p1 = p->t.tr2;
				p->t.tr2 = p1->t.tr1;
				if (p1->t.tr1->t.op!=NAME
				 || p1->t.tr1->n.class!=REG
				 || p1->t.tr1->n.nloc!=p->t.tr1->n.nloc)
					rcexpr(p, efftab, reg);
				p->t.tr2 = p1->t.tr2;
				p->t.op = p1->t.op + ASPLUS - PLUS;
				*treep = p;
				return(1);
			}
			goto OK;

		case ASTIMES:
			if (!ispow2(p))
				return(0);
		case ASPLUS:
		case ASMINUS:
		case ASAND:
		case ASANDN:
		case ASOR:
		case ASXOR:
		case INCBEF:
		case DECBEF:
		OK:
			if (table==cctab||table==cregtab)
				reg += 020;
			rcexpr(optim(p), efftab, ~reg);
			*treep = p1;
			return(1);
	}
	return(0);
}

/*
 * Delay handles postfix ++ and -- 
 * It observes that "x + y++" is better
 * treated as "x + y; y++".
 * If the operator is ++ or -- itself,
 * it calls rcexpr to load the operand, letting
 * the calling instance of rcexpr to do the
 * ++ using efftab.
 * Otherwise it uses sdelay to search for inc/dec
 * among the operands.
 */
delay(treep, table, reg)
union tree **treep;
struct table *table;
{
	register union tree *p, *p1;
	register r;

	p = *treep;
	/*
	 * Not a float's: the ++ done afterwards in efftab loads the
	 * increment into an accumulator, the one the value is in (the
	 * caller compiles it with the result's register), so the value
	 * would be lost.  cr32 does a float's x++ with the value wanted.
	 */
	if ((p->t.op==INCAFT||p->t.op==DECAFT) && isfloat(p))
		return(0);
	if ((p->t.op==INCAFT||p->t.op==DECAFT)
	 && p->t.tr1->t.op==NAME) {
		r = p->t.tr1->n.class;
		if (r == EXTERN || r == OFFS || r == STATIC &&
				p->t.tr1->t.type == UNCHAR)
			return(1+rcexpr(p->t.tr1, table, reg));
		else
			return(1+rcexpr(paint(p->t.tr1, p->t.type), table,reg));
	}
	p1 = 0;
/*
 * typo fix, original code.
 *	if (opdope[p->t.op]&BINARY) {
 *		if (p->t.op==LOGAND || p->t.op==LOGOR
 *		 || p->t.op==QUEST || p->t.op==COLON || p->t.op==SEQNC)
 *			return(0);
 *		}
 *		p1 = sdelay(&p->t.tr2);
 *	if (p1==0)
 *		p1 = sdelay(&p->t.tr1);
 */
	if (opdope[p->t.op]&BINARY) {
		if (p->t.op==LOGAND || p->t.op==LOGOR
		 || p->t.op==QUEST || p->t.op==COLON || p->t.op==SEQNC)
			return(0);
		p1 = sdelay(&p->t.tr2);
	}
	if (p1==0)
		p1 = sdelay(&p->t.tr1);
	if (p1) {
		r = rcexpr(optim(p), table, reg);
		*treep = p1;
		return(r+1);
	}
	return(0);
}

union tree *
sdelay(ap)
union tree **ap;
{
	register union tree *p, *p1;

	if ((p = *ap)==TNULL)
		return(TNULL);
	if ((p->t.op==INCAFT||p->t.op==DECAFT) && p->t.tr1->t.op==NAME
	 && !isfloat(p)) {		/* see delay() */
		*ap = paint(ncopy(p->t.tr1), p->t.type);
		return(p);
	}
	if (p->t.op==STAR || p->t.op==PLUS)
		if (p1=sdelay(&p->t.tr1))
			return(p1);
	if (p->t.op==PLUS)
		return(sdelay(&p->t.tr2));
	return(0);
}

/*
 * Propagate possible implicit type-changing operation
 */
union tree *
paint(tp, type)
register union tree *tp;
register type;
{

	if (tp->t.type==type)
		return(tp);
	if (tp->t.type==CHAR && type==INT)
		return(tp);
	if (tp->t.type==CHAR || tp->t.type==UNCHAR)
		return(optim(tnode(LOAD, type, tp, TNULL)));
	tp->t.type = type;
	if (tp->t.op==AMPER && type&XTYPE)
		tp->t.tr1 = paint(tp->t.tr1, decref(type));
	else if (tp->t.op==STAR)
		tp->t.tr1 = paint(tp->t.tr1, incref(type));
	else if (tp->t.op==ASSIGN) {
		paint(tp->t.tr1, type);
		paint(tp->t.tr2, type);
	}
	return(tp);
}

/*
 * Copy a tree node for a register variable.
 * Used by sdelay because if *reg-- is turned
 * into *reg; reg-- the *reg will in turn
 * be changed to some offset class, accidentally
 * modifying the reg--.
 */
union tree *
ncopy(p)
register union tree *p;
{
	register union tree *q;

	q = getblk(sizeof(struct xtname));
	q->n.op = p->n.op;
	q->n.type = p->n.type;
	q->n.class = p->n.class;
	q->n.regno = p->n.regno;
	q->n.offset = p->n.offset;
	if (q->n.class==EXTERN || q->n.class==XOFFS)
		q->x.name = p->x.name;
	else
		q->n.nloc = p->n.nloc;
	return(q);
}

/*
 * If the tree can be immediately loaded into a register,
 * produce code to do so and return success.
 */
chkleaf(tree, table, reg)
register union tree *tree;
struct table *table;
{
	struct tnode lbuf;

	if (tree->t.op!=STAR && dcalc(tree, nreg-reg) > 12)
		return(-1);
	lbuf.op = LOAD;
	lbuf.type = tree->t.type;
	lbuf.degree = tree->t.degree;
	lbuf.tr1 = tree;
	/*
	 * LOAD is unary, but cexpr() tests tr2 before it looks at the
	 * operator.  Upstream left it uninitialized: on the PDP-11 a
	 * stale stack word, read and found not to be AUTOI or AUTOD.
	 */
	lbuf.tr2 = TNULL;
	return(rcexpr((union tree *)&lbuf, table, reg));
}

/*
 * Compile a function argument.
 * If the stack is currently empty, put it in (sp)
 * rather than -(sp); this will save a pop.
 * Return the number of bytes pushed,
 * for future popping.
 */
comarg(tree, flagp)
register union tree *tree;
int *flagp;
{
	register retval;
	int i;
	int size;

	if (tree->t.op==STRASG) {
		size = tree->F.mask;
		tree = tree->t.tr1;
		tree = strfunc(tree);
		if (size <= sizeof(short)) {
			paint(tree, INT);
			goto normal;
		}
		/* sizeof (long) on the target */
		if (size <= 2*sizeof(short)) {
			paint(tree, LONG);
			goto normal;
		}
		if (tree->t.op!=NAME && tree->t.op!=STAR) {
			error("Unimplemented structure assignment");
			return(0);
		}
		tree = tnode(AMPER, STRUCT+PTR, tree, TNULL);
		tree = tnode(PLUS, STRUCT+PTR, tree, tconst(size, INT));
		tree = optim(tree);
		/*
		 * tree is the address just past the structure: push its
		 * words last first, through bx.
		 */
		retval = rcexpr(tree, regtab, 0);
		if (retval != BXREG)
			printf("mov\tbx,%s\n", regname[retval]);
		size >>= 1;
		if (size <= 5) {
			for (i=1; i<=size; i++)
				printf("push\tword [bx-%d]\n", 2*i);
		} else {
			printf("mov\tcx,%u\n", UNS(size));
			printf("L%d:\tsub\tbx,2\npush\tword [bx]\nloop\tL%d\n", isn, isn);
			isn++;
		}
		nstack++;
		return(size*2);
	}
normal:
	/*
	 * The PDP-11 passed a first argument in the word its csv left
	 * free at the top of the stack; the 286 pushes every argument.
	 */
	rcexpr(tree, sptab, 0);
	return(arlength(tree->t.type));
}

union tree *
strfunc(tp)
register union tree *tp;
{
	if (tp->t.op != CALL)
		return(tp);
	paint(tp, STRUCT+PTR);
	return(tnode(STAR, STRUCT, tp, TNULL));
}

/*
 * Compile an initializing expression
 */
doinit(type, tree)
register type;
register union tree *tree;
{
	float sfval;
	double fval;
	tlong lval;
#ifdef	CCHOST
	tuint w[4];
#endif

	if (type==CHAR || type==UNCHAR) {
		printf("db\t");
		if (tree->t.type&XTYPE)
			goto illinit;
		if (tree->t.op == CON) {
			printf("%d\n", (char)tree->c.value);
			return;
		}
		goto illinit;
	}
	if (type&XTYPE)
		type = INT;
	switch (type) {
	case INT:
	case UNSIGN:
		if (tree->t.op==FTOI) {
			if (tree->t.tr1->t.op!=FCON && tree->t.tr1->t.op!=SFCON)
				goto illinit;
			tree = tree->t.tr1;
			tree->c.value = tree->f.fvalue;
			tree->t.op = CON;
		} else if (tree->t.op==LTOI) {
			if (tree->t.tr1->t.op!=LCON)
				goto illinit;
			tree = tree->t.tr1;
			lval = tree->l.lvalue;
			tree->t.op = CON;
			tree->c.value = lval;
		}
		if (tree->t.op == CON)
			printf("dw\t%u\n", UNS(tree->c.value));
		else if (tree->t.op==AMPER) {
			printf("dw\t");
			pname(tree, 0);
			putchar('\n');
		} else
			goto illinit;
		return;

	case DOUBLE:
	case FLOAT:
		if (tree->t.op==ITOF) {
			if (tree->t.tr1->t.op==CON) {
				fval = tree->t.tr1->c.value;
			} else
				goto illinit;
		} else if (tree->t.op==FCON || tree->t.op==SFCON)
			fval = tree->f.fvalue;
		else if (tree->t.op==LTOF) {
			if (tree->t.tr1->t.op!=LCON)
				goto illinit;
			fval = tree->t.tr1->l.lvalue;
		} else
			goto illinit;
		/* IEEE words, low first: docs/ABI.md section 2 */
#ifdef	CCHOST
		if (type==FLOAT) {
			ieeef(fval, w);
			printf("dw\t%u, %u\n", w[0], w[1]);
		} else {
			ieeed(fval, w);
			printf("dw\t%u, %u, %u, %u\n", w[0], w[1], w[2], w[3]);
		}
#else
		if (type==FLOAT) {
			sfval = fval;
/* nonportable */
			printf("dw\t%u, %u\n",
				((unsigned short *)&sfval)[0],
				((unsigned short *)&sfval)[1] );
		} else
			printf("dw\t%u, %u, %u, %u\n",
				((unsigned short *)&fval)[0],
				((unsigned short *)&fval)[1],
				((unsigned short *)&fval)[2],
				((unsigned short *)&fval)[3] );
#endif
		return;

	case UNLONG:
	case LONG:
		if (tree->t.op==FTOL) {
			tree = tree->t.tr1;
			if (tree->t.op==SFCON)
				tree->t.op = FCON;
			if (tree->t.op!= FCON)
				goto illinit;
			lval = tree->f.fvalue;
		} else if (tree->t.op==ITOL) {
			if (tree->t.tr1->t.op != CON)
				goto illinit;
			if (uns(tree->t.tr1))
				lval = (tuint)tree->t.tr1->c.value;
			else
				lval = tree->t.tr1->c.value;
		} else if (tree->t.op==LCON)
			lval = tree->l.lvalue;
		else
			goto illinit;
		/* low word first: docs/ABI.md section 2 */
		printf("dw\t%u, %u\n", UNS(lval), UNS((lval>>16)));
		return;
	}
illinit:
	error("Illegal initialization");
}

movreg(r0, r1, tree)
union tree *tree;
{
	register char *s;
	char c;
	int i;

	if (r0==r1)
		return;
	if (isfloat(tree)) {
		/* a value in an accumulator: eight bytes, four words */
		for (i=0; i<8; i+=2) {
			printf("push\tword [fltacc+%d]\n", 8*r0+i);
			printf("pop\tword [fltacc+%d]\n", 8*r1+i);
		}
		return;
	}
	if (tree->t.type==LONG || tree->t.type == UNLONG) {
		if (r0>=nreg || r1>=nreg) {
			error("register overflow: compiler error");
		}
		s = "mov\t%s,%s\nmov\t%s,%s\n";
		if (r0 < r1)
			printf(s, regname[r1+1], regname[r0+1], regname[r1], regname[r0]);
		else
			printf(s, regname[r1], regname[r0], regname[r1+1], regname[r0+1]);
		return;
	}
	printf("mov\t%s,%s\n", regname[r1], regname[r0]);
}

/*
 * R = R op operand, for the operators the 286 does only in ax and dx.
 *
 * The operand is register r1, or with r1 < 0 the addressable p2.  It is
 * moved to bx when it is an immediate (imul, idiv and div take none), or
 * a register that the operation itself is about to use.  The value in r
 * is moved to ax; ax and dx are saved around the operation when a value
 * c1 is keeping is in them, which is when they are below areg; and the
 * result, ax for a product or quotient, dx for a remainder, is moved to
 * r.  Unsigned division is div; signed is idiv.  The dividend's high
 * word is zero when either operand is unsigned (unsf), and otherwise its
 * sign: c1 leaves an unsigned value divided by a constant as a signed
 * divide, which is right only with a zero high word, as the PDP-11's
 * tables also made it.  A product's low word is the same either way.
 */
muldiv(op, r, r1, p2, areg, unsf)
union tree *p2;
{
	char *ins, *res;
	int sax, sdx, isdiv, opnd;

	switch (op) {
	case TIMES:
	case ASTIMES:
		ins = "imul";
		isdiv = 0;
		break;
	case DIVIDE:
	case ASDIV:
	case MOD:
	case ASMOD:
		ins = "idiv";
		isdiv = 1;
		break;
	case UDIV:
	case ASUDIV:
	case UMOD:
	case ASUMOD:
		ins = "div";
		isdiv = 1;
		break;
	default:
		error("compiler error: muldiv op %d", op);
		return;
	}
	res = op==MOD || op==ASMOD || op==UMOD || op==ASUMOD? "dx": "ax";

	/* the operand: a register, or memory, but not an immediate */
	opnd = -1;
	if (r1 >= 0) {
		if (r1 == 0 || r1 == 1) {
			printf("mov\tbx,%s\n", regname[r1]);
			opnd = BXREG;
		} else
			opnd = r1;
	} else if (p2->t.op==CON || p2->t.op==AMPER) {
		printf("mov\tbx,");
		pname(p2, 0);
		putchar('\n');
		opnd = BXREG;
	}

	sax = r != 0 && 0 < areg;
	sdx = r != 1 && 1 < areg;
	if (sax)
		printf("push\tax\n");
	if (sdx)
		printf("push\tdx\n");
	if (r != 0)
		printf("mov\tax,%s\n", regname[r]);
	if (isdiv)
		printf(unsf || ins[0]!='i'? "xor\tdx,dx\n": "cwd\n");
	printf("%s\t", ins);
	if (opnd >= 0)
		printf("%s", regname[opnd]);
	else
		pname(p2, 0);
	putchar('\n');
	if (strcmp(regname[r], res) != 0)
		printf("mov\t%s,%s\n", regname[r], res);
	if (sdx)
		printf("pop\tdx\n");
	if (sax)
		printf("pop\tax\n");
}

/*
 * The floating-point helper for an operator: the 286 has no floating
 * point, so every operation is a call (docs/ABI.md section 5).  A helper
 * leaves ax, bx, cx, dx, si, di and bp as it found them, so a table entry
 * that calls one never has to spill a value c1 is holding.
 */
char *
fhelp(op)
{
	switch (op) {
	case PLUS:
	case ASPLUS:
	case INCBEF:
	case INCAFT:
		return("fadd");
	case MINUS:
	case ASMINUS:
	case DECBEF:
	case DECAFT:
		return("fsub");
	case TIMES:
	case ASTIMES:
		return("fmul");
	case DIVIDE:
	case ASDIV:
		return("fdiv");
	}
	error("compiler error: no floating point helper for op %d", op);
	return("fadd");
}

/*
 * R = R shifted by a count: register r1 (BXREG for bx, which a table
 * entry has popped the count into), or with r1 < 0 the addressable p2.
 * The 286 shifts by a variable count only in cl.  cx is r2, the highest
 * scratch register, so it holds no value c1 is keeping unless it is r
 * itself, in which case the value is shifted in bx instead, the two
 * exchanged when the count was in bx.
 */
shiftn(op, r, r1, p2)
union tree *p2;
{
	char *ins;
	int v;

	switch (op) {
	case LLSHIFT:
	case ASLSHL:
	case ULLSHIFT:
	case UASLSHL:
		lshiftn(op, r, r1, p2, 0);
		return;
	case RSHIFT:
	case ASRSH:
		if (lshiftn(op, r, r1, p2, 1))
			return;
	}
	switch (op) {
	case LSHIFT:
	case ASLSH:
		ins = "shl";
		break;
	case RSHIFT:
	case ASRSH:
		ins = "sar";
		break;
	case ULSH:
	case ASULSH:
		ins = "shr";
		break;
	default:
		error("compiler error: shiftn op %d", op);
		return;
	}
	v = r;
	if (r == 2 && r1 == BXREG) {
		printf("xchg\tbx,cx\n");
		v = BXREG;
		r1 = 2;
	} else if (r == 2) {
		printf("mov\tbx,cx\n");
		v = BXREG;
	}
	if (r1 != 2) {
		printf("mov\tcx,");
		if (r1 >= 0)
			printf("%s", regname[r1]);
		else
			pname(p2, 0);
		putchar('\n');
	}
	printf("%s\t%s,cl\n", ins, regname[v]);
	if (v != r)
		printf("mov\t%s,%s\n", regname[r], regname[v]);
}

/*
 * Whether the code for tree ends in an instruction that set the flags
 * from its result, as add, sub, and, or, xor and neg do, so that cregtab
 * needs no test after it.  A test would also clear the carry, which
 * PTOI1 (c11.c's pow2) uses: the borrow of the pointer subtraction.
 */
setsflags(tree)
register union tree *tree;
{
	if (tree->t.type==LONG || tree->t.type==UNLONG || isfloat(tree))
		return(0);
	switch (tree->t.op) {
	case PLUS:
	case MINUS:
	case AND:
	case OR:
	case EXOR:
	case NEG:
		return(1);
	}
	return(0);
}

/*
 * R = the long in r:r+1 divided by the int p2, the size of what two
 * pointers point to, for their difference (PTOI): idiv divides dx:ax.
 */
ldivi(r, p2, areg)
union tree *p2;
{
	int sax;

	printf("mov\tbx,");
	pname(p2, 0);
	putchar('\n');
	if (r == 0) {
		printf("idiv\tbx\n");
		return;
	}
	/* r is 1: the long is in dx:cx */
	sax = 0 < areg;
	if (sax)
		printf("push\tax\n");
	printf("mov\tax,dx\nmov\tdx,cx\nidiv\tbx\nmov\tdx,ax\n");
	if (sax)
		printf("pop\tax\n");
}

/*
 * A long shift: the long in r:r+1 shifted by register r1, or with r1 < 0
 * the addressable p2, a bit at a time in a loop counted down in bx.
 * Returns 0, doing nothing, if the operator (a signed >>) is not long:
 * ifword says to check.
 */
lshiftn(op, r, r1, p2, ifword)
union tree *p2;
{
	register char *lo, *hi;
	int l;

	if (ifword && cexprtype != LONG && cexprtype != UNLONG)
		return(0);
	lo = regname[r];
	hi = regname[r+1];
	printf("mov\tbx,");
	if (r1 >= 0)
		printf("%s", regname[r1]);
	else
		pname(p2, 0);
	l = isn;
	isn += 2;
	printf("\ntest\tbx,bx\njz\tL%d\nL%d:\n", l+1, l);
	switch (op) {
	case LLSHIFT:
	case ASLSHL:
		printf("shl\t%s,1\nrcl\t%s,1\n", lo, hi);
		break;
	case ULLSHIFT:
	case UASLSHL:
		printf("shr\t%s,1\nrcr\t%s,1\n", hi, lo);
		break;
	default:
		printf("sar\t%s,1\nrcr\t%s,1\n", hi, lo);
	}
	printf("dec\tbx\njnz\tL%d\nL%d:\n", l, l+1);
	return(1);
}

/*
 * The flags of the long in r:r+1 as a test of it against zero would set
 * them: ZF if both words are zero, SF its sign, OF and CF clear.  The high
 * word decides unless it is zero; then the value is not negative, so a
 * low word with its top bit set is tested as 1 instead.
 */
ltest(r)
{
	int l;

	l = isn++;
	printf("test\t%s,%s\njne\tL%d\n", regname[r+1], regname[r+1], l);
	printf("test\t%s,%s\njns\tL%d\n", regname[r], regname[r], l);
	printf("mov\tbx,1\ntest\tbx,bx\nL%d:\n", l);
}

/*
 * Sign-extend the low byte of register r into the whole of it.  cbw does
 * it for ax; the 286 has no movsx for the others.
 */
psext(r)
{
	if (r==0)
		printf("cbw\n");
	else
		printf("mov\t%s,%s\nsar\t%s,7\n", hregname[r], bregname[r],
		    hregname[r]);
}
