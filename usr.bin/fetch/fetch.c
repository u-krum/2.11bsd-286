/*
 * fetch - copy a file from an https: or http: server (fetch.1).
 *
 * HTTP/1.1, one request a connection, with redirects followed and chunked
 * answers undone.  https: is TLS 1.3 without authentication (tls.h): what
 * arrives is private from whoever only listens, and is not shown to come
 * from the server asked.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <signal.h>
#include <errno.h>
#include <stdio.h>

#include "crypto.h"
#include "tls.h"

#define	MAXURL		2048		/* a URL and its zero */
#define	MAXHOST		256
#define	MAXREDIRECT	10

extern	int errno;
char	*strerror(), *strchr(), *strrchr(), *index();

struct url {
	int	u_tls;
	int	u_port;
	char	u_host[MAXHOST];
	char	u_path[MAXURL];
};

char	*io_error;

static	int vflag, qflag, kflag;
static	int timeout = 60;		/* seconds a read or write may wait */
static	int net = -1;			/* the connection */
static	int usetls;
static	char *outname;			/* null for the standard output */
static	int outfd = -1;
static	word32 written;			/* bytes of the answer's body */

static	char text[MAXURL];		/* the URL being fetched */
static	char location[MAXURL];		/* where the answer sends us */
static	struct url url;
static	char line[MAXURL + 64];		/* a line of the answer */
static	char request[MAXURL + MAXHOST + 160];

static	u8 *rp;				/* what has come and is not used */
static	unsigned rn;
static	u8 plain[1024];			/* where an http: answer arrives */

/* Remove what was written of a file that could not be finished. */
static
discard()
{
	struct stat st;

	if (outname && outfd >= 0 && fstat(outfd, &st) == 0 &&
	    (st.st_mode & S_IFMT) == S_IFREG)
		unlink(outname);
}

static
die(what, why)
	char *what, *why;
{
	if (why)
		fprintf(stderr, "fetch: %s: %s\n", what, why);
	else
		fprintf(stderr, "fetch: %s\n", what);
	discard();
	exit(1);
}

static
interrupted()
{
	discard();
	exit(1);
}

/* ------------------------------------------------------------- the network */

/* Wait until net can be read from, or written to. */
static
ready(writing)
	int writing;
{
	fd_set set;
	struct timeval t;
	int n;

	do {
		FD_ZERO(&set);
		FD_SET(net, &set);
		t.tv_sec = timeout;
		t.tv_usec = 0;
		n = select(net + 1, writing ? (fd_set *)0 : &set,
		    writing ? &set : (fd_set *)0, (fd_set *)0, &t);
	} while (n < 0 && errno == EINTR);
	if (n == 0) {
		io_error = "the connection timed out";
		return (-1);
	}
	if (n < 0) {
		io_error = strerror(errno);
		return (-1);
	}
	return (0);
}

/* Some bytes, at most n: their number, 0 at the end, -1 on error. */
static
io_some(p, n)
	u8 *p;
	unsigned n;
{
	int got;

	if (ready(0) < 0)
		return (-1);
	got = read(net, p, n);
	if (got < 0)
		io_error = strerror(errno);
	return (got);
}

io_read(fd, p, n)
	int fd;
	register u8 *p;
	unsigned n;
{
	int got;

	while (n) {
		got = io_some(p, n);
		if (got == 0)
			return (-2);
		if (got < 0)
			return (-1);
		p += got;
		n -= got;
	}
	return (0);
}

io_write(fd, p, n)
	int fd;
	register u8 *p;
	unsigned n;
{
	int put;

	while (n) {
		if (ready(1) < 0)
			return (-1);
		put = write(fd, p, n);
		if (put <= 0) {
			io_error = strerror(errno);
			return (-1);
		}
		p += put;
		n -= put;
	}
	return (0);
}

