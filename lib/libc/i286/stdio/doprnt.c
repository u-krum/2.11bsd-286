/*
 * doprnt.c - printf's engine, for the 286: what upstream's pdp/stdio/
 * doprnt.s and fltpr.s do, in C.
 *
 *	_doprnt(fmt, args, iop)
 *
 * args points at the first argument as the caller pushed it (docs/ABI.md
 * section 4): an int is a word, a long two with the low one first, a
 * double four. The return is the number of characters written.
 *
 * The conversions are upstream's, d o x u c s e f g and %, with D O X U
 * the long forms of d o x u (2.11BSD's; X is long hex, not upper-case
 * hex) and l before any of d o x u making it long; and, beyond what the
 * PDP-11's did, i, E, G, h (ignored), and the - + space # 0 flags. A
 * width or a precision may be *, taken from the arguments.
 *
 * Floating point is always here (the PDP-11 chose between this and a
 * stub by whether the program used floating point at all; docs/ABI.md
 * section 8 says why the 286 cannot tell), through ecvt, fcvt and gcvt.
 * %g is gcvt's, as the PDP-11's was: .5 for a half, and 3.e+05; with the
 * # flag, which it did not have, it is C's.
 */

#include <stdio.h>

#define	BUF	352		/* a %f of the largest double, and more */

char	*ecvt(), *fcvt(), *gcvt();

static	char	digs[] = "0123456789abcdef";

_doprnt(fmt, args, iop)
	register char *fmt;
	int *args;
	FILE *iop;
{
	register int c;
	register char *ap;
	char buf[BUF], *body, *prefix;
	int n, width, prec, ljust, zfill, plus, space, alt, islong;
	int len, plen, pad, i;
	unsigned long v, base;
	char *s, *e;
	double d;

	ap = (char *)args;
	n = 0;
	for (;;) {
		while ((c = *fmt++) != '%') {
			if (c == '\0')
				return (n);
			putc(c, iop);
			n++;
		}
		ljust = zfill = plus = space = alt = islong = 0;
		for (;; fmt++) {
			if (*fmt == '-')
				ljust = 1;
			else if (*fmt == '0')
				zfill = 1;
			else if (*fmt == '+')
				plus = 1;
			else if (*fmt == ' ')
				space = 1;
			else if (*fmt == '#')
				alt = 1;
			else
				break;
		}
		width = 0;
		if (*fmt == '*') {
			width = *(int *)ap;
			ap += sizeof (int);
			fmt++;
			if (width < 0) {
				ljust = 1;
				width = -width;
			}
		} else
			while (*fmt >= '0' && *fmt <= '9')
				width = width * 10 + *fmt++ - '0';
		prec = -1;
		if (*fmt == '.') {
			fmt++;
			prec = 0;
			if (*fmt == '*') {
				prec = *(int *)ap;
				ap += sizeof (int);
				fmt++;
			} else
				while (*fmt >= '0' && *fmt <= '9')
					prec = prec * 10 + *fmt++ - '0';
		}
		for (;; fmt++) {
			if (*fmt == 'l' || *fmt == 'L')
				islong = 1;
			else if (*fmt != 'h')
				break;
		}
		prefix = "";
		body = buf;
		len = 0;
		switch (c = *fmt++) {
		case '\0':
			return (n);

		case 'D':
		case 'O':
		case 'U':
		case 'X':
			islong = 1;
			c += 'a' - 'A';
			/* FALLTHROUGH */
		case 'd':
		case 'i':
		case 'o':
		case 'u':
		case 'x':
			if (islong) {
				v = *(unsigned long *)ap;
				ap += sizeof (long);
			} else {
				if (c == 'd' || c == 'i')
					v = (long)*(int *)ap;
				else
					v = (unsigned)*(int *)ap;
				ap += sizeof (int);
			}
			base = c == 'o' ? 8 : c == 'x' ? 16 : 10;
			if (c == 'd' || c == 'i') {
				if ((long)v < 0) {
					v = -v;
					prefix = "-";
				} else if (plus)
					prefix = "+";
				else if (space)
					prefix = " ";
			}
			s = &buf[BUF];
			while (v) {
				*--s = digs[(int)(v % base)];
				v /= base;
			}
			if (prec < 0 && s == &buf[BUF])
				*--s = '0';
			while (&buf[BUF] - s < prec)
				*--s = '0';
			if (alt && c == 'o' && *s != '0')
				*--s = '0';
			if (alt && c == 'x' && s != &buf[BUF])
				prefix = "0x";
			body = s;
			len = &buf[BUF] - s;
			if (prec >= 0)
				zfill = 0;
			break;

		case 'c':
			buf[0] = *(int *)ap;
			ap += sizeof (int);
			len = 1;
			zfill = 0;
			break;

		case 's':
			body = *(char **)ap;
			ap += sizeof (char *);
			if (body == NULL)
				body = "(null)";
			for (len = 0; body[len] && (prec < 0 || len < prec);
			    len++)
				;
			zfill = 0;
			break;

		case 'e':
		case 'E':
		case 'f':
		case 'g':
		case 'G':
			d = *(double *)ap;
			ap += sizeof (double);
			if (prec < 0)
				prec = 6;
			if ((((unsigned *)&d)[3] & 0x7ff0) == 0x7ff0) {
				/*
				 * an infinity or a NaN: ecvt() would run off
				 * its buffer looking for the digits
				 */
				len = special(buf, (unsigned *)&d, &prefix);
				zfill = 0;
			} else
				len = fltfmt(buf, d, c, prec, alt, &prefix);
			if (*prefix == '\0') {
				if (plus)
					prefix = "+";
				else if (space)
					prefix = " ";
			}
			break;

		default:		/* %% and anything unknown: itself */
			buf[0] = c;
			len = 1;
			zfill = 0;
			break;
		}
		plen = strlen(prefix);
		pad = width - len - plen;
		if (!ljust && !zfill)
			for (; pad > 0; pad--, n++)
				putc(' ', iop);
		for (i = 0; i < plen; i++, n++)
			putc(prefix[i], iop);
		if (!ljust && zfill)
			for (; pad > 0; pad--, n++)
				putc('0', iop);
		for (i = 0; i < len; i++, n++)
			putc(body[i], iop);
		for (; pad > 0; pad--, n++)
			putc(' ', iop);
	}
}

