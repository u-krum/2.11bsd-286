/*
 * C second pass -- tables
 */

#if	!defined(lint) && defined(DOSCCS)
static	char	sccsid[] = "@(#)c13.c	2.1 (2.11BSD GTE) 10/4/94";
#endif

#include "c1.h"
/*
 * Operator dope table-- see description in c0.
 */
int opdope[] = {
	000000,	/* EOFC (0) */
	000000,	/* ; */
	000000,	/* { */
	000000,	/* } */
	036000,	/* [ */
	002000,	/* ] */
	036000,	/* ( */
	002000,	/* ) */
	014201,	/* : */
	007001,	/* , */
	000000,	/* field selection (10) */
	000000,	/* reverse field selection */
	000001,	/* temporary field selection */
	000001,	/* int->ptr */
	000001,	/* ptr->int */
	000001,	/* long->ptr */
	000001,	/* field assignment */
	000001,	/* >> unsigned */
	000001,	/* >>= unsigned */
	000000,	/* keyword */
	000400,	/* name (20) */
	000400,	/* short constant */
	000400,	/* string */
	000400,	/* float */
	000400,	/* double */
	000400,	/* long const */
	000400,	/* long const <= 16 bits */
	000400,	/* autoi, *r++ */
	000400,	/* autod, *--r */
	000400,	/* () empty arglist */
	034213,	/* ++pre (30) */
	034213,	/* --pre */
	034213,	/* ++post */
	034213,	/* --post */
	034220,	/* !un */
	034202,	/* &un */
	034220,	/* *un */
	034200,	/* -un */
	034220,	/* ~un */
	036001,	/* . (structure reference) */
	030101,	/* + (40) */
	030001,	/* - */
	032101,	/* * */
	032001,	/* / */
	032001,	/* % */
	026061,	/* >> */
	026061,	/* << */
	020161,	/* & */
	016161,	/* | */
	016161,	/* ^ */
	036001,	/* -> (50) */
	001000,	/* int -> double */
	001000,	/* double -> int */
	000001,	/* && */
	000001,	/* || */
	030001, /* &~ */
	001000,	/* double -> long */
	001000,	/* long -> double */
	001000,	/* integer -> long */
	000000,	/* long -> integer */
	022005,	/* == (60) */
	022005,	/* != */
	024005,	/* <= */
	024005,	/* < */
	024005,	/* >= */
	024005,	/* > */
	024005,	/* <p */
	024005,	/* <=p */
	024005,	/* >p */
	024005,	/* >=p */
	012213,	/* += (70) */
	012213,	/* -= */
	012213,	/* *= */
	012213,	/* /= */
	012213,	/* %= */
	012253,	/* >>= */
	012253,	/* <<= */
	012253,	/* &= */
	012253,	/* |= */
	012253,	/* ^= */
	012213,	/* = (80) */
	030001, /* & for tests */
	032001,	/*  * (long) */
	032001,	/*  / (long) */
	032001,	/* % (long) */
	012253,	/* &= ~ */
	012213,	/* *= (long) */
	012213,	/* /= (long) */
	012213,	/* %= (long) */
	000000,	/* (89) */
	014201,	/* question '?' (90) */
	026061,	/* long << */
	012253,	/* long <<= */
	000101,	/* max */
	000101,	/* maxp */
	000101,	/* min */
	000101,	/* minp */
	000001,	/* , */
	000000,	/* call1 */
	000000,	/* call2 */
	036001,	/* call (100) */
	036000,	/* mcall */
	000000,	/* goto */
	000000,	/* jump cond */
	000000,	/* branch cond */
	000400,	/* set nregs */
	000000, /* load */
	030001,	/* ptoi1 */
	000000,	/* (108) */
	000000,	/* int->char */
	000000,	/* force r0 (110) */
	000000,	/* branch */
	000000,	/* label */
	000000,	/* nlabel */
	000000,	/* rlabel */
	000000,	/* structure assign */
	000001,	/* struct assignment setup */
	032001,	/* unsigned / */
	032001,	/* unsigned % */
	012213,	/* unsigned /= */
	012213,	/* unsigned %= (120) */
	032001, /* unsigned long * */
	032001, /* unsigned long / */
	032001, /* unsigned long % */
	012213, /* unsigned long *= */
	012213, /* unsigned long /= */
	012213, /* unsigned long %= */
	01000,  /* unsigned long -> float(double) */
	026061, /* unsigned long >> */
	012253, /* unsigned long >>= (129) */
};

