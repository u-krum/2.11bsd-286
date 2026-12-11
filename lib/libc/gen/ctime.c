/*
 * Copyright (c) 1987 Regents of the University of California.
 * This file may be freely redistributed provided that this
 * notice remains attached.
 */

#if defined(LIBC_SCCS) && !defined(lint)
static char sccsid[] = "@(#)ctime.c	1.1 (Berkeley) 3/25/87";
#endif LIBC_SCCS and not lint

#include "sys/param.h"
#include "sys/time.h"
#include "tzfile.h"

char *
ctime(t)
time_t *t;
{
	struct tm	*localtime();
	char	*asctime();

	return(asctime(localtime(t)));
}

/*
** A la X3J11
*/

char *
asctime(timeptr)
register struct tm *	timeptr;
{
	static char	wday_name[DAYS_PER_WEEK][3] = {
		"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
	};
	static char	mon_name[MONS_PER_YEAR][3] = {
		"Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
	};
	static char	result[26];

	(void) sprintf(result, "%.3s %.3s%3d %02d:%02d:%02d %d\n",
		wday_name[timeptr->tm_wday],
		mon_name[timeptr->tm_mon],
		timeptr->tm_mday, timeptr->tm_hour,
		timeptr->tm_min, timeptr->tm_sec,
		TM_YEAR_BASE + timeptr->tm_year);
	return result;
}

#ifndef TRUE
#define TRUE		1
#define FALSE		0
#endif /* !TRUE */

extern char *		getenv();
extern char *		strcpy();
extern char *		strcat();
struct tm *		offtime();

struct ttinfo {				/* time type information */
	long		tt_gmtoff;	/* GMT offset in seconds */
	int		tt_isdst;	/* used to set tm_isdst */
	int		tt_abbrind;	/* abbreviation list index */
};

struct state {
	int		timecnt;
	int		typecnt;
	int		charcnt;
	time_t		ats[TZ_MAX_TIMES];
	unsigned char	types[TZ_MAX_TIMES];
	struct ttinfo	ttis[TZ_MAX_TYPES];
	char		chars[TZ_MAX_CHARS + 1];
};

static struct state	s;

static int		tz_is_set;

char *			tzname[2] = {
	"GMT",
	"GMT"
};

#ifdef USG_COMPAT
time_t			timezone = 0;
int			daylight = 0;
#endif /* USG_COMPAT */

static long
detzcode(codep)
char *	codep;
{
	register long	result;
	register int	i;

	result = 0;
	for (i = 0; i < 4; ++i)
		result = (result << 8) | (codep[i] & 0xff);
#if defined(__amd64__)
	/* LP64 long does not wrap at 32 bits like the PDP's did:
	 * negative BE32 values (west-of-Greenwich offsets) must be
	 * sign-extended explicitly. */
	if (result & 0x80000000L)
		result -= 0x100000000L;
#endif
	return result;
}

