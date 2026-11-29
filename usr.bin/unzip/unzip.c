/*
 * unzip - list, test and extract the files of a zip archive (unzip.1).
 *
 * The archive's directory at its end is what is believed; it is read an
 * entry at a time, so an archive may have thousands.  Stored and deflated
 * files, up to the format's 4G; no zip64, encryption or archives in
 * parts.
 *
 * An archive is not trusted: a name that is absolute or climbs with ".."
 * is refused, and so is one that goes through a symbolic link below the
 * directory extracted into, as an archive's own link could.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/file.h>
#include <errno.h>
#include <stdio.h>

#include "unzip.h"

#define	MAXNAME		1024		/* a path and its zero */
#define	INSIZE		1024

#define	END_SIG		0x06054b50L	/* the end of the directory */
#define	DIR_SIG		0x02014b50L	/* a file in the directory */
#define	FILE_SIG	0x04034b50L	/* before a file's data */

extern	int errno;
char	*strerror(), *strchr(), *strrchr();
off_t	lseek();
struct	tm *localtime();

#ifndef S_ISDIR
#define	S_ISDIR(m)	(((m) & S_IFMT) == S_IFDIR)
#endif

/* A file, as the directory describes it. */
struct entry {
	unsigned e_system;		/* who made it: 3 is Unix */
	unsigned e_flags;
	unsigned e_method;
	unsigned e_time, e_date;	/* MS-DOS's, in local time */
	word32	e_crc;
	word32	e_csize, e_usize;
	word32	e_attr;			/* for Unix, the mode in the top half */
	word32	e_offset;		/* of the local header */
	word32	e_mtime;		/* Unix's time, or 0 if not given */
	char	e_name[MAXNAME];
};

static	int lflag, nflag, oflag, pflag, qflag, tflag;
static	char *destination;
static	char **patterns;
static	char *matched;			/* which patterns have named a file */
static	int npatterns;

static	char *zipname;
static	int zip = -1;
static	word32 shift;			/* bytes before the archive proper */
static	struct entry ent;
static	int failed;

static	u8 inbuf[INSIZE];
static	word32 remaining;		/* compressed bytes not yet read */
static	word32 crc;
static	int outfd;			/* -1 when only testing */
static	int write_failed;
static	int linking;			/* collecting a link's target */
static	char target[MAXNAME];
static	unsigned targetlen;

/* ------------------------------------------------------------- the CRC */

word32	crc_tab[256];

#ifdef i286
int	crc_update();			/* unzip286.s */
#else
static
crc_update(cp, p, n)
	word32 *cp;
	register u8 *p;
	register unsigned n;
{
	register word32 c;

	for (c = *cp; n; n--)
		c = crc_tab[(c ^ *p++) & 255] ^ (c >> 8);
	*cp = c;
}
#endif

static
crc_init()
{
	register int i, k;
	word32 c;

	for (i = 0; i < 256; i++) {
		c = i;
		for (k = 0; k < 8; k++)
			c = c & 1 ? 0xedb88320L ^ (c >> 1) : c >> 1;
		crc_tab[i] = c;
	}
}

/* ------------------------------------------------------------- reading */

static
die(what, why)
	char *what, *why;
{
	fprintf(stderr, "unzip: %s: %s\n", what, why);
	exit(1);
}

/* A name from the archive, with what a terminal would obey made harmless. */
static char *
shown(s)
	register char *s;
{
	static char buf[MAXNAME];
	register char *p;

	for (p = buf; *s; s++)
		*p++ = (*s >= 0 && *s < ' ') || *s == 0177 ? '?' : *s;
	*p = '\0';
	return (buf);
}

static
complain(why)
	char *why;
{
	fprintf(stderr, "unzip: %s: %s\n", shown(ent.e_name), why);
	failed = 1;
}

static unsigned
get16(p)
	register u8 *p;
{
	return (p[0] | (unsigned)p[1] << 8);
}

static word32
get32(p)
	register u8 *p;
{
	return ((word32)get16(p) | (word32)get16(p + 2) << 16);
}