char	*opntab[] = {
	0,			/* 0 */
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	":",
	",",
	"field select",		/* 10 */
	0,
	0,
	"int->ptr",
	"ptr->int",
	"long->ptr",
	"field assign",
	">>",
	">>=",
	"keyword",
	"name",			/* 20 */
	"short constant",
	"string",
	"float",
	"double",
	"long constant",
	"long constant",
	"*r++",
	"*--r",
	"()",
	"++pre",		/* 30 */
	"--pre",
	"++post",
	"--post",
	"!un",
	"&",
	"*",
	"-",
	"~",
	".",
	"+",			/* 40 */
	"-",
	"*",
	"/",
	"%",
	">>",
	"<<",
	"&",
	"|",
	"^",
	"->",			/* 50 */
	"int->double",
	"double->int",
	"&&",
	"||",
	"&~",
	"double->long",
	"long->double",
	"integer->long",
	"long->integer",
	"==",			/* 60 */
	"!=",
	"<=",
	"<",
	">=",
	">",
	"<p",
	"<=p",
	">p",
	">=p",
	"+=",			/* 70 */
	"-=",
	"*=",
	"/=",
	"%=",
	">>=",
	"<<=",
	"&=",
	"|=",
	"^=",
	"=",			/* 80 */
	"& for tests",
	"*",
	"/",
	"%",
	"&= ~",
	"*=",
	"/=",
	"%=",
	0,
	"?",			/* 90 */
	"<<",
	"<<=",
	"\\/",
	"\\/",
	"/\\",
	"/\\",
	",",
	"call1",
	"call2",
	"call",			/* 100 */
	"mcall",
	"goto",
	"jump cond",
	"branch cond",
	"set nregs",
	"load value",
	"ptr->integer",
	0,
	"int->char",
	"force register",	/* 110 */
	"branch",
	"label",
	"nlabel",
	"rlabel",
	"=structure",
	"= (struct setup)",
	"/",
	"%",
	"/=",
	"%=",			/* 120 */
	"*",			/* unsigned long */
	"/",			/* unsigned long */
	"%",			/* unsigned long */
	"*=",			/* unsigned long */
	"/=",			/* unsigned long */
	"%=",			/* unsigned long */
	"u_long->double", 	/* unsigned long */
	">>",			/* unsigned long */
	">>=",			/* 129 unsigned long */
};

/*
 * Register names: c1 numbers registers, docs/ABI.md section 3 says which
 * each number is.  r0-r2 are scratch, r3 (bx) is the address register,
 * which no value is kept in, r4 and r5 are the register variables, and
 * FRAMEREG is the frame pointer.  Only r0-r3 have byte halves.
 */
char	*regname[] = { "ax", "dx", "cx", "bx", "si", "di", "bp" };
char	*bregname[] = { "al", "dl", "cl", "bl" };
char	*hregname[] = { "ah", "dh", "ch", "bh" };

/*
 * Strings for instruction tables.
 */
char	mov[]	= "mov";
char	cmp[]	= "cmp";
char	add[]	= "add";
char	sub[]	= "sub";
char	inc[]	= "inc";
char	dec[]	= "dec";
char	adc[]	= "adc";
char	sbb[]	= "sbb";
char	and[]	= "and";
char	or[]	= "or";
char	xor[]	= "xor";
char	neg[]	= "neg";
char	not[]	= "not";
char	shl[]	= "shl";
char	sar[]	= "sar";
char	shr[]	= "shr";
char	slmul[]	= "lmul";
char	sldiv[]	= "ldiv";
char	slrem[]	= "lrem";
char	uldiv[] = "uldiv";
char	ulrem[] = "ulrem";
char	ualdiv[] = "ualdiv";
char	ualrem[] = "ualrem";
char	almul[]	= "almul";
char	aldiv[]	= "aldiv";
char	alrem[]	= "alrem";
char	je[]	= "je";
char	jne[]	= "jne";
char	jle[]	= "jle";
char	jg[]	= "jg";
char	jl[]	= "jl";
char	jge[]	= "jge";
char	jbe[]	= "jbe";
char	ja[]	= "ja";
char	jb[]	= "jb";
char	jae[]	= "jae";
char	js[]	= "js";
char	jns[]	= "jns";
char	nop[]	= "; never";
char	jmp[]	= "jmp";
char	jmijne[] = "js\tL%d\njne";
char	jmijeq[] = "js\tL%d\nje";