static
tzload(name)
register char *	name;
{
	register int	i;
	register int	fid;

	if (name == 0 && (name = TZDEFAULT) == 0)
		return -1;
	{
		register char *	p;
		register int	doaccess;
		char		fullname[MAXPATHLEN];

		doaccess = name[0] == '/';
		if (!doaccess) {
			if ((p = TZDIR) == 0)
				return -1;
			if ((strlen(p) + strlen(name) + 1) >= sizeof fullname)
				return -1;
			(void) strcpy(fullname, p);
			(void) strcat(fullname, "/");
			(void) strcat(fullname, name);
			/*
			** Set doaccess if '.' (as in "../") shows up in name.
			*/
			while (*name != '\0')
				if (*name++ == '.')
					doaccess = TRUE;
			name = fullname;
		}
		if (doaccess && access(name, 4) != 0)
			return -1;
		if ((fid = open(name, 0)) == -1)
			return -1;
	}
	{
		register char *			p;
		register struct tzhead *	tzhp;
		char				buf[sizeof s];

		i = read(fid, buf, sizeof buf);
		if (close(fid) != 0 || i < sizeof *tzhp)
			return -1;
		tzhp = (struct tzhead *) buf;
		s.timecnt = (int) detzcode(tzhp->tzh_timecnt);
		s.typecnt = (int) detzcode(tzhp->tzh_typecnt);
		s.charcnt = (int) detzcode(tzhp->tzh_charcnt);
		if (s.timecnt > TZ_MAX_TIMES ||
			s.typecnt == 0 ||
			s.typecnt > TZ_MAX_TYPES ||
			s.charcnt > TZ_MAX_CHARS)
				return -1;
		if (i < sizeof *tzhp +
			s.timecnt * (4 + sizeof (char)) +
			s.typecnt * (4 + 2 * sizeof (char)) +
			s.charcnt * sizeof (char))
				return -1;
		p = buf + sizeof *tzhp;
		for (i = 0; i < s.timecnt; ++i) {
			s.ats[i] = detzcode(p);
			p += 4;
		}
		for (i = 0; i < s.timecnt; ++i)
			s.types[i] = (unsigned char) *p++;
		for (i = 0; i < s.typecnt; ++i) {
			register struct ttinfo *	ttisp;

			ttisp = &s.ttis[i];
			ttisp->tt_gmtoff = detzcode(p);
			p += 4;
			ttisp->tt_isdst = (unsigned char) *p++;
			ttisp->tt_abbrind = (unsigned char) *p++;
		}
		for (i = 0; i < s.charcnt; ++i)
			s.chars[i] = *p++;
		s.chars[i] = '\0';	/* ensure '\0' at end */
	}
	/*
	** Check that all the local time type indices are valid.
	*/
	for (i = 0; i < s.timecnt; ++i)
		if (s.types[i] >= s.typecnt)
			return -1;
	/*
	** Check that all abbreviation indices are valid.
	*/
	for (i = 0; i < s.typecnt; ++i)
		if (s.ttis[i].tt_abbrind >= s.charcnt)
			return -1;
	/*
	** Set tzname elements to initial values.
	*/
	tzname[0] = tzname[1] = &s.chars[0];
#ifdef USG_COMPAT
	timezone = s.ttis[0].tt_gmtoff;
	daylight = 0;
#endif /* USG_COMPAT */
	for (i = 1; i < s.typecnt; ++i) {
		register struct ttinfo *	ttisp;

		ttisp = &s.ttis[i];
		if (ttisp->tt_isdst) {
			tzname[1] = &s.chars[ttisp->tt_abbrind];
#ifdef USG_COMPAT
			daylight = 1;
#endif /* USG_COMPAT */ 
		} else {
			tzname[0] = &s.chars[ttisp->tt_abbrind];
#ifdef USG_COMPAT
			timezone = ttisp->tt_gmtoff;
#endif /* USG_COMPAT */ 
		}
	}
	return 0;
}

static
tzsetkernel()
{
	struct timeval	tv;
	struct timezone	tz;
	char	*tztab();

	if (gettimeofday(&tv, &tz))
		return -1;
	s.timecnt = 0;		/* UNIX counts *west* of Greenwich */
	s.ttis[0].tt_gmtoff = tz.tz_minuteswest * -SECS_PER_MIN;
	s.ttis[0].tt_abbrind = 0;
	(void)strcpy(s.chars, tztab(tz.tz_minuteswest, 0));
	tzname[0] = tzname[1] = s.chars;
#ifdef USG_COMPAT
	timezone = tz.tz_minuteswest * 60;
	daylight = tz.tz_dsttime;
#endif /* USG_COMPAT */
	return 0;
}

static
tzsetgmt()
{
	s.timecnt = 0;
	s.ttis[0].tt_gmtoff = 0;
	s.ttis[0].tt_abbrind = 0;
	(void) strcpy(s.chars, "GMT");
	tzname[0] = tzname[1] = s.chars;
#ifdef USG_COMPAT
	timezone = 0;
	daylight = 0;
#endif /* USG_COMPAT */
}

#if defined(__amd64__)
/*
** POSIX TZ string fallback (amd64): the rootfs carries no zoneinfo
** files and tzload() only reads TZif binaries, so a TZ value like
** "UTC", "GMT0", "PST8PDT,M3.2.0/2,M11.1.0/2" or "EST5EDT" (US
** rules by default) is parsed here into the same struct state.
** Grammar: std offset [dst [offset][,start[/time],end[/time]]]
** with Jn / n / Mm.w.d rules; offsets are the POSIX sign (added
** to local time to get UTC).
*/
struct tz_prule {
	int	kind;		/* 0=Jn  1=n  2=Mm.w.d */
	int	julian;		/* Jn: 1..365, n: 0..365 */
	int	month, week, dow;
	long	secs;		/* time of day, may exceed a day */
};

