/*
 * httpd - a small HTTP server for static files, new to the 286 port.
 *
 * A read of a disk file puts the process to sleep until the disk answers,
 * and select() says a disk file is always ready.  So the server is two
 * kinds of process:
 *
 *	the server	one process that waits in select() on the listening
 *			socket, the clients' sockets and the helpers' pipes.
 *			After it starts it opens no file.
 *	the helpers	processes that do the stat(), open() and read(),
 *			and may sleep for as long as that takes.
 *
 * The server asks an idle helper for one piece of a file (a job: a path and
 * an offset) down a pipe, and the helper answers up another with at most
 * CHUNK bytes of it.  A helper then waits for its next job, so it is never
 * held up by a slow client: the server sends the piece at the client's pace
 * and asks for the next, of whichever helper is idle, when it is gone.  A
 * job and an answer are each smaller than a pipe (MAXPIPSIZ, 4096), and a
 * helper has one job at a time, so no write into a pipe waits.
 *
 * Both run as an unprivileged user with the document root as their root
 * directory.
 *
 * usage: httpd [-d] [-f config]
 *
 *	-d	stay in the foreground, and log to the terminal too
 *	-f	another configuration file than /etc/httpd.conf
 */
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <syslog.h>
#include <pwd.h>
#include <stdio.h>

#define	CONFIG		"/etc/httpd.conf"
#define	PIDFILE		"/var/run/httpd.pid"

#define	MAXHELPERS	4
#define	MAXCLIENTS	14	/* with the helpers' pipes, within NOFILE */
#define	CHUNK		2048	/* of a file, in one answer */
#define	BUFSZ		(CHUNK + 384)	/* and the response's header */
#define	PATHLEN		200
#define	NAMELEN		64
#define	MAXDEATHS	20	/* helpers lost before giving up */

/* what the server asks of a helper */
struct job {
	long	j_off;			/* where in the file */
	int	j_len;			/* how much, 0 for HEAD */
	char	j_path[PATHLEN];	/* from the document root */
};

/* and the answer, followed by r_len bytes of the file */
struct reply {
	int	r_status;		/* an HTTP status */
	int	r_len;
	long	r_size;			/* the whole file's */
};

struct helper {
	int	h_pid;
	int	h_to;			/* jobs go down this */
	int	h_from;			/* answers come up this */
	struct	client *h_client;	/* whose job it has, or 0 */
	int	h_have;			/* bytes of the answer so far */
	char	h_ans[sizeof (struct reply) + CHUNK];
} helper[MAXHELPERS];

/* a client's states */
#define	FREE	0
#define	READING	1		/* its request is arriving */
#define	WANTING	2		/* waiting for a helper to be idle */
#define	ASKED	3		/* a helper has its job */
#define	SENDING	4		/* c_buf is going out */

struct client {
	int	c_state;
	int	c_fd;
	int	c_head;			/* HEAD: no body */
	int	c_started;		/* the header is made */
	int	c_status;
	int	c_have;			/* bytes in c_buf */
	int	c_done;			/* of them, sent */
	long	c_off;			/* the file, read so far */
	long	c_size;
	long	c_sent;			/* to the client */
	long	c_turn;			/* when it began WANTING */
	time_t	c_time;			/* of its last progress */
	struct	in_addr c_addr;
	char	c_path[PATHLEN];	/* decoded */
	char	c_uri[PATHLEN];		/* as it came, for Location */
	char	c_buf[BUFSZ];
} client[MAXCLIENTS];

/* the configuration, with its defaults */
int	port = 80;
char	docroot[NAMELEN] = "/var/www";
char	indexname[NAMELEN] = "index.html";
char	username[NAMELEN] = "nobody";
int	nhelpers = 2;
int	maxclients = 8;
int	timeout = 60;
int	logging = 1;

int	debug;
int	listener;
int	deaths;
long	turns;

struct mime {
	char	*m_ext;
	char	*m_type;
} mimes[] = {
	{ "html", "text/html" },	{ "htm", "text/html" },
	{ "txt", "text/plain" },	{ "md", "text/plain" },
	{ "c", "text/plain" },		{ "h", "text/plain" },
	{ "css", "text/css" },		{ "js", "text/javascript" },
	{ "json", "application/json" },	{ "gif", "image/gif" },
	{ "jpg", "image/jpeg" },	{ "jpeg", "image/jpeg" },
	{ "png", "image/png" },		{ "svg", "image/svg+xml" },
	{ "ico", "image/x-icon" },	{ "pdf", "application/pdf" },
	{ "zip", "application/zip" },	{ 0, 0 }
};

