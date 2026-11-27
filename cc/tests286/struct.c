/* structures: assignment, arguments, results, members, bit-fields */
struct	w1 { int a; } x1, y1;
struct	w2 { int a, b; } x2, y2;
struct	w3 { int a; char c; int b; } x3, y3;
struct	w10 { int v[10]; } x10, y10, a10[3];
struct	node { int key; struct w3 in; struct node *next; } n1, n2, *np;
struct	bits {
	unsigned lo : 3;
	unsigned mid : 6;
	unsigned hi : 7;
	int	after;
	unsigned w : 16;
} bf, *bp;

struct w3
mk3(a, b)
{
	struct w3 t;

	t.a = a;
	t.c = 'q';
	t.b = b;
	return (t);
}

sum10(s)
struct w10 s;
{
	register int i, t;

	t = 0;
	for (i = 0; i < 10; i++)
		t += s.v[i];
	s.v[0] = 999;		/* a copy: the caller's is unchanged */
	return (t);
}

int
key(p)
struct node *p;
{
	return (p->key + p->in.b);
}

main()
{
	register int i;
	struct w10 loc;
	struct w3 r;

	x1.a = 11;
	y1 = x1;
	p("w1", y1.a);
	x2.a = 21; x2.b = 22;
	y2 = x2;
	p("w2", y2.a + y2.b);
	x3.a = 31; x3.c = 'z'; x3.b = 33;
	y3 = x3;
	p("w3", y3.a + y3.c + y3.b);
	for (i = 0; i < 10; i++)
		x10.v[i] = i * 7;
	y10 = x10;
	a10[1] = y10;
	loc = a10[1];
	p("w10", loc.v[9] + a10[1].v[3]);
	p("sum10", sum10(x10));
	p("x10", x10.v[0]);
	r = mk3(4, 5);
	p("mk3", r.a + r.c + r.b);
	p("mk3b", mk3(6, 7).b);
	n1.key = 100;
	n1.in = mk3(1, 2);
	n1.next = &n2;
	n2 = n1;
	n2.key = 200;
	np = &n1;
	p("key", key(np) + key(np->next));
	p("next", np->next->in.a);
	bf.lo = 5;
	bf.mid = 37;
	bf.hi = 100;
	bf.after = -1;
	bf.w = 65000;
	p("lo", bf.lo);
	p("mid", bf.mid);
	p("hi", bf.hi);
	bp = &bf;
	bp->mid += 30;
	bp->lo = 9;		/* truncated to 3 bits */
	p("mid2", bp->mid);
	p("lo2", bp->lo);
	p("hi2", bp->hi);
	pu("w", bp->w);
	p("after", bf.after);
	i = bf.lo = 6;
	p("val", i);
	p("size", sizeof bf + sizeof(struct node) * 10);
	return (y3.b);
}