static
seek(where)
	word32 where;
{
	if (lseek(zip, (off_t)where, 0) == (off_t)-1)
		die(zipname, strerror(errno));
}

/* Exactly n bytes of the archive. */
static
take(p, n)
	register u8 *p;
	unsigned n;
{
	int got;

	while (n) {
		got = read(zip, (char *)p, n);
		if (got < 0)
			die(zipname, strerror(errno));
		if (got == 0)
			die(zipname, "the archive is cut off");
		p += got;
		n -= got;
	}
}

/*
 * Find the record that ends the directory, which only the archive's
 * comment, at most 65535 bytes, may follow: where the directory starts,
 * and in *countp how many files it has.
 */
static word32
find_directory(countp)
	unsigned *countp;
{
	static u8 end[22];
	off_t size;
	word32 low, top, at, found, dirsize, diroffset;
	register int i, n;

	size = lseek(zip, (off_t)0, 2);
	if (size == (off_t)-1)
		die(zipname, strerror(errno));
	if (size < 22)
		die(zipname, "not a zip archive");
	low = size > 65535L + 22 ? size - 65535L - 22 : 0;
	/* look backwards, a buffer at a time, the buffers overlapping */
	top = size;
	for (;;) {
		at = top - low > INSIZE ? top - INSIZE : low;
		n = top - at;
		seek(at);
		take(inbuf, n);
		for (i = n - 4; i >= 0; i--)
			if (inbuf[i] == 'P' && get32(inbuf + i) == END_SIG &&
			    at + i + 22 <= size)
				break;
		if (i >= 0)
			break;
		if (at == low)
			die(zipname, "not a zip archive, or it is cut off");
		top = at + 3;
	}
	found = at + i;
	seek(found);
	take(end, 22);
	*countp = get16(end + 10);
	dirsize = get32(end + 12);
	diroffset = get32(end + 16);
	if (get16(end + 4) != 0 || get16(end + 6) != 0 ||
	    get16(end + 8) != *countp)
		die(zipname, "an archive in parts is not supported");
	if (*countp == 0xffff || dirsize == 0xffffffffL ||
	    diroffset == 0xffffffffL)
		die(zipname, "a zip64 archive is not supported");
	if (dirsize > found || diroffset > found - dirsize)
		die(zipname, "the archive's directory is wrong");
	shift = found - dirsize - diroffset;
	return (found - dirsize);
}

/* The extended timestamp among an entry's extra fields: Unix's time. */
static
extra_fields(n)
	unsigned n;
{
	u8 h[4], t[5];
	unsigned size;

	while (n >= 4) {
		take(h, 4);
		n -= 4;
		size = get16(h + 2);
		if (size > n)
			break;
		n -= size;
		if (get16(h) == 0x5455 && size >= 5) {
			take(t, 5);
			size -= 5;
			if (t[0] & 1)
				ent.e_mtime = get32(t + 1);
		}
		if (lseek(zip, (off_t)size, 1) == (off_t)-1)
			die(zipname, strerror(errno));
	}
	if (n && lseek(zip, (off_t)n, 1) == (off_t)-1)
		die(zipname, strerror(errno));
}

/* The directory's entry at where into ent: where the next one is. */
static word32
read_entry(where)
	word32 where;
{
	u8 h[46];
	unsigned nlen, elen, clen;

	seek(where);
	take(h, 46);
	if (get32(h) != DIR_SIG)
		die(zipname, "the archive's directory is wrong");
	ent.e_system = h[5];
	ent.e_flags = get16(h + 8);
	ent.e_method = get16(h + 10);
	ent.e_time = get16(h + 12);
	ent.e_date = get16(h + 14);
	ent.e_crc = get32(h + 16);
	ent.e_csize = get32(h + 20);
	ent.e_usize = get32(h + 24);
	nlen = get16(h + 28);
	elen = get16(h + 30);
	clen = get16(h + 32);
	ent.e_attr = get32(h + 38);
	ent.e_offset = get32(h + 42);
	ent.e_mtime = 0;
	if (nlen >= MAXNAME)
		die(zipname, "a name in it is too long");
	take((u8 *)ent.e_name, nlen);
	ent.e_name[nlen] = '\0';
	if (strlen(ent.e_name) != nlen)
		die(zipname, "a name in it has a zero byte");
	extra_fields(elen);
	return (where + 46 + nlen + elen + clen);
}