extern	int errno;
extern	char *index(), *rindex();
extern	long atol(), lseek();

/* Complain before there is anyone but the terminal to hear. */
fatal(what, arg)
	char *what, *arg;
{
	int e = errno;

	fprintf(stderr, "httpd: ");
	fprintf(stderr, what, arg);
	if (e)
		fprintf(stderr, ": %s", strerror(e));
	fprintf(stderr, "\n");
	exit(1);
}

/* A number from the configuration, kept within bounds. */
number(word, low, high, file, line)
	char *word, *file;
	int low, high, line;
{
	long n;
	char *p;

	for (p = word; *p >= '0' && *p <= '9'; p++)
		;
	n = atol(word);
	if (*p || p == word || p - word > 5 || n < low || n > high) {
		fprintf(stderr, "httpd: %s:%d: %s is not from %d to %d\n",
		    file, line, word, low, high);
		exit(1);
	}
	return ((int)n);
}

/* The configuration: a name and a value a line, and # comments. */
configure(file)
	char *file;
{
	FILE *f;
	char buf[128], name[NAMELEN], value[NAMELEN], more[2];
	char *p;
	int line = 0, n;

	if ((f = fopen(file, "r")) == NULL)
		fatal("%s", file);
	while (fgets(buf, sizeof buf, f)) {
		line++;
		if (p = index(buf, '#'))
			*p = '\0';
		n = sscanf(buf, "%63s %63s %1s", name, value, more);
		if (n <= 0)
			continue;
		errno = 0;
		if (n != 2) {
			fprintf(stderr, "httpd: %s:%d: not a name and a value\n",
			    file, line);
			exit(1);
		}
		if (strcmp(name, "port") == 0)
			port = number(value, 1, 32767, file, line);
		else if (strcmp(name, "root") == 0)
			strcpy(docroot, value);
		else if (strcmp(name, "index") == 0)
			strcpy(indexname, value);
		else if (strcmp(name, "user") == 0)
			strcpy(username, value);
		else if (strcmp(name, "helpers") == 0)
			nhelpers = number(value, 1, MAXHELPERS, file, line);
		else if (strcmp(name, "maxclients") == 0)
			maxclients = number(value, 1, MAXCLIENTS, file, line);
		else if (strcmp(name, "timeout") == 0)
			timeout = number(value, 1, 3600, file, line);
		else if (strcmp(name, "log") == 0)
			logging = strcmp(value, "no") != 0;
		else {
			fprintf(stderr, "httpd: %s:%d: what is %s?\n",
			    file, line, name);
			exit(1);
		}
	}
	fclose(f);
}

/* -------------------------------------------------------- the helpers */

/* Read all n bytes; 0 at the end of the pipe. */
readall(fd, p, n)
	int fd, n;
	char *p;
{
	int r;

	while (n > 0) {
		if ((r = read(fd, p, n)) <= 0) {
			if (r < 0 && errno == EINTR)
				continue;
			return (0);
		}
		p += r;
		n -= r;
	}
	return (1);
}

/* The status that says why a file could not be had. */
why()
{
	if (errno == ENOENT || errno == ENOTDIR || errno == ENAMETOOLONG ||
	    errno == ELOOP)
		return (404);
	if (errno == EACCES || errno == EPERM)
		return (403);
	return (500);
}

/*
 * A helper: do jobs until the server is gone.  The file of the last one is
 * left open until its end is read, for the next piece of it.
 */