static int
tzp_leap(y)
	int y;
{
	return ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0);
}

static long
tzp_days(y, m, d)
	int y, m, d;
{
	static int ml[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
	long days = 0;
	int yy, mm;

	for (yy = 1970; yy < y; ++yy)
		days += tzp_leap(yy) ? 366 : 365;
	for (mm = 1; mm < m; ++mm) {
		days += ml[mm - 1];
		if (mm == 2 && tzp_leap(y))
			days++;
	}
	return (days + (d - 1));
}

/* Parse an abbreviation: alpha run, or <...> (allows +,-,digits). */
static int
tzp_name(pp, dst, dstsz)
	char **pp, *dst;
	int dstsz;
{
	char *p = *pp;
	register int n = 0;

	if (*p == '<') {
		p++;
		while (*p && *p != '>' && n < dstsz - 1)
			dst[n++] = *p++;
		if (*p != '>')
			return (-1);
		p++;
	} else {
		while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) {
			if (n < dstsz - 1)
				dst[n++] = *p;
			p++;
		}
		if (n == 0)
			return (-1);
	}
	dst[n] = '\0';
	*pp = p;
	return (0);
}

/* Parse [+-]hh[:mm[:ss]]; returns seconds with the POSIX sign. */
static long
tzp_offset(pp)
	char **pp;
{
	char *p = *pp;
	long v = 0;
	int neg = 0, part;

	if (*p == '-') {
		neg = 1;
		p++;
	} else if (*p == '+')
		p++;
	for (part = 0; part < 3; ++part) {
		long x = 0;
		int any = 0;
		while (*p >= '0' && *p <= '9') {
			x = x * 10 + (*p++ - '0');
			any = 1;
		}
		if (!any)
			break;
		v = v * 60 + x;
		if (*p != ':')
			break;
		p++;
	}
	while (part < 2) {
		v *= 60;
		part++;
	}
	*pp = p;
	return (neg ? -v : v);
}

static int
tzp_rule(pp, rp)
	char **pp;
	struct tz_prule *rp;
{
	char *p = *pp;
	int x;

	rp->secs = 2 * 3600L;
	if (*p == 'J') {
		rp->kind = 0;
		p++;
	} else if (*p == 'M') {
		rp->kind = 2;
		p++;
	} else if (*p >= '0' && *p <= '9') {
		rp->kind = 1;
	} else
		return (-1);
	x = 0;
	while (*p >= '0' && *p <= '9')
		x = x * 10 + (*p++ - '0');
	if (rp->kind == 2) {
		rp->month = x;
		if (*p != '.')
			return (-1);
		p++;
		x = 0;
		while (*p >= '0' && *p <= '9')
			x = x * 10 + (*p++ - '0');
		rp->week = x;
		if (*p != '.')
			return (-1);
		p++;
		x = 0;
		while (*p >= '0' && *p <= '9')
			x = x * 10 + (*p++ - '0');
		rp->dow = x;
		if (rp->month < 1 || rp->month > 12 || rp->week < 1 ||
		    rp->week > 5 || rp->dow < 0 || rp->dow > 6)
			return (-1);
	} else {
		rp->julian = x;
		if (rp->kind == 0 && (x < 1 || x > 365))
			return (-1);
		if (rp->kind == 1 && x > 365)
			return (-1);
	}
	if (*p == '/') {
		p++;
		rp->secs = tzp_offset(&p);
	}
	*pp = p;
	return (0);
}

