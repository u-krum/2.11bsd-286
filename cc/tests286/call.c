/*
 * calls through function pointers that are not simple names: in arrays,
 * in structures reached by pointer and by index, returned by functions,
 * and with arguments that are themselves calls. The shape the kernel's
 * device switches use, (*bdevsw[major(dev)].d_open)(dev, flag).
 */
add(a, b)
{
	return (a + b);
}

sub(a, b)
{
	return (a - b);
}

mul(a, b)
{
	return (a * b);
}

int	(*ops[3])() = { add, sub, mul };

struct sw {
	char	*s_name;
	int	(*s_fn)();
	int	(*s_fn2)();
	int	s_k;
} sws[3] = {
	"add",	add,	mul,	1,
	"sub",	sub,	add,	2,
	"mul",	mul,	sub,	3,
};

struct sw *swp = &sws[1];

int (*
pick(i))()
{
	return (ops[i % 3]);
}

long
lmul(a, b)
long a, b;
{
	return (a * b);
}

long	(*lfp)() = lmul;

struct lsw {
	int	pad;
	long	(*l_fn)();
} lsws[2] = { 0, lmul, 1, lmul };

apply(fn, a, b)
int (*fn)();
{
	return ((*fn)(a, b));
}

main()
{
	register int i;
	register struct sw *q;
	int t;

	t = 0;
	for (i = 0; i < 3; i++) {
		p("ops", (*ops[i])(7, 3));
		p("sws", (*sws[i].s_fn)(i, 10));
		p("sws2", (*sws[i].s_fn2)(10, i + 2));
		t += (*sws[2 - i].s_fn)((*ops[i])(i, 1), sws[i].s_k);
	}
	p("t", t);
	p("swp", (*swp->s_fn)(100, 1) + (*swp->s_fn2)(1, 2));
	p("swp1", (*(swp + 1)->s_fn)(6, 7));
	for (q = sws; q < &sws[3]; q++)
		p(q->s_name, (*q->s_fn)(q->s_k, 4));
	p("pick", (*pick(4))(9, 2) + (*pick(5))(9, 2));
	p("apply", apply(sws[2].s_fn, 6, 6) + apply(ops[1], 1, 8));
	pl("lfp", (*lfp)(70000L, 3L));
	pl("lsws", (*lsws[1].l_fn)(-5L, 40000L));
	return ((*ops[2])(2, 21));
}