help(in, out)
	int in, out;
{
	struct job job;
	static struct {
		struct	reply a_r;
		char	a_data[CHUNK];
	} ans;
	struct stat st;
	char name[PATHLEN + NAMELEN], open_name[PATHLEN + NAMELEN];
	int fd = -1, n, slash;

	while (readall(in, (char *)&job, sizeof job)) {
		ans.a_r.r_status = 200;
		ans.a_r.r_len = 0;
		ans.a_r.r_size = 0;
		strcpy(name, job.j_path);
		slash = name[strlen(name) - 1] == '/';
		if (slash)
			strcat(name, indexname);
		if (fd >= 0 && (job.j_off == 0 || strcmp(name, open_name))) {
			close(fd);
			fd = -1;
		}
		if (fd < 0) {
			/* stat first: opening a pipe or a device may hang */
			if (stat(name, &st) < 0)
				ans.a_r.r_status = why();
			else if ((st.st_mode & S_IFMT) == S_IFDIR && !slash)
				ans.a_r.r_status = 301;
			else if ((st.st_mode & S_IFMT) != S_IFREG)
				ans.a_r.r_status = 403;
			else if ((fd = open(name, O_RDONLY, 0)) < 0)
				ans.a_r.r_status = why();
			else
				strcpy(open_name, name);
		}
		if (fd >= 0) {
			n = 0;
			if (fstat(fd, &st) < 0)
				ans.a_r.r_status = 500;
			else if (job.j_len > 0 &&
			    (lseek(fd, job.j_off, 0) < 0L ||
			    (n = read(fd, ans.a_data, job.j_len)) < 0))
				ans.a_r.r_status = 500;
			else {
				ans.a_r.r_len = n;
				ans.a_r.r_size = st.st_size;
			}
			if (ans.a_r.r_status != 200 || job.j_len == 0 ||
			    job.j_off + n >= st.st_size) {
				close(fd);
				fd = -1;
			}
		}
		n = sizeof ans.a_r + ans.a_r.r_len;
		if (write(out, (char *)&ans, n) != n)
			break;
	}
	_exit(0);
}

/* Start helper h. */
spawn(h)
	struct helper *h;
{
	int to[2], from[2], pid, fd;

	if (pipe(to) < 0)
		return (-1);
	if (pipe(from) < 0) {
		close(to[0]);
		close(to[1]);
		return (-1);
	}
	if ((pid = fork()) == 0) {
		/*
		 * Nothing of the server's: another helper's pipe held open
		 * here would hide its end from it.
		 */
		closelog();
		for (fd = 3; fd < NOFILE; fd++)
			if (fd != to[0] && fd != from[1])
				close(fd);
		help(to[0], from[1]);
	}
	close(to[0]);
	close(from[1]);
	if (pid < 0) {
		close(to[1]);
		close(from[0]);
		return (-1);
	}
	h->h_pid = pid;
	h->h_to = to[1];
	h->h_from = from[0];
	h->h_client = 0;
	h->h_have = 0;
	return (0);
}

/* -------------------------------------------------------- the clients */

char *
reason(status)
	int status;
{
	switch (status) {
	case 200:	return ("OK");
	case 301:	return ("Moved Permanently");
	case 400:	return ("Bad Request");
	case 403:	return ("Forbidden");
	case 404:	return ("Not Found");
	case 414:	return ("URI Too Long");
	case 501:	return ("Not Implemented");
	}
	return ("Internal Server Error");
}

char *
mimetype(path)
	char *path;
{
	register struct mime *m;
	char *name, *dot;

	if (path[strlen(path) - 1] == '/')
		path = indexname;
	name = (name = rindex(path, '/')) ? name + 1 : path;
	if (dot = rindex(name, '.'))
		for (m = mimes; m->m_ext; m++)
			if (strcasecmp(dot + 1, m->m_ext) == 0)
				return (m->m_type);
	return ("application/octet-stream");
}

drop(c)
	register struct client *c;
{
	if (logging && c->c_status)
		syslog(LOG_INFO, "%s %s %s %d %ld", inet_ntoa(c->c_addr),
		    c->c_head ? "HEAD" : "GET",
		    c->c_uri[0] ? c->c_uri : "-", c->c_status, c->c_sent);
	close(c->c_fd);
	c->c_state = FREE;
}

/* Begin c_buf with a response's header. */
header(c, status, type, length)
	register struct client *c;
	int status;
	char *type;
	long length;
{
	c->c_status = status;
	c->c_started = 1;
	c->c_done = 0;
	sprintf(c->c_buf, "HTTP/1.0 %d %s\r\nServer: httpd (2.11BSD)\r\nContent-Type: %s\r\nContent-Length: %ld\r\nConnection: close\r\n",
	    status, reason(status), type, length);
	if (status == 301) {
		strcat(c->c_buf, "Location: ");
		strcat(c->c_buf, c->c_uri);
		strcat(c->c_buf, "/\r\n");
	}
	strcat(c->c_buf, "\r\n");
	c->c_have = strlen(c->c_buf);
}

/* Answer with a status and a line saying it, and no file. */
refuse(c, status)
	register struct client *c;
	int status;
{
	char body[80];

	sprintf(body, "<h1>%d %s</h1>\n", status, reason(status));
	header(c, status, "text/html", (long)strlen(body));
	if (!c->c_head) {
		strcat(c->c_buf, body);
		c->c_have = strlen(c->c_buf);
	}
	c->c_off = c->c_size = 0;
	c->c_state = SENDING;
}

