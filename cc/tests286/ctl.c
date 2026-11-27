/* control flow: loops, switches (all three kinds), ?:, && and ||, goto */
sw(n)
{
	switch (n) {
	case 1: return (10);
	case 2: return (20);
	case 3: return (30);
	case 5: return (50);
	}
	return (-1);
}

swd(n)
{
	switch (n) {
	case 100: case 101: case 102: case 104: case 105:
	case 106: case 107: case 108: case 109:
		return (n - 100);
	default:
		return (-2);
	}
}

swh(n)
{
	switch (n) {
	case -500: return (1);
	case 7: return (2);
	case 1000: return (3);
	case 2000: return (4);
	case 3: return (5);
	case 30000: return (6);
	case -1: return (7);
	case 64: return (8);
	case 128: return (9);
	case 999: return (10);
	case 5000: return (11);
	case 12: return (12);
	}
	return (0);
}

main()
{
	register int i, n;
	int k;

	n = 0;
	for (i = 0; i < 20; i++) {
		if (i == 3)
			continue;
		if (i > 15)
			break;
		n += i;
	}
	p("for", n);
	i = 0;
	while (i < 100)
		i = i * 2 + 1;
	p("while", i);
	k = 0;
	do
		k += 3;
	while (k < 20);
	p("do", k);
	p("sw", sw(1) + sw(3) + sw(5) + sw(4));
	p("swd", swd(100) + swd(105) + swd(109) + swd(103) + swd(110));
	n = 0;
	for (i = -2; i < 70; i++)
		n += swh(i);
	p("swh", n + swh(-500) + swh(1000) + swh(2000) + swh(30000) + swh(5000));
	p("?:", (n > 0 ? 7 : 8) + (n < 0 ? 100 : 200));
	k = 0;
	if (n > 0 && k == 0)
		k = 1;
	if (n < 0 || k == 1)
		k += 2;
	if (!(n < 0) && !k == 0)
		k += 4;
	p("&&||", k);
	p("val", (n > 0) + (k && n) * 2 + (k || 0) * 4 + !k * 8);
	i = 0;
again:
	if (++i < 5)
		goto again;
	p("goto", i);
	return (0);
}
