/*
 * printf.c - the printf family (vfmt and friends), split from
 * libc.c so it can be built with SSE (for %f/%e/%g varargs) while
 * the rest of libc stays -mno-sse. See Makefile64.
 */

#include <stdio.h>
#include <string.h>
#include <errno.h>

/* %f/%e/%g formatting (libc.o is built with SSE; see Makefile64).
 * Digit generation in double arithmetic with one lookahead digit
 * for rounding; values beyond 2^64 fall back to %e form. */
static char *
fmt_float(char *out, int conv, int prec, double v, int plus, int space,
    int alt)
{
	char *p = out;
	int upper = (conv == 'F' || conv == 'E' || conv == 'G');
	union { double d; unsigned long u; } uv;
	int neg;

	uv.d = v;
	if (uv.d != uv.d) {		/* NaN */
		(void)strcpy(p, upper ? "NAN" : "nan");
		return (p);
	}
	neg = (int)(uv.u >> 63);
	if (neg)
		v = -v;
	if (v > 1.7976931348623157e308) {	/* Inf */
		(void)strcpy(p, upper ? "INF" : "inf");
		if (neg || plus || space) {
			char sc = neg ? '-' : plus ? '+' : ' ';
			memmove(p + 1, p, strlen(p) + 1);
			*p = sc;
		}
		return (p);
	}
	if (neg)
		*p++ = '-';
	else if (plus)
		*p++ = '+';
	else if (space)
		*p++ = ' ';
	if (conv == 'g' || conv == 'G') {
		int P = prec < 0 ? 6 : prec;
		int exp = 0;
		double m = v;
		char tmp[128];
		char *e;
		if (P == 0)
			P = 1;
		if (m != 0) {
			while (m >= 10) { m /= 10; exp++; }
			while (m < 1) { m *= 10; exp--; }
		}
		if (exp < -4 || exp >= P)
			(void)fmt_float(tmp, upper ? 'E' : 'e', P - 1, v,
			    0, 0, alt);
		else
			(void)fmt_float(tmp, upper ? 'F' : 'f', P - 1 - exp, v,
			    0, 0, alt);
		(void)strcpy(p, tmp);
		if (!alt) {	/* strip trailing zeros, then a bare dot */
			e = p + strlen(p);
			while (e > p && (e[-1] == 'e' || e[-1] == 'E' ||
			    (e[-1] >= '0' && e[-1] <= '9') ||
			    e[-1] == '+' || e[-1] == '-'))
				e--;
			/* e at the 'e' (or end); walk frac zeros back */
			{
				char *dot = p;
				char *q;
				for (q = p; *q && *q != 'e' && *q != 'E'; q++)
					if (*q == '.')
						dot = q;
				if (dot != p) {
					char *end = q;
					while (end > dot + 1 && end[-1] == '0')
						end--;
					if (end[-1] == '.')
						end--;
					(void)memmove(end, q, strlen(q) + 1);
				}
			}
		}
		return (out);
	}
	if (conv == 'e' || conv == 'E') {
		int exp = 0, i;
		double m = v;
		char fd[64];
		if (prec < 0)
			prec = 6;
		if (prec > 40)
			prec = 40;
		if (m != 0) {
			while (m >= 10) { m /= 10; exp++; }
			while (m < 1) { m *= 10; exp--; }
		}
		{
			unsigned long long ip = (unsigned long long)m;
			double fr = m - (double)ip;
			fd[0] = (char)('0' + ip);
			for (i = 1; i <= prec + 1; i++) {
				int d;
				fr *= 10;
				d = (int)fr;
				if (d < 0) d = 0;
				if (d > 9) d = 9;
				fd[i] = (char)('0' + d);
				fr -= (double)d;
			}
			if (fd[prec + 1] >= '5') {
				int j = prec;
				while (j >= 0 && fd[j] == '9') {
					fd[j] = '0';
					j--;
				}
				if (j >= 0)
					fd[j]++;
				else {
					/* 9.99.. rounds to 10.0: renormalize */
					for (j = 0; j <= prec; j++)
						fd[j] = '0';
					fd[0] = '1';
					exp++;
				}
			}
			*p++ = fd[0];
			if (prec > 0 || alt) {
				*p++ = '.';
				for (i = 1; i <= prec; i++)
					*p++ = fd[i];
			}
		}
		*p++ = upper ? 'E' : 'e';
		*p++ = exp < 0 ? '-' : '+';
		{
			int ea = exp < 0 ? -exp : exp;
			char ebuf[8];
			int ei = 0;
			do {
				ebuf[ei++] = (char)('0' + ea % 10);
				ea /= 10;
			} while (ea);
			if (ei == 1)
				*p++ = '0';
			while (ei > 0)
				*p++ = ebuf[--ei];
		}
		*p = '\0';
		return (out);
	}
	/* %f */
	{
		unsigned long long ip;
		double fr;
		char fd[64];
		char ib[32];
		int i, ilen = 0;
		if (prec < 0)
			prec = 6;
		if (prec > 40)
			prec = 40;
		if (v >= 18446744073709551616.0) {	/* >= 2^64: use %e */
			char tmp[128];
			(void)fmt_float(tmp, upper ? 'E' : 'e', prec, v, 0, 0, alt);
			(void)strcpy(p, tmp);
			return (out);
		}
		ip = (unsigned long long)v;
		fr = v - (double)ip;
		for (i = 0; i <= prec; i++) {
			int d;
			fr *= 10;
			d = (int)fr;
			if (d < 0) d = 0;
			if (d > 9) d = 9;
			fd[i] = (char)('0' + d);
			fr -= (double)d;
		}
		if (fd[prec] >= '5') {
			int j = prec - 1;
			while (j >= 0 && fd[j] == '9') {
				fd[j] = '0';
				j--;
			}
			if (j >= 0)
				fd[j]++;
			else
				ip++;
		}
		do {
			ib[ilen++] = (char)('0' + (ip % 10));
			ip /= 10;
		} while (ip);
		while (ilen > 0)
			*p++ = ib[--ilen];
		if (prec > 0 || alt) {
			*p++ = '.';
			for (i = 0; i < prec; i++)
				*p++ = fd[i];
		}
		*p = '\0';
		return (out);
	}
}