static
open_connection()
{
	struct hostent *hp;
	struct sockaddr_in sin;
	word32 address;
	char *list[2], **ap;

	address = inet_addr(url.u_host);
	if (address != (word32)0xffffffffL) {
		list[0] = (char *)&address;
		list[1] = 0;
		ap = list;
	} else {
		hp = gethostbyname(url.u_host);
		if (hp == NULL || hp->h_addrtype != AF_INET)
			die(url.u_host, "host unknown");
		ap = hp->h_addr_list;
	}
	/*
	 * The key pair now: after the name server's answer has stirred the
	 * random numbers, and before the server starts to wait for us.
	 */
	if (usetls)
		tls_start();
	for (; *ap; ap++) {
		bzero((char *)&sin, sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_port = htons((u_short)url.u_port);
		bcopy(*ap, (char *)&sin.sin_addr, sizeof(sin.sin_addr));
		if (vflag)
			fprintf(stderr, "* connecting to %s port %u\n",
			    inet_ntoa(sin.sin_addr), url.u_port);
		net = socket(AF_INET, SOCK_STREAM, 0);
		if (net < 0)
			die("socket", strerror(errno));
		if (connect(net, (struct sockaddr *)&sin, sizeof(sin)) == 0)
			return;
		if (ap[1] == 0)
			die(url.u_host, strerror(errno));
		close(net);
	}
	die(url.u_host, "no address");
}

static long
milliseconds(then)
	struct timeval *then;
{
	struct timeval now;
	struct timezone zone;

	gettimeofday(&now, &zone);
	return ((now.tv_sec - then->tv_sec) * 1000L +
	    (now.tv_usec - then->tv_usec) / 1000L);
}

static
secure()
{
	static int warned;
	struct timeval then;
	struct timezone zone;

	if (!kflag && !qflag && !warned) {
		fprintf(stderr, "fetch: warning: the server's certificate is not verified (-k silences this)\n");
		warned = 1;
	}
	gettimeofday(&then, &zone);
	if (tls_handshake(net, url.u_host) < 0)
		die(url.u_host, tls_error);
	if (vflag)
		fprintf(stderr, "* TLS 1.3, X25519, ChaCha20-Poly1305 in %ld ms\n",
		    milliseconds(&then));
}

/* ------------------------------------------------------------- the answer */

/* More of the answer into rp and rn: 0 at its end. */
static
fill()
{
	int n;

	if (usetls) {
		n = tls_read(&rp);
		if (n < 0)
			die(url.u_host, tls_error);
	} else {
		n = io_some(plain, sizeof(plain));
		if (n < 0)
			die(url.u_host, io_error);
		rp = plain;
	}
	rn = n;
	return (n);
}

/*
 * A line, without its end, into line[]: its length, or -1 if the answer
 * ends first.  What does not fit is dropped, and *longp set.
 */
static
get_line(longp)
	int *longp;
{
	register unsigned n;
	register int c;

	n = 0;
	*longp = 0;
	for (;;) {
		if (rn == 0 && fill() == 0)
			return (-1);
		c = *rp++;
		rn--;
		if (c == '\n')
			break;
		if (n < sizeof(line) - 1)
			line[n++] = c;
		else
			*longp = 1;
	}
	if (n && line[n - 1] == '\r')
		n--;
	line[n] = '\0';
	return (n);
}

static
open_output()
{
	if (outname == 0) {
		outfd = 1;
		return;
	}
	outfd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (outfd < 0)
		die(outname, strerror(errno));
}

/*
 * Copy want bytes of the answer out, or with all set whatever there is to
 * its end.  What is short of want is returned.
 */
static word32
copy(want, all)
	word32 want;
	int all;
{
	register unsigned n;

	while (all || want) {
		if (rn == 0 && fill() == 0)
			break;
		n = rn;
		if (!all && want < n)
			n = want;
		if (write(outfd, rp, n) != n)
			die(outname ? outname : "standard output",
			    strerror(errno));
		rp += n;
		rn -= n;
		written += n;
		if (!all)
			want -= n;
	}
	return (want);
}

/* A number in base 10 or 16 at s: -1 if there is none or it is too big. */
static
number(s, base, np)
	register char *s;
	int base;
	word32 *np;
{
	register int d, digits;
	word32 n;

	n = 0;
	for (digits = 0; ; s++, digits++) {
		if (*s >= '0' && *s <= '9')
			d = *s - '0';
		else if (base == 16 && (*s | 040) >= 'a' && (*s | 040) <= 'f')
			d = (*s | 040) - 'a' + 10;
		else
			break;
		if (n > 0x7fffffffL / 16)
			return (-1);
		n = n * base + d;
	}
	*np = n;
	return (digits ? 0 : -1);
}

static
chunked_body()
{
	word32 n;
	int toolong, length;
	static char cut[] = "the answer was cut off";

	for (;;) {
		if (get_line(&toolong) < 0)
			die(url.u_host, cut);
		if (toolong || number(line, 16, &n) < 0)
			die(url.u_host, "a bad chunk");
		if (n == 0)
			break;
		if (copy(n, 0))
			die(url.u_host, cut);
		if (get_line(&toolong) != 0)
			die(url.u_host, "a bad chunk");
	}
	/* trailing headers, to an empty line */
	do {
		if ((length = get_line(&toolong)) < 0)
			die(url.u_host, cut);
	} while (length != 0);
}

/* The value of the header line[] holds, if it is the one named. */
static char *
header(name)
	char *name;
{
	register char *p;
	int n;

	n = strlen(name);
	if (strncasecmp(line, name, n) != 0 || line[n] != ':')
		return (0);
	for (p = line + n + 1; *p == ' ' || *p == '\t'; p++)
		;
	return (p);
}

/*
 * Read the answer.  1 for a redirection, with where to in location[];
 * 0 when the body has been copied out.
 */
static
response()
{
	register char *p;
	char *status_text;
	int status, chunked, have_length, toolong, n;
	word32 length, left;
	static char bad[] = "what the server sent is not an HTTP answer";
	static char errline[80];

	do {
		if (get_line(&toolong) < 0)
			die(url.u_host, "no answer");
		if (strncmp(line, "HTTP/1.", 7) != 0 ||
		    (p = index(line, ' ')) == 0)
			die(url.u_host, bad);
		status = atoi(p + 1);
		strncpy(errline, line, sizeof(errline) - 1);
		if (vflag)
			fprintf(stderr, "< %s\n", line);
		chunked = have_length = 0;
		location[0] = '\0';
		for (;;) {
			n = get_line(&toolong);
			if (n < 0)
				die(url.u_host, "the answer was cut off");
			if (n == 0)
				break;
			if (vflag)
				fprintf(stderr, "< %s\n", line);
			if (p = header("Content-Length")) {
				if (number(p, 10, &length) < 0)
					die(url.u_host, "the file is too big");
				have_length = 1;
			} else if (p = header("Transfer-Encoding")) {
				if (strncasecmp(p, "chunked", 7) != 0)
					die(url.u_host,
					    "an encoding fetch does not know");
				chunked = 1;
			} else if (p = header("Location")) {
				if (toolong || strlen(p) >= sizeof(location))
					die(url.u_host,
					    "the redirection is too long");
				strcpy(location, p);
			}
		}
	} while (status >= 100 && status < 200);

	if ((status == 301 || status == 302 || status == 303 ||
	    status == 307 || status == 308) && location[0])
		return (1);
	if (status < 200 || status >= 300) {
		status_text = index(errline, ' ');
		die(text, status_text ? status_text + 1 : bad);
	}

	open_output();
	if (status == 204)
		return (0);
	if (chunked)
		chunked_body();
	else if (have_length) {
		left = copy(length, 0);
		if (left) {
			fprintf(stderr,
			    "fetch: %s: closed after %lu of %lu bytes\n",
			    url.u_host, length - left, length);
			discard();
			exit(1);
		}
	} else
		/* tls_read() insists on close_notify, so this is all */
		copy((word32)0, 1);
	return (0);
}

/* ------------------------------------------------------------- the URL */

/* Take text[] apart into url. */
static
parse()
{
	register char *s, *p;
	char *host, *end, *colon;
	word32 port;
	int n;

	for (s = text; *s; s++)
		if (*s <= ' ' || *s >= 0177)
			die("the URL has a space or a character to be escaped",
			    (char *)0);
	s = text;
	url.u_tls = 1;
	if (strncasecmp(s, "https://", 8) == 0)
		s += 8;
	else if (strncasecmp(s, "http://", 7) == 0) {
		s += 7;
		url.u_tls = 0;
	} else if ((p = index(s, ':')) && strncmp(p, "://", 3) == 0 &&
	    p - s == strcspn(s, ":/?#"))
		die(text, "only https: and http: are fetched");
	host = s;
	end = host + strcspn(host, "/?#");
	colon = 0;
	for (p = host; p < end; p++) {
		if (*p == '@')
			die(text, "a user name in a URL is not supported");
		if (*p == ':')
			colon = p;
	}
	url.u_port = url.u_tls ? 443 : 80;
	n = end - host;
	if (colon) {
		n = colon - host;
		if (colon + 1 < end) {
			if (number(colon + 1, 10, &port) < 0 || port == 0 ||
			    port > 65535L ||
			    colon + 1 + strspn(colon + 1, "0123456789") != end)
				die(text, "a bad port number");
			url.u_port = port;
		}
	}
	if (n == 0 || n >= MAXHOST)
		die(text, "a bad host name");
	strncpy(url.u_host, host, n);
	url.u_host[n] = '\0';
	n = strcspn(end, "#");
	p = url.u_path;
	if (*end != '/')
		*p++ = '/';
	if (n + (p - url.u_path) >= MAXURL)
		die(text, "the URL is too long");
	strncpy(p, end, n);
	p[n] = '\0';
}

/* Make text[] the URL that location[] means, seen from url. */
static
redirect()
{
	static char authority[MAXHOST + 8];
	register char *p;
	char *scheme;
	int dir, was_tls;
	unsigned n;

	was_tls = url.u_tls;
	scheme = url.u_tls ? "https:" : "http:";
	if (url.u_port == (url.u_tls ? 443 : 80))
		strcpy(authority, url.u_host);
	else
		sprintf(authority, "%s:%u", url.u_host, url.u_port);
	p = location;
	n = strlen(p);
	if (strncasecmp(p, "https://", 8) == 0 ||
	    strncasecmp(p, "http://", 7) == 0)
		strcpy(text, p);
	else if (p[0] == '/' && p[1] == '/') {
		if (n + 8 >= MAXURL)
			die(url.u_host, "the redirection is too long");
		sprintf(text, "%s%s", scheme, p);
	} else if (p[strcspn(p, ":/?#")] == ':')
		die(p, "a redirection fetch will not follow");
	else {
		/* a path, from the root or from this one's directory */
		dir = 0;
		if (p[0] != '/') {
			dir = strcspn(url.u_path, "?");
			while (dir && url.u_path[dir - 1] != '/')
				dir--;
		}
		if (n + dir + strlen(authority) + 10 >= MAXURL)
			die(url.u_host, "the redirection is too long");
		sprintf(text, "%s//%s", scheme, authority);
		strncat(text, url.u_path, dir);
		strcat(text, p);
	}
	if (vflag)
		fprintf(stderr, "* redirected to %s\n", text);
	parse();
	if (was_tls && !url.u_tls)
		die(text, "a redirection from https: to http: is refused");
}

/* The file -O names: the end of the path. */
static char *
file_name()
{
	static char name[MAXURL];
	register char *p;

	strcpy(name, url.u_path);
	name[strcspn(name, "?")] = '\0';
	p = strrchr(name, '/') + 1;
	if (*p == '\0' || strcmp(p, ".") == 0 || strcmp(p, "..") == 0)
		return ("index.html");
	return (p);
}

static
send_request()
{
	register char *p;

	sprintf(request, "GET %s HTTP/1.1\r\nHost: %s", url.u_path, url.u_host);
	p = request + strlen(request);
	if (url.u_port != (url.u_tls ? 443 : 80)) {
		sprintf(p, ":%u", url.u_port);
		p += strlen(p);
	}
	strcpy(p, "\r\nUser-Agent: fetch/1.0 (2.11BSD)\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
	if (vflag)
		fprintf(stderr, "> GET %s\n", url.u_path);
	if (usetls) {
		if (tls_write((u8 *)request, strlen(request)) < 0)
			die(url.u_host, tls_error);
	} else if (io_write(net, (u8 *)request, strlen(request)) < 0)
		die(url.u_host, io_error);
}

static
usage()
{
	fprintf(stderr,
	    "usage: fetch [-kqv] [-t seconds] [-o file | -O] url\n");
	exit(2);
}

main(argc, argv)
	int argc;
	char **argv;
{
	extern char *optarg;
	extern int optind;
	struct timeval then;
	struct timezone zone;
	int c, Oflag, redirects;
	long ms;

	Oflag = 0;
	while ((c = getopt(argc, argv, "ko:Oqt:v")) != EOF)
		switch (c) {
		case 'k':
			kflag = 1;
			break;
		case 'o':
			outname = optarg;
			break;
		case 'O':
			Oflag = 1;
			break;
		case 'q':
			qflag = 1;
			break;
		case 't':
			timeout = atoi(optarg);
			if (timeout <= 0)
				usage();
			break;
		case 'v':
			vflag = 1;
			break;
		default:
			usage();
		}
	if (argc - optind != 1 || (Oflag && outname))
		usage();
	if (strlen(argv[optind]) >= MAXURL)
		die("the URL is too long", (char *)0);
	strcpy(text, argv[optind]);
	parse();
	if (Oflag)
		outname = file_name();
	else if (outname && strcmp(outname, "-") == 0)
		outname = 0;

	signal(SIGPIPE, SIG_IGN);
	if (signal(SIGINT, SIG_IGN) != SIG_IGN)
		signal(SIGINT, interrupted);
	gettimeofday(&then, &zone);

	for (redirects = 0; ; redirects++) {
		usetls = url.u_tls;
		open_connection();
		if (usetls)
			secure();
		send_request();
		rn = 0;
		if (response() == 0)
			break;
		if (redirects == MAXREDIRECT)
			die(text, "too many redirections");
		close(net);
		redirect();
	}
	if (usetls)
		tls_close();
	close(net);
	if (outname && close(outfd) < 0)
		die(outname, strerror(errno));
	if (vflag) {
		ms = milliseconds(&then);
		fprintf(stderr, "* %lu bytes in %ld ms\n", written, ms);
	}
	exit(0);
}