/* "inf" or "nan" for such a double's words w, and "-" for -inf. */
static
special(buf, w, prefix)
	char *buf;
	unsigned *w;
	char **prefix;
{
	if (w[0] || w[1] || w[2] || (w[3] & 0x0f)) {
		strcpy(buf, "nan");
		*prefix = "";
	} else {
		strcpy(buf, "inf");
		*prefix = (w[3] & 0x8000) ? "-" : "";
	}
	return (3);
}

/*
 * d by %e, %f or %g (c) with precision prec into buf, without its sign,
 * which goes in *prefix; the length.
 */
static
fltfmt(buf, d, c, prec, alt, prefix)
	char *buf;
	double d;
	int c, prec, alt;
	char **prefix;
{
	register char *p, *s;
	int decpt, sign, x, i, gfmt;

	gfmt = c == 'g' || c == 'G';
	if (gfmt && !alt) {
		gcvt(d, prec == 0 ? 1 : prec, buf);
		*prefix = "";
		if (buf[0] == '-') {
			*prefix = "-";
			for (p = buf; p[0] = p[1]; p++)
				;
		}
		for (p = buf; *p; p++)
			if (c == 'G' && *p == 'e')
				*p = 'E';
		return (p - buf);
	}
	if (gfmt) {
		if (prec == 0)
			prec = 1;
		s = ecvt(d, prec, &decpt, &sign);
		x = d == 0 ? 0 : decpt - 1;
		if (x < -4 || x >= prec) {
			c = c == 'g' ? 'e' : 'E';
			prec--;
		} else {
			c = 'f';
			prec -= x + 1;
		}
	}
	if (c == 'f')
		s = fcvt(d, prec, &decpt, &sign);
	else
		s = ecvt(d, prec + 1, &decpt, &sign);
	*prefix = sign ? "-" : "";
	p = buf;
	if (c == 'f') {
		if (decpt <= 0)
			*p++ = '0';
		else
			for (i = 0; i < decpt; i++)
				*p++ = *s ? *s++ : '0';
		if (prec > 0 || alt)
			*p++ = '.';
		for (i = 0; i < prec; i++)
			if (decpt < 0) {
				*p++ = '0';
				decpt++;
			} else
				*p++ = *s ? *s++ : '0';
	} else {
		*p++ = *s ? *s++ : '0';
		if (prec > 0 || alt)
			*p++ = '.';
		for (i = 0; i < prec; i++)
			*p++ = *s ? *s++ : '0';
	}
	if (c == 'e' || c == 'E') {
		x = d == 0 ? 0 : decpt - 1;
		*p++ = c;
		if (x < 0) {
			*p++ = '-';
			x = -x;
		} else
			*p++ = '+';
		if (x >= 100)
			*p++ = x / 100 + '0';
		*p++ = x / 10 % 10 + '0';
		*p++ = x % 10 + '0';
	}
	return (p - buf);
}