static int
fmt_num(char *out, long long v, int base, int upper)
{
	char tmp[32];
	int i = 0, neg = 0;
	unsigned long long uv;
	const char *digs = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	if (v < 0 && base == 10) {
		neg = 1;
		uv = (unsigned long long)-v;
	} else
		uv = (unsigned long long)v;
	do {
		tmp[i++] = digs[uv % (unsigned)base];
		uv /= (unsigned)base;
	} while (uv);
	if (neg)
		tmp[i++] = '-';
	while (i > 0)
		*out++ = tmp[--i];
	*out = '\0';
	return (0);
}

static int
vfmt(FILE *f, char *outbuf, const char *fmt, __builtin_va_list ap)
{
	int count = 0;
	char numbuf[96];
	while (*fmt) {
		if (*fmt != '%') {
			if (f)
				fputc(*fmt, f);
			else
				outbuf[count++] = *fmt;
			fmt++;
			continue;
		}
		fmt++;
		/* flags/width */
		int left = 0, zero = 0, width = 0, plus = 0, space = 0, alt = 0;
		while (*fmt == '-' || *fmt == '0' || *fmt == '+' ||
		    *fmt == ' ' || *fmt == '#') {
			if (*fmt == '-')
				left = 1;
			if (*fmt == '0')
				zero = 1;
			if (*fmt == '+')
				plus = 1;
			if (*fmt == ' ')
				space = 1;
			if (*fmt == '#')
				alt = 1;
			fmt++;
		}
		while (*fmt >= '0' && *fmt <= '9')
			width = width * 10 + (*fmt++ - '0');
		if (*fmt == '*') {
			width = __builtin_va_arg(ap, int);
			fmt++;
			if (width < 0) {
				left = 1;
				width = -width;
			}
		}
		int prec = -1;
		if (*fmt == '.') {
			fmt++;
			prec = 0;
			if (*fmt == '*') {
				prec = __builtin_va_arg(ap, int);
				fmt++;
			} else while (*fmt >= '0' && *fmt <= '9')
				prec = prec * 10 + (*fmt++ - '0');
		}
		int islong = 0;
		while (*fmt == 'l' || *fmt == 'L') {
			islong = 1;
			fmt++;
		}
		char conv = *fmt++;
		char *str = numbuf;
		int len = 0, numlen = 0, numeric = 0;
		char one[2];
		if (conv == '%') {
			one[0] = '%';
			one[1] = 0;
			str = one;
			len = 1;
		} else if (conv == 'c') {
			one[0] = (char)__builtin_va_arg(ap, int);
			one[1] = 0;
			str = one;
			len = 1;
		} else if (conv == 's' || conv == 'm') {
			str = conv == 'm' ? strerror(errno) :
			    __builtin_va_arg(ap, char *);
			if (str == 0)
				str = "(null)";
			len = (int)strlen(str);
			if (prec >= 0 && len > prec)
				len = prec;
		} else if (conv == 'f' || conv == 'F' || conv == 'e' ||
		    conv == 'E' || conv == 'g' || conv == 'G') {
			double dv = __builtin_va_arg(ap, double);
			(void)fmt_float(numbuf, conv, prec, dv, plus, space, alt);
			prec = -1;	/* already applied */
			numeric = len = (int)strlen(numbuf);
			numlen = len;
			str = numbuf;
		} else if (conv == 'd' || conv == 'i' || conv == 'D') {
			long long v = islong || conv == 'D' ?
			    (long long)__builtin_va_arg(ap, long) :
			    (long long)__builtin_va_arg(ap, int);
			fmt_num(numbuf, v, 10, 0);
			numeric = len = (int)strlen(numbuf);
			numlen = len;
		} else if (conv == 'u' || conv == 'x' || conv == 'X' ||
		    conv == 'o' || conv == 'p') {
			unsigned long long v = islong ?
			    __builtin_va_arg(ap, unsigned long) :
			    __builtin_va_arg(ap, unsigned int);
			int base = (conv == 'o') ? 8 :
			    (conv == 'x' || conv == 'X' || conv == 'p') ? 16 : 10;
			if (conv == 'p') {
				numbuf[0] = '0';
				numbuf[1] = 'x';
				fmt_num(numbuf + 2, (long long)v, 16, 0);
			} else
				fmt_num(numbuf, (long long)v, base, conv == 'X');
			numeric = len = (int)strlen(numbuf);
			numlen = len;
		} else {
			one[0] = conv;
			one[1] = 0;
			str = one;
			len = 1;
		}
		(void)numlen;
		if (prec > len - (numbuf[0] == '-') && numeric) {
			/* zero-pad numerics to precision (sign first) */
			int digits = len - (numbuf[0] == '-');
			int z = prec - digits, i2 = 0;
			char tmp2[48];
			const char *src = numbuf;
			if (*src == '-') {
				tmp2[i2++] = '-';
				src++;
			}
			while (z-- > 0)
				tmp2[i2++] = '0';
			while (*src)
				tmp2[i2++] = *src++;
			tmp2[i2] = 0;
			strcpy(numbuf, tmp2);
			len = i2;
			str = numbuf;
		}
		int pad = width - len;
		if (!left && pad > 0 && zero && numeric) {
			while (pad-- > 0) {
				if (f)
					fputc('0', f);
				else
					outbuf[count++] = '0';
			}
			pad = 0;
		}
		while (!left && pad-- > 0) {
			if (f)
				fputc(' ', f);
			else
				outbuf[count++] = ' ';
		}
		while (len-- > 0) {
			if (f)
				fputc(*str, f);
			else
				outbuf[count++] = *str;
			str++;
		}
		while (left && pad-- > 0) {
			if (f)
				fputc(' ', f);
			else
				outbuf[count++] = ' ';
		}
	}
	if (!f)
		outbuf[count] = '\0';
	return (count);
}