/* ------------------------------------------------------------- the data */

/* inflate()'s input: the entry's compressed bytes. */
more_input(pp)
	u8 **pp;
{
	int n;

	n = remaining < INSIZE ? (int)remaining : INSIZE;
	if (n == 0)
		return (0);
	n = read(zip, (char *)inbuf, n);
	if (n <= 0)
		return (0);
	remaining -= n;
	*pp = inbuf;
	return (n);
}

/* n bytes to outfd, in pieces a write() can count in an int. */
static
save(p, n)
	register char *p;
	register unsigned n;
{
	int m;

	for (; n; n -= m, p += m) {
		m = n < 0x4000 ? (int)n : 0x4000;
		if (write(outfd, p, m) != m) {
			write_failed = errno ? errno : EIO;
			return (-1);
		}
	}
	return (0);
}

/* The next n bytes of the file, from window[]. */
put_output(n)
	unsigned n;
{
	crc_update(&crc, window, n);
	if (linking) {
		if (n >= MAXNAME - targetlen)
			return (-1);
		bcopy((char *)window, target + targetlen, n);
		targetlen += n;
	} else if (outfd >= 0)
		return (save((char *)window, n));
	return (0);
}

/*
 * Pass the entry's contents to put_output() and check them: 0 if they
 * are all there and right.  Complaints are made here.
 */
static
contents()
{
	u8 h[30];
	unsigned n;
	int r;

	if (ent.e_flags & 1) {
		complain("it is encrypted");
		return (-1);
	}
	if (ent.e_method != 0 && ent.e_method != 8) {
		complain("it is compressed in a way unzip does not know");
		return (-1);
	}
	seek(ent.e_offset + shift);
	take(h, 30);
	if (get32(h) != FILE_SIG) {
		complain("its data is not where the directory says");
		return (-1);
	}
	seek(ent.e_offset + shift + 30 + get16(h + 26) + get16(h + 28));
	remaining = ent.e_csize;
	crc = 0xffffffffL;
	write_failed = 0;
	errno = 0;
	if (ent.e_method == 8)
		r = inflate(ent.e_usize);
	else {
		r = ent.e_csize == ent.e_usize ? 0 : -1;
		while (r == 0 && remaining) {
			n = remaining < 0x4000 ? (unsigned)remaining : 0x4000;
			take(window, n);
			remaining -= n;
			r = put_output(n);
		}
	}
	if (write_failed) {
		complain(strerror(write_failed));
		return (-1);
	}
	if (r < 0) {
		complain("the compressed data is bad");
		return (-1);
	}
	if ((crc ^ 0xffffffffL) != ent.e_crc) {
		complain("the CRC is wrong");
		return (-1);
	}
	return (0);
}

/* ------------------------------------------------------------ extracting */

/*
 * Shell patterns: * any run of characters, / among them, ? any one,
 * [a-z] and [!a-z] one of a set.
 */
static
match(p, s)
	register char *p, *s;
{
	int not, found;

	for (; *p; p++, s++) {
		switch (*p) {
		case '*':
			while (p[1] == '*')
				p++;
			if (p[1] == '\0')
				return (1);
			for (; *s; s++)
				if (match(p + 1, s))
					return (1);
			return (0);
		case '?':
			if (*s == '\0')
				return (0);
			break;
		case '[':
			if (*s == '\0')
				return (0);
			not = p[1] == '!' || p[1] == '^';
			if (not)
				p++;
			found = 0;
			for (p++; *p && *p != ']'; p++)
				if (p[1] == '-' && p[2] && p[2] != ']') {
					if (*s >= *p && *s <= p[2])
						found = 1;
					p += 2;
				} else if (*s == *p)
					found = 1;
			if (*p == '\0' || found == not)
				return (0);
			break;
		default:
			if (*p != *s)
				return (0);
		}
	}
	return (*s == '\0');
}