static long
tzp_epoch(rp, year, gmtoff_before)
	struct tz_prule *rp;
	int year;
	long gmtoff_before;
{
	static int ml[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
	long days;

	if (rp->kind == 2) {
		long first = tzp_days(year, rp->month, 1);
		int dow1 = (int)((first + 4) % 7);	/* 1970-01-01: Thu */
		int dom = 1 + ((rp->dow - dow1 + 7) % 7) +
		    (rp->week - 1) * 7;
		int monlen = ml[rp->month - 1] +
		    (rp->month == 2 && tzp_leap(year) ? 1 : 0);
		if (dom > monlen)
			dom -= 7;
		days = tzp_days(year, rp->month, dom);
	} else {
		days = tzp_days(year, 1, 1) + rp->julian - 1;
		if (rp->kind == 0 && tzp_leap(year) && rp->julian >= 60)
			days++;
	}
	return (days * 86400L + rp->secs - gmtoff_before);
}

static int
tzparse(name)
	char *name;
{
	char stdabbr[16], dstabbr[16];
	long stdoff, dstoff;	/* POSIX-sign values */
	struct tz_prule start, end;
	int have_dst = 0, have_rule = 0;
	char *p = name;
	int i, n;

	if (*p == ':')
		p++;
	if (tzp_name(&p, stdabbr, sizeof(stdabbr)) != 0)
		return (-1);
	if (*p == '/')
		return (-1);	/* a zone name, not a POSIX string */
	stdoff = 0;
	if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')
		stdoff = tzp_offset(&p);
	if (*p == '\0') {
		/* abbreviation only: fixed zone at the parsed offset */
		s.timecnt = 0;
		s.typecnt = 1;
		s.ttis[0].tt_gmtoff = -stdoff;
		s.ttis[0].tt_isdst = 0;
		s.ttis[0].tt_abbrind = 0;
		(void)strcpy(s.chars, stdabbr);
		s.charcnt = (int)strlen(stdabbr) + 1;
		tzname[0] = tzname[1] = s.chars;
#ifdef USG_COMPAT
		timezone = (int)stdoff;
		daylight = 0;
#endif
		return (0);
	}
	if (tzp_name(&p, dstabbr, sizeof(dstabbr)) != 0)
		return (-1);
	have_dst = 1;
	dstoff = stdoff - 3600;
	if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')
		dstoff = tzp_offset(&p);
	if (*p == ',') {
		p++;
		if (tzp_rule(&p, &start) != 0 || *p != ',')
			return (-1);
		p++;
		if (tzp_rule(&p, &end) != 0)
			return (-1);
		have_rule = 1;
	}
	if (*p != '\0')
		return (-1);
	if (!have_rule) {	/* modern US rules */
		start.kind = 2; start.month = 3; start.week = 2;
		start.dow = 0; start.secs = 2 * 3600L;
		end.kind = 2; end.month = 11; end.week = 1;
		end.dow = 0; end.secs = 2 * 3600L;
	}
	/* transitions for 1970..2038, sorted below */
	{
		long ats[TZ_MAX_TIMES];
		unsigned char tys[TZ_MAX_TIMES];
		int y, j;

		n = 0;
		for (y = 1970; y <= 2038; ++y) {
			long e1 = tzp_epoch(&start, y, -stdoff);
			long e2 = tzp_epoch(&end, y, -dstoff);
			if (n < TZ_MAX_TIMES) {
				ats[n] = e1; tys[n] = 1; n++;
			}
			if (n < TZ_MAX_TIMES) {
				ats[n] = e2; tys[n] = 0; n++;
			}
		}
		for (i = 1; i < n; ++i) {	/* insertion sort by epoch */
			long at = ats[i];
			int ty = tys[i];
			for (j = i; j > 0 && ats[j - 1] > at; --j) {
				ats[j] = ats[j - 1];
				tys[j] = tys[j - 1];
			}
			ats[j] = at;
			tys[j] = (unsigned char)ty;
		}
		s.timecnt = n;
		for (i = 0; i < n; ++i) {
			s.ats[i] = (time_t)ats[i];
			s.types[i] = tys[i];
		}
	}
	s.typecnt = 2;
	s.ttis[0].tt_gmtoff = -stdoff;
	s.ttis[0].tt_isdst = 0;
	s.ttis[0].tt_abbrind = 0;
	s.ttis[1].tt_gmtoff = -dstoff;
	s.ttis[1].tt_isdst = 1;
	s.ttis[1].tt_abbrind = (int)strlen(stdabbr) + 1;
	(void)strcpy(s.chars, stdabbr);
	(void)strcpy(s.chars + strlen(stdabbr) + 1, dstabbr);
	s.charcnt = (int)(strlen(stdabbr) + 1 + strlen(dstabbr) + 1);
	tzname[0] = s.chars;
	tzname[1] = s.chars + s.ttis[1].tt_abbrind;
#ifdef USG_COMPAT
	timezone = (int)stdoff;
	daylight = have_dst;
#endif
	return (0);
}
#endif /* __amd64__ */

void
tzset()
{
	register char *	name;

	tz_is_set = TRUE;
	name = getenv("TZ");
	if (!name || *name) {			/* did not request GMT */
		if (name && !tzload(name))	/* requested name worked */
			return;
#if defined(__amd64__)
		if (name && *name && !tzparse(name))
			return;		/* POSIX TZ string worked */
#endif
		if (!tzload((char *)0))		/* default name worked */
			return;
		if (!tzsetkernel())		/* kernel guess worked */
			return;
	}
	tzsetgmt();				/* GMT is default */
}

struct tm *
localtime(timep)
time_t *	timep;
{
	register struct ttinfo *	ttisp;
	register struct tm *		tmp;
	register int			i;
	time_t				t;

	if (!tz_is_set)
		(void) tzset();
	t = *timep;
	if (s.timecnt == 0 || t < s.ats[0]) {
		i = 0;
		while (s.ttis[i].tt_isdst)
			if (++i >= s.timecnt) {
				i = 0;
				break;
			}
	} else {
		for (i = 1; i < s.timecnt; ++i)
			if (t < s.ats[i])
				break;
		i = s.types[i - 1];
	}
	ttisp = &s.ttis[i];
	/*
	** To get (wrong) behavior that's compatible with System V Release 2.0
	** you'd replace the statement below with
	**	tmp = offtime((time_t) (t + ttisp->tt_gmtoff), 0L);
	*/
	tmp = offtime(&t, ttisp->tt_gmtoff);
	tmp->tm_isdst = ttisp->tt_isdst;
	tzname[tmp->tm_isdst] = &s.chars[ttisp->tt_abbrind];
	tmp->tm_zone = &s.chars[ttisp->tt_abbrind];
	return tmp;
}

struct tm *
gmtime(clock)
time_t *	clock;
{
	register struct tm *	tmp;

	tmp = offtime(clock, 0L);
	tzname[0] = "GMT";
	tmp->tm_zone = "GMT";		/* UCT ? */
	return tmp;
}

static int	mon_lengths[2][MONS_PER_YEAR] = {
	31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
	31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
};

static int	year_lengths[2] = {
	DAYS_PER_NYEAR, DAYS_PER_LYEAR
};

struct tm *
offtime(clock, offset)
time_t *	clock;
long		offset;
{
	register struct tm *	tmp;
	register long		days;
	register long		rem;
	register int		y;
	register int		yleap;
	register int *		ip;
	static struct tm	tm;

	tmp = &tm;
	days = *clock / SECS_PER_DAY;
	rem = *clock % SECS_PER_DAY;
	rem += offset;
	while (rem < 0) {
		rem += SECS_PER_DAY;
		--days;
	}
	while (rem >= SECS_PER_DAY) {
		rem -= SECS_PER_DAY;
		++days;
	}
	tmp->tm_hour = (int) (rem / SECS_PER_HOUR);
	rem = rem % SECS_PER_HOUR;
	tmp->tm_min = (int) (rem / SECS_PER_MIN);
	tmp->tm_sec = (int) (rem % SECS_PER_MIN);
	tmp->tm_wday = (int) ((EPOCH_WDAY + days) % DAYS_PER_WEEK);
	if (tmp->tm_wday < 0)
		tmp->tm_wday += DAYS_PER_WEEK;
	y = EPOCH_YEAR;
	if (days >= 0)
		for ( ; ; ) {
			yleap = isleap(y);
			if (days < (long) year_lengths[yleap])
				break;
			++y;
			days = days - (long) year_lengths[yleap];
		}
	else do {
		--y;
		yleap = isleap(y);
		days = days + (long) year_lengths[yleap];
	} while (days < 0);
	tmp->tm_year = y - TM_YEAR_BASE;
	tmp->tm_yday = (int) days;
	ip = mon_lengths[yleap];
	for (tmp->tm_mon = 0; days >= (long) ip[tmp->tm_mon]; ++(tmp->tm_mon))
		days = days - (long) ip[tmp->tm_mon];
	tmp->tm_mday = (int) (days + 1);
	tmp->tm_isdst = 0;
	tmp->tm_zone = "";
	tmp->tm_gmtoff = offset;
	return tmp;
}