/*
 * Names the code tables and c1 itself may refer to, declared extern at
 * the end of every file that does not define them (see doexterns).
 */
char	*helpers[] = {
	"cret",
	slmul, sldiv, slrem, uldiv, ulrem, ualdiv, ualrem, almul, aldiv, alrem,
	"fltacc", "fptr", "fres", "fcmpres",
	"fadd", "fsub", "fmul", "fdiv", "fcmp", "fneg",
	"fldd", "fldf", "fstd", "fstf", "fzero",
	"fint", "flng", "fif", "flf", "fulf",
	0
};

/*
 * Instruction tables, accessed by
 * I (first operand) or I' (second) macros.
 */

struct instab instab[] = {
	LOAD,	mov,	mov,
	ASSIGN,	mov,	mov,
	EQUAL,	cmp,	cmp,
	NEQUAL,	cmp,	cmp,
	LESSEQ,	cmp,	cmp,
	LESS,	cmp,	cmp,
	GREATEQ,cmp,	cmp,
	GREAT,	cmp,	cmp,
	LESSEQP,cmp,	cmp,
	LESSP,	cmp,	cmp,
	GREATQP,cmp,	cmp,
	GREATP,	cmp,	cmp,
	PLUS,	add,	inc,
	ASPLUS,	add,	inc,
	MINUS,	sub,	dec,
	ASMINUS,sub,	dec,
	INCBEF,	add,	inc,
	DECBEF,	sub,	dec,
	INCAFT,	add,	inc,
	DECAFT,	sub,	dec,
	AND,	and,	and,
	ASAND,	and,	and,
	TAND,	"test",	"test",
	OR,	or,	or,
	ASOR,	or,	or,
	EXOR,	xor,	xor,
	ASXOR,	xor,	xor,
	NEG,	neg,	neg,
	COMPL,	not,	not,
	LSHIFT,	shl,	shl,
	ASLSH,	shl,	shl,
	RSHIFT,	sar,	sar,
	ASRSH,	sar,	sar,
	ULSH,	shr,	shr,	/* on the 286, unsigned >> */
	ASULSH,	shr,	shr,
	LTIMES,	slmul,	slmul,
	LDIV,	sldiv,	sldiv,
	LMOD,	slrem,	slrem,
	LASTIMES,almul,	almul,
	LASDIV,	aldiv,	aldiv,
	LASMOD,	alrem,	alrem,
	ULTIMES,slmul,	slmul,		/* symmetry */
	ULDIV,	uldiv,	uldiv,
	ULMOD,	ulrem,	ulrem,
	ULASTIMES,almul,almul,		/* symmetry */
	ULASDIV,ualdiv,	ualdiv,
	ULASMOD,ualrem,	ualrem,
	0,	0,	0};

/*
 * Similar table for relationals.
 * The first string is for the positive
 * test, the second for the inverted one.
 *
 * The '200+' entries are used in tests against 0 of a value whose flags
 * an arithmetic instruction set, where the overflow flag may be set and
 * only the sign and zero flags mean anything: as on the PDP-11, signed
 * tests use the sign alone (js, jns), and the unsigned ones reduce to
 * equality, always or never.
 */
struct instab branchtab[] = {
	EQUAL,	je,	jne,
	NEQUAL,	jne,	je,
	LESSEQ,	jle,	jg,
	LESS,	jl,	jge,
	GREATEQ,jge,	jl,
	GREAT,	jg,	jle,
	LESSEQP,jbe,	ja,
	LESSP,	jb,	jae,
	GREATQP,jae,	jb,
	GREATP,	ja,	jbe,
	200+EQUAL,	je,	jne,
	200+NEQUAL,	jne,	je,
	200+LESSEQ,	jmijeq,	jmijne,
	200+LESS,	js,	jns,
	200+GREATEQ,	jns,	js,
	200+GREAT,	jmijne,	jmijeq,
	200+LESSEQP,	je,	jne,
	200+LESSP,	nop,	jmp,
	200+GREATQP,	jmp,	nop,
	200+GREATP,	jne,	je,
	0,	0,	0 };