static
wanted()
{
	register int i;
	int yes;

	if (npatterns == 0)
		return (1);
	yes = 0;
	for (i = 0; i < npatterns; i++)
		if (match(patterns[i], ent.e_name))
			matched[i] = yes = 1;
	return (yes);
}

/* Whether name stays below the directory it is extracted into. */
static
safe(name)
	register char *name;
{
	register char *p;

	if (*name == '/' || *name == '\0')
		return (0);
	for (p = name; *p; p++) {
		if ((*p > 0 && *p < ' ') || *p == 0177)
			return (0);
		if ((p == name || p[-1] == '/') && p[0] == '.' &&
		    p[1] == '.' && (p[2] == '/' || p[2] == '\0'))
			return (0);
	}
	return (1);
}

/*
 * Make the directory path names if it is not there.  It may not be a
 * link, or anything else.
 */
static
directory(path)
	char *path;
{
	struct stat st;

	if (lstat(path, &st) == 0) {
		if (S_ISDIR(st.st_mode))
			return (0);
		complain((st.st_mode & S_IFMT) == S_IFLNK ?
		    "its path goes through a symbolic link" :
		    "its path goes through what is not a directory");
		return (-1);
	}
	if (mkdir(path, 0777) < 0) {
		complain(strerror(errno));
		return (-1);
	}
	return (0);
}

/* MS-DOS's date and time, in local time, as Unix's. */
static long
seconds(year, month, day, hour, minute, second)
	int year, month, day, hour, minute, second;
{
	static int before[12] = {
		0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
	};
	long days;

	days = (year - 1970) * 365L + (year - 1969) / 4 + before[month - 1] +
	    day - 1;
	if (month > 2 && year % 4 == 0)
		days++;
	return (((days * 24 + hour) * 60 + minute) * 60 + second);
}

static long
modified()
{
	struct tm *tm;
	long t, local;
	int month, day;

	if (ent.e_mtime)
		return (ent.e_mtime);
	month = (ent.e_date >> 5) & 15;
	day = ent.e_date & 31;
	if (month < 1 || month > 12 || day < 1)
		return (0L);
	t = seconds(1980 + (ent.e_date >> 9), month, day, ent.e_time >> 11,
	    (ent.e_time >> 5) & 63, (ent.e_time & 31) * 2);
	/* take off how far local time is from Greenwich's then */
	tm = localtime(&t);
	local = seconds(1900 + tm->tm_year, tm->tm_mon + 1, tm->tm_mday,
	    tm->tm_hour, tm->tm_min, tm->tm_sec);
	return (t - (local - t));
}

static
extract()
{
	static char path[MAXNAME];
	register char *p;
	char *start;
	struct stat st;
	struct timeval times[2];
	unsigned mode, type;
	int is_directory;
	long t;

	if (!safe(ent.e_name)) {
		complain("a name that is refused, as it could lead elsewhere");
		return;
	}
	if (strlen(destination) + strlen(ent.e_name) + 2 > MAXNAME) {
		complain("the path is too long");
		return;
	}
	if (*destination)
		sprintf(path, "%s/", destination);
	else
		path[0] = '\0';
	start = path + strlen(path);
	strcat(path, ent.e_name);

	mode = 0666;
	type = 0;
	if (ent.e_system == 3 && (ent.e_attr >> 16) != 0) {
		type = (unsigned)(ent.e_attr >> 16) & S_IFMT;
		mode = (unsigned)(ent.e_attr >> 16) & 0777;
	}
	is_directory = path[strlen(path) - 1] == '/';

	/* the directories on the way, each of them a real one */
	for (p = start; p = strchr(p, '/'); p++) {
		if (p == start || p[-1] == '/')
			continue;
		*p = '\0';
		if (directory(path) < 0)
			return;
		*p = '/';
	}
	if (is_directory)
		return;

	if (lstat(path, &st) == 0) {
		if (S_ISDIR(st.st_mode)) {
			complain("a directory is in the way");
			return;
		}
		if (nflag)
			return;
		if (!oflag) {
			complain("it exists (-o replaces, -n passes over)");
			return;
		}
	}

	if (type == S_IFLNK) {
		linking = 1;
		targetlen = 0;
		outfd = -1;
		if (contents() == 0) {
			target[targetlen] = '\0';
			unlink(path);
			if (symlink(target, path) < 0)
				complain(strerror(errno));
			else if (!qflag)
				printf("    linking: %s\n", shown(path));
		}
		linking = 0;
		return;
	}
	/* a new file: never through a link that is there */
	unlink(path);
	outfd = open(path, O_WRONLY | O_CREAT | O_EXCL, mode);
	if (outfd < 0) {
		complain(strerror(errno));
		return;
	}
	if (!qflag) {
		printf(" extracting: %s\n", shown(path));
		fflush(stdout);
	}
	if (contents() < 0) {
		close(outfd);
		unlink(path);
		return;
	}
	if (close(outfd) < 0) {
		complain(strerror(errno));
		unlink(path);
		return;
	}
	t = modified();
	if (t) {
		times[0].tv_sec = times[1].tv_sec = t;
		times[0].tv_usec = times[1].tv_usec = 0;
		utimes(path, times);
	}
}