hexit(ch)
	int ch;
{
	if (ch >= '0' && ch <= '9')
		return (ch - '0');
	if (ch >= 'a' && ch <= 'f')
		return (ch - 'a' + 10);
	if (ch >= 'A' && ch <= 'F')
		return (ch - 'A' + 10);
	return (-1);
}

/*
 * The path of a URI: its %xx undone, to the query if there is one.  0 if it
 * is not a path from the root, or has a control character or a "..".
 */
decode(from, to)
	register char *from;
	char *to;
{
	register char *p = to;
	int ch, a, b;

	if (*from != '/')
		return (0);
	while (*from && *from != '?') {
		ch = *from++ & 0377;
		if (ch == '%') {
			if ((a = hexit(from[0])) < 0 ||
			    (b = hexit(from[1])) < 0)
				return (0);
			ch = a * 16 + b;
			from += 2;
		}
		if (ch < ' ' || ch == 0177)
			return (0);
		*p++ = ch;
	}
	*p = '\0';
	for (p = to; p = index(p, '/'); ) {
		p++;
		if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0))
			return (0);
	}
	return (1);
}

/* The request is in c_buf, whole: act on its first line. */
request(c)
	register struct client *c;
{
	char *method, *uri, *version, *p;

	if (p = index(c->c_buf, '\n'))
		*p = '\0';
	if (p = index(c->c_buf, '\r'))
		*p = '\0';
	method = c->c_buf;
	if ((uri = index(method, ' ')) == 0) {
		refuse(c, 400);
		return;
	}
	*uri++ = '\0';
	if ((version = index(uri, ' ')) == 0 ||
	    strncmp(version + 1, "HTTP/", 5) != 0) {
		refuse(c, 400);
		return;
	}
	*version = '\0';
	c->c_head = strcmp(method, "HEAD") == 0;
	if (!c->c_head && strcmp(method, "GET") != 0) {
		refuse(c, 501);
		return;
	}
	/* "//name" in a Location would be another host's */
	while (uri[0] == '/' && uri[1] == '/')
		uri++;
	/* a query is dropped; room is left for the index and Location's "/" */
	if (p = index(uri, '?'))
		*p = '\0';
	if (strlen(uri) >= PATHLEN - 1) {
		refuse(c, 414);
		return;
	}
	strcpy(c->c_uri, uri);
	if (!decode(uri, c->c_path)) {
		refuse(c, 400);
		return;
	}
	c->c_off = c->c_size = 0;
	c->c_state = WANTING;
	c->c_turn = ++turns;
}

/* More of a request has arrived. */
input(c, now)
	register struct client *c;
	time_t now;
{
	register char *p;
	int n;

	n = read(c->c_fd, c->c_buf + c->c_have, BUFSZ - 1 - c->c_have);
	if (n < 0 && (errno == EWOULDBLOCK || errno == EINTR))
		return;
	if (n <= 0) {
		drop(c);
		return;
	}
	c->c_have += n;
	c->c_buf[c->c_have] = '\0';
	/* the header ends with an empty line */
	for (p = c->c_buf; p = index(p, '\n'); p++)
		if (p[1] == '\n' || p[1] == '\r' && p[2] == '\n') {
			c->c_time = now;
			request(c);
			return;
		}
	if (c->c_have >= BUFSZ - 1)
		refuse(c, 400);
}

/* Send what there is; ask for more of the file when it is gone. */
output(c, now)
	register struct client *c;
	time_t now;
{
	int n;

	n = write(c->c_fd, c->c_buf + c->c_done, c->c_have - c->c_done);
	if (n < 0) {
		if (errno != EWOULDBLOCK && errno != EINTR)
			drop(c);
		return;
	}
	c->c_done += n;
	c->c_sent += n;
	if (n > 0)
		c->c_time = now;
	if (c->c_done < c->c_have)
		return;
	if (!c->c_head && c->c_off < c->c_size) {
		c->c_state = WANTING;
		c->c_turn = ++turns;
	} else
		drop(c);
}