int vprintf(const char *fmt, __builtin_va_list ap)
{
	int r = vfmt(stdout, (char *)0, fmt, ap);
	fflush(stdout);
	return (r);
}

int printf(const char *fmt, ...)
{
	__builtin_va_list ap;
	int r;
	__builtin_va_start(ap, fmt);
	r = vprintf(fmt, ap);
	__builtin_va_end(ap);
	return (r);
}

int fprintf(FILE *f, const char *fmt, ...)
{
	__builtin_va_list ap;
	int r;
	__builtin_va_start(ap, fmt);
	r = vfmt(f, (char *)0, fmt, ap);
	__builtin_va_end(ap);
	if (f == stderr)
		fflush(f);
	return (r);
}

int vfprintf(FILE *f, const char *fmt, __builtin_va_list ap)
{
	int r = vfmt(f, (char *)0, fmt, ap);
	if (f == stderr)
		fflush(f);
	return (r);
}

int vsprintf(char *buf, const char *fmt, __builtin_va_list ap)
{
	return (vfmt((FILE *)0, buf, fmt, ap));
}

int vsnprintf(char *buf, unsigned long n, const char *fmt, __builtin_va_list ap)
{
	char tmp[1024];
	int r = vfmt((FILE *)0, tmp, fmt, ap);
	if (n) {
		unsigned long i = 0;
		while (i + 1 < n && tmp[i]) {
			buf[i] = tmp[i];
			i++;
		}
		buf[i] = '\0';
	}
	return (r);
}

int sprintf(char *buf, const char *fmt, ...)
{
	__builtin_va_list ap;
	int r;
	__builtin_va_start(ap, fmt);
	r = vfmt((FILE *)0, buf, fmt, ap);
	__builtin_va_end(ap);
	return (r);
}