/* ------------------------------------------------------------------ main */

static
usage()
{
	fprintf(stderr,
	    "usage: unzip [-lnopqt] [-d directory] file.zip [pattern ...]\n");
	exit(2);
}

main(argc, argv)
	int argc;
	char **argv;
{
	extern char *optarg;
	extern int optind;
	char *calloc();
	word32 where, total;
	unsigned count, i, files;
	int c, k;

	destination = "";
	while ((c = getopt(argc, argv, "d:lnopqt")) != EOF)
		switch (c) {
		case 'd':
			destination = optarg;
			break;
		case 'l':
			lflag = 1;
			break;
		case 'n':
			nflag = 1;
			break;
		case 'o':
			oflag = 1;
			break;
		case 'p':
			pflag = 1;
			break;
		case 'q':
			qflag = 1;
			break;
		case 't':
			tflag = 1;
			break;
		default:
			usage();
		}
	if (optind >= argc || lflag + pflag + tflag > 1 || (nflag && oflag))
		usage();
	zipname = argv[optind++];
	patterns = argv + optind;
	npatterns = argc - optind;
	matched = calloc(npatterns + 1, 1);
	if (matched == 0)
		die(zipname, "out of memory");
	zip = open(zipname, O_RDONLY, 0);
	if (zip < 0)
		die(zipname, strerror(errno));
	crc_init();
	where = find_directory(&count);
	if (*destination && !lflag && !pflag && !tflag &&
	    mkdir(destination, 0777) < 0 && errno != EEXIST)
		die(destination, strerror(errno));

	if (lflag)
		printf("    Length      Date    Time    Name\n");
	total = 0;
	files = 0;
	for (i = 0; i < count; i++) {
		where = read_entry(where);
		if (!wanted())
			continue;
		files++;
		total += ent.e_usize;
		if (lflag)
			printf("%10lu  %4d-%02d-%02d %02d:%02d   %s\n",
			    ent.e_usize, 1980 + (ent.e_date >> 9),
			    (ent.e_date >> 5) & 15, ent.e_date & 31,
			    ent.e_time >> 11, (ent.e_time >> 5) & 63,
			    shown(ent.e_name));
		else if (tflag) {
			outfd = -1;
			if (contents() == 0 && !qflag)
				printf("    testing: %s  OK\n",
				    shown(ent.e_name));
		} else if (pflag) {
			outfd = 1;
			contents();
		} else
			extract();
	}
	if (lflag)
		printf("%10lu                     %u file%s\n", total, files,
		    files == 1 ? "" : "s");
	for (k = 0; k < npatterns; k++)
		if (!matched[k]) {
			fprintf(stderr, "unzip: %s: no file matches\n",
			    patterns[k]);
			failed = 1;
		}
	if (tflag && !failed)
		printf("No errors in %u file%s of %s.\n", files,
		    files == 1 ? "" : "s", zipname);
	exit(failed);
}