/* Give the idle helpers the jobs of those that have waited longest. */
dispatch()
{
	register struct helper *h;
	register struct client *c, *first;
	struct job job;

	for (h = helper; h < &helper[nhelpers]; h++) {
		if (h->h_pid == 0 || h->h_client)
			continue;
		first = 0;
		for (c = client; c < &client[maxclients]; c++)
			if (c->c_state == WANTING &&
			    (first == 0 || c->c_turn < first->c_turn))
				first = c;
		if (first == 0)
			return;
		bzero((char *)&job, sizeof job);
		job.j_off = first->c_off;
		job.j_len = first->c_head ? 0 : CHUNK;
		strcpy(job.j_path, first->c_path);
		h->h_client = first;
		h->h_have = 0;
		first->c_state = ASKED;
		/* a dead helper's pipe fails here, and its end is read below */
		write(h->h_to, (char *)&job, sizeof job);
	}
}

/* A helper's answer, whole: put it in its client's buffer. */
deliver(c, r, data, now)
	register struct client *c;
	register struct reply *r;
	char *data;
	time_t now;
{
	c->c_time = now;
	if (!c->c_started) {
		if (r->r_status != 200) {
			refuse(c, r->r_status);
			return;
		}
		c->c_size = r->r_size;
		header(c, 200, mimetype(c->c_path), c->c_size);
	} else {
		/* a file that changed under us cannot be finished */
		if (r->r_status != 200 || r->r_size != c->c_size) {
			drop(c);
			return;
		}
		c->c_have = c->c_done = 0;
	}
	if (!c->c_head) {
		if (r->r_len == 0 && c->c_off < c->c_size) {
			drop(c);
			return;
		}
		bcopy(data, c->c_buf + c->c_have, r->r_len);
		c->c_have += r->r_len;
		c->c_off += r->r_len;
	}
	c->c_state = SENDING;
}

/* A helper is gone: fail its job and start another. */
lost(h, now)
	register struct helper *h;
	time_t now;
{
	register struct client *c = h->h_client;

	syslog(LOG_ERR, "helper %d ended", h->h_pid);
	close(h->h_to);
	close(h->h_from);
	h->h_pid = 0;
	h->h_client = 0;
	wait((union wait *)0);
	if (c) {
		if (c->c_started)
			drop(c);
		else {
			refuse(c, 500);
			c->c_time = now;
		}
	}
	if (++deaths > MAXDEATHS || spawn(h) < 0) {
		syslog(LOG_ERR, "cannot keep helpers running: %m");
		exit(1);
	}
}

/* Some of an answer has arrived. */
answer(h, now)
	register struct helper *h;
	time_t now;
{
	struct reply *r = (struct reply *)h->h_ans;
	int n, want;

	want = sizeof (struct reply);
	if (h->h_have >= want)
		want += r->r_len;
	n = read(h->h_from, h->h_ans + h->h_have, want - h->h_have);
	if (n <= 0) {
		if (n == 0 || errno != EINTR)
			lost(h, now);
		return;
	}
	h->h_have += n;
	if (h->h_have < sizeof (struct reply) ||
	    h->h_have < sizeof (struct reply) + r->r_len)
		return;
	if (h->h_client)
		deliver(h->h_client, r, h->h_ans + sizeof (struct reply), now);
	h->h_client = 0;
	h->h_have = 0;
}

/* A new connection. */
welcome(now)
	time_t now;
{
	register struct client *c;
	struct sockaddr_in from;
	int fd, len = sizeof from;

	for (c = client; c < &client[maxclients]; c++)
		if (c->c_state == FREE)
			break;
	if (c == &client[maxclients])
		return;
	if ((fd = accept(listener, (struct sockaddr *)&from, &len)) < 0)
		return;
	fcntl(fd, F_SETFL, O_NONBLOCK);
	c->c_state = READING;
	c->c_fd = fd;
	c->c_head = c->c_started = c->c_status = 0;
	c->c_have = c->c_done = 0;
	c->c_off = c->c_size = c->c_sent = 0;
	c->c_uri[0] = '\0';
	c->c_addr = from.sin_addr;
	c->c_time = now;
}