int snprintf(char *buf, unsigned long n, const char *fmt, ...)
{
	__builtin_va_list ap;
	int r;
	char tmp[1024];
	__builtin_va_start(ap, fmt);
	r = vfmt((FILE *)0, tmp, fmt, ap);
	__builtin_va_end(ap);
	if (n) {
		unsigned long i = 0;
		while (i + 1 < n && tmp[i]) {
			buf[i] = tmp[i];
			i++;
		}
		buf[i] = '\0';
	}
	return (r);
}


/* atof: decimal string -> double (libc.o is SSE-built; printf(1)
 * and awk-style callers get the usual %e/%f forms). */
double atof(const char *p)
{
	double v = 0, frac = 0, div = 1;
	int neg = 0, exp = 0, eneg = 0;

	while (*p == ' ' || *p == '\t' || *p == '\n')
		p++;
	if (*p == '-') {
		neg = 1;
		p++;
	} else if (*p == '+')
		p++;
	while (*p >= '0' && *p <= '9')
		v = v * 10 + (*p++ - '0');
	if (*p == '.') {
		p++;
		while (*p >= '0' && *p <= '9') {
			frac = frac * 10 + (*p++ - '0');
			div *= 10;
		}
		v += frac / div;
	}
	if (*p == 'e' || *p == 'E') {
		p++;
		if (*p == '-') {
			eneg = 1;
			p++;
		} else if (*p == '+')
			p++;
		while (*p >= '0' && *p <= '9')
			exp = exp * 10 + (*p++ - '0');
	}
	if (eneg)
		exp = -exp;
	while (exp > 0) {
		v *= 10;
		exp--;
	}
	while (exp < 0) {
		v /= 10;
		exp++;
	}
	return (neg ? -v : v);
}

/* --- libm subset for awk (exp/log/sqrt) ---------------------------
 * Double arithmetic here is fine: this TU is built with SSE. */

__attribute__((weak)) double sqrt(double x)
{
	union { double d; unsigned long u; } v;
	double y;
	int i, e;

	if (x <= 0)
		return (0);
	v.d = x;
	e = (int)((v.u >> 52) & 0x7ff) - 1023;
	/* seed: 2^ceil(e/2) * 1.5, within a factor ~2.8 of the result */
	v.u = (unsigned long)((e >= 0 ? (e + 1) / 2 : e / 2) + 1023) << 52;
	y = v.d * 1.5;
	for (i = 0; i < 10; i++)
		y = 0.5 * (y + x / y);
	return (y);
}

__attribute__((weak)) double exp(double x)
{
	int k, i;
	double r, term, sum, p2, base;
	unsigned long kk;

	if (x > 709.0) {	/* overflow */
		union { double d; unsigned long u; } v;
		v.u = 0x7ff0000000000000UL;
		return (v.d);
	}
	if (x < -745.0)
		return (0);
	k = (int)(x * 1.4426950408889634 + (x >= 0 ? 0.5 : -0.5));
	r = x - (double)k * 0.6931471803691238;
	r -= (double)k * 1.9082149292705877e-10;
	term = 1;
	sum = 1;
	for (i = 1; i <= 18; i++) {
		term *= r / (double)i;
		sum += term;
	}
	base = k >= 0 ? 2.0 : 0.5;
	kk = (unsigned long)(k >= 0 ? k : -k);
	p2 = 1;
	while (kk) {
		if (kk & 1)
			p2 *= base;
		base *= base;
		kk >>= 1;
	}
	return (sum * p2);
}

__attribute__((weak)) double log(double x)
{
	union { double d; unsigned long u; } v;
	double f, y, z, z2, term, sum;
	int e, i;

	if (x < 0) {	/* NaN */
		v.u = 0x7ff8000000000000UL;
		return (v.d);
	}
	if (x == 0) {	/* -Inf */
		v.u = 0xfff0000000000000UL;
		return (v.d);
	}
	v.d = x;
	e = (int)((v.u >> 52) & 0x7ff) - 1023;
	v.u = (v.u & 0x000fffffffffffffUL) | (1023UL << 52);
	f = v.d;			/* in [1,2) */
	f = sqrt(sqrt(sqrt(sqrt(f))));	/* f^(1/16) in [1, 2^(1/16)) */
	z = (f - 1) / (f + 1);
	z2 = z * z;
	term = z;
	sum = 0;
	for (i = 1; i <= 25; i += 2) {
		sum += term / (double)i;
		term *= z2;
	}
	return (32 * sum + (double)e * 0.6931471805599453);
}