serve()
{
	register struct client *c;
	register struct helper *h;
	fd_set readable, writable;
	struct timeval tv;
	time_t now;
	int top, busy, n;

	for (;;) {
		dispatch();
		FD_ZERO(&readable);
		FD_ZERO(&writable);
		top = busy = 0;
		for (c = client; c < &client[maxclients]; c++) {
			if (c->c_state != FREE)
				busy++;
			if (c->c_state == READING)
				FD_SET(c->c_fd, &readable);
			else if (c->c_state == SENDING)
				FD_SET(c->c_fd, &writable);
			else
				continue;
			if (c->c_fd > top)
				top = c->c_fd;
		}
		/* with no room, leave new connections waiting */
		if (busy < maxclients) {
			FD_SET(listener, &readable);
			if (listener > top)
				top = listener;
		}
		/* an idle helper's pipe is watched too, for its end */
		for (h = helper; h < &helper[nhelpers]; h++) {
			FD_SET(h->h_from, &readable);
			if (h->h_from > top)
				top = h->h_from;
		}
		tv.tv_sec = 5;
		tv.tv_usec = 0;
		n = select(top + 1, &readable, &writable, (fd_set *)0,
		    busy ? &tv : (struct timeval *)0);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			syslog(LOG_ERR, "select: %m");
			exit(1);
		}
		time(&now);
		/*
		 * The clients first: a descriptor closed here may be given
		 * out again by accept() below, with its bit still set.
		 */
		for (c = client; c < &client[maxclients]; c++) {
			if (c->c_state == READING &&
			    FD_ISSET(c->c_fd, &readable))
				input(c, now);
			else if (c->c_state == SENDING &&
			    FD_ISSET(c->c_fd, &writable))
				output(c, now);
		}
		for (h = helper; h < &helper[nhelpers]; h++)
			if (FD_ISSET(h->h_from, &readable))
				answer(h, now);
		for (c = client; c < &client[maxclients]; c++)
			if ((c->c_state == READING || c->c_state == SENDING) &&
			    now - c->c_time > timeout)
				drop(c);
		if (busy < maxclients && FD_ISSET(listener, &readable))
			welcome(now);
	}
}

main(argc, argv)
	int argc;
	char **argv;
{
	char *config = CONFIG;
	struct sockaddr_in sin;
	struct passwd *pw;
	struct stat st;
	FILE *f;
	int ch, i, on = 1;
	extern char *optarg;

	while ((ch = getopt(argc, argv, "df:")) != EOF)
		switch (ch) {
		case 'd':
			debug = 1;
			break;
		case 'f':
			config = optarg;
			break;
		default:
			fprintf(stderr, "usage: httpd [-d] [-f config]\n");
			exit(1);
		}
	configure(config);

	/* what can fail, while there is a terminal to say so on */
	errno = 0;
	if (getuid() != 0)
		fatal("%s", "must be run by root");
	if ((pw = getpwnam(username)) == NULL)
		fatal("no user %s", username);
	if (stat(docroot, &st) < 0)
		fatal("%s", docroot);
	if ((st.st_mode & S_IFMT) != S_IFDIR) {
		errno = ENOTDIR;
		fatal("%s", docroot);
	}
	if ((listener = socket(AF_INET, SOCK_STREAM, 0)) < 0)
		fatal("%s", "socket");
	setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char *)&on, sizeof on);
	bzero((char *)&sin, sizeof sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = INADDR_ANY;
	sin.sin_port = htons(port);
	if (bind(listener, (struct sockaddr *)&sin, sizeof sin) < 0)
		fatal("%s", "bind");
	if (listen(listener, 5) < 0)
		fatal("%s", "listen");
	fcntl(listener, F_SETFL, O_NONBLOCK);

	if (!debug && daemon(0, 0) < 0)
		fatal("%s", "daemon");
	signal(SIGPIPE, SIG_IGN);
	if (!debug)
		signal(SIGHUP, SIG_IGN);
	if (f = fopen(PIDFILE, "w")) {
		fprintf(f, "%d\n", getpid());
		fclose(f);
	}
	/*
	 * Connect to syslogd and read the time zone now: neither can be
	 * found from inside the document root.
	 */
	openlog("httpd", LOG_PID | LOG_NDELAY | (debug ? LOG_PERROR : 0),
	    LOG_DAEMON);
	syslog(LOG_INFO, "serving %s on port %d with %d helpers", docroot,
	    port, nhelpers);
	if (initgroups(username, pw->pw_gid) < 0 || chroot(docroot) < 0 ||
	    chdir("/") < 0 || setgid(pw->pw_gid) < 0 ||
	    setuid(pw->pw_uid) < 0) {
		syslog(LOG_ERR, "cannot become %s in %s: %m", username,
		    docroot);
		exit(1);
	}
	for (i = 0; i < nhelpers; i++)
		if (spawn(&helper[i]) < 0) {
			syslog(LOG_ERR, "cannot start a helper: %m");
			exit(1);
		}
	serve();
}
