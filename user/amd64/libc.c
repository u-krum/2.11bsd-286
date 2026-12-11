/*
 * libc.c - the amd64 userland library subset: syscall wrappers
 * (errno convention: -1 return, errno set), string routines, a
 * small stdio, and brk/sbrk over the kernel's sbrk syscall (69,
 * whose argument is the absolute new break address; kern_mman.c).
 * malloc is lib/libc/gen/malloc.c, linked upstream; signal() is
 * lib/libc/gen/signal.c + sigsetops.c, linked upstream.
 * Everything here exists because sh (bin/sh) and init need it;
 * additions follow the same rule.
 */

#include <sys/types.h>
#undef FILE
#include <stdio.h>
#undef getc
#undef getchar
#undef putc
#undef putchar
#undef feof
#undef ferror
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <stddef.h>
#include <stdlib.h>

extern long __syscall6(long nr, long a1, long a2, long a3,
    long a4, long a5, long a6);
extern char **environ;

int errno;

static long
sysret(long r)
{
	if (r < 0 && r >= -4095) {
		errno = (int)-r;
		return (-1);
	}
	return (r);
}

#define SYS(nr, a1, a2, a3, a4, a5, a6) \
	sysret(__syscall6(nr, (long)(a1), (long)(a2), (long)(a3), \
	    (long)(a4), (long)(a5), (long)(a6)))

int open(const char *path, int flags, ...)
{
	int mode = 0;
	__builtin_va_list ap;
	__builtin_va_start(ap, flags);
	if (flags & O_CREAT)
		mode = __builtin_va_arg(ap, int);
	__builtin_va_end(ap);
	return ((int)SYS(5, path, flags, mode, 0, 0, 0));
}

int creat(const char *path, int mode)
{
	return ((int)SYS(5, path, O_CREAT|O_TRUNC|O_WRONLY, mode, 0, 0, 0));
}

int close(int fd) { return ((int)SYS(6, fd, 0, 0, 0, 0, 0)); }
long read(int fd, void *buf, unsigned long n) { return SYS(3, fd, buf, n, 0, 0, 0); }
long write(int fd, const void *buf, unsigned long n) { return SYS(4, fd, buf, n, 0, 0, 0); }
long readv(int fd, const void *iov, int iovcnt) { return SYS(120, fd, iov, iovcnt, 0, 0, 0); }
long writev(int fd, const void *iov, int iovcnt) { return SYS(121, fd, iov, iovcnt, 0, 0, 0); }
long lseek(int fd, long off, int whence) { return SYS(19, fd, off, whence, 0, 0, 0); }
int dup(int fd) { return ((int)SYS(41, fd, 0, 0, 0, 0, 0)); }
int dup2(int oldfd, int newfd) { return ((int)SYS(90, oldfd, newfd, 0, 0, 0, 0)); }
int ioctl(int fd, unsigned long cmd, void *arg)
{
	return ((int)SYS(54, fd, cmd, arg, 0, 0, 0));
}

int fcntl(int fd, int cmd, void *arg)
{
	return ((int)SYS(92, fd, cmd, arg, 0, 0, 0));
}

int execve(const char *path, char **argv, char **envp)
{
	return ((int)SYS(59, path, argv, envp, 0, 0, 0));
}

int execl(const char *path, const char *arg0, ...)
{
	char *argv[64];
	int i = 0;
	__builtin_va_list ap;
	__builtin_va_start(ap, arg0);
	argv[i++] = (char *)arg0;
	for (;;) {
		char *a = __builtin_va_arg(ap, char *);
		if (a == NULL || i >= 63)
			break;
		argv[i++] = a;
	}
	argv[i] = NULL;
	__builtin_va_end(ap);
	return ((int)SYS(59, path, argv, environ, 0, 0, 0));
}

int execv(const char *path, char **argv)
{
	return ((int)SYS(59, path, argv, environ, 0, 0, 0));
}

void _exit(int code)
{
	__syscall6(1, code, 0, 0, 0, 0, 0);
	for (;;)
		;
}

static int fflush_(FILE *);

void exit(int code)
{
	fflush_(stdout);
	fflush_(stderr);
	_exit(code);
}

long wait4(int pid, int *status, int options, void *rusage)
{
	return SYS(7, pid, status, options, rusage, 0, 0);
}

int waitpid(int pid, int *status, int options)
{
	return ((int)SYS(7, pid, status, options, 0, 0, 0));
}

int wait(int *status)
{
	return ((int)SYS(7, -1, status, 0, 0, 0, 0));
}

int wait3(int *status, int options, void *rusage)
{
	return ((int)SYS(7, -1, status, options, rusage, 0, 0));
}

int getpid(void) { return ((int)SYS(20, 0, 0, 0, 0, 0, 0)); }
int getuid(void) { return ((int)SYS(24, 0, 0, 0, 0, 0, 0)); }
int geteuid(void) { return ((int)SYS(25, 0, 0, 0, 0, 0, 0)); }
int getgid(void) { return ((int)SYS(47, 0, 0, 0, 0, 0, 0)); }
int getegid(void) { return ((int)SYS(48, 0, 0, 0, 0, 0, 0)); }
int setuid(int uid) { return ((int)SYS(45, uid, 0, 0, 0, 0, 0)); }
int setgid(int gid) { return ((int)SYS(49, gid, 0, 0, 0, 0, 0)); }
int getppid(void) { return ((int)SYS(27, 0, 0, 0, 0, 0, 0)); }
int kill(int pid, int sig) { return ((int)SYS(37, pid, sig, 0, 0, 0, 0)); }
int umask(int mask) { return ((int)SYS(60, mask, 0, 0, 0, 0, 0)); }
int chdir(const char *path) { return ((int)SYS(12, path, 0, 0, 0, 0, 0)); }
int fchdir(int fd) { return ((int)SYS(13, fd, 0, 0, 0, 0, 0)); }
int unlink(const char *path) { return ((int)SYS(10, path, 0, 0, 0, 0, 0)); }
int link(const char *oldp, const char *newp) { return ((int)SYS(9, oldp, newp, 0, 0, 0, 0)); }
int access(const char *path, int mode) { return ((int)SYS(33, path, mode, 0, 0, 0, 0)); }
int stat(const char *path, struct stat *sb) { return ((int)SYS(38, path, sb, 0, 0, 0, 0)); }
int fstat(int fd, struct stat *sb) { return ((int)SYS(62, fd, sb, 0, 0, 0, 0)); }
int lstat(const char *path, struct stat *sb) { return ((int)SYS(40, path, sb, 0, 0, 0, 0)); }
int mknod(const char *path, int mode, int dev)
{
	return ((int)SYS(14, path, mode, dev, 0, 0, 0));
}
long readlink(const char *path, char *buf, unsigned long n)
{
	return SYS(58, path, buf, n, 0, 0, 0);
}
int chroot(const char *path) { return ((int)SYS(61, path, 0, 0, 0, 0, 0)); }
int mkdir(const char *path, int mode) { return ((int)SYS(136, path, mode, 0, 0, 0, 0)); }
int rmdir(const char *path) { return ((int)SYS(137, path, 0, 0, 0, 0, 0)); }
int chmod(const char *path, int mode) { return ((int)SYS(15, path, mode, 0, 0, 0, 0)); }
int fchmod(int fd, int mode) { return ((int)SYS(124, fd, mode, 0, 0, 0, 0)); }
int chown(const char *path, int uid, int gid) { return ((int)SYS(16, path, uid, gid, 0, 0, 0)); }
int utimes(const char *path, const void *tvp) { return ((int)SYS(138, path, tvp, 0, 0, 0, 0)); }
int truncate(const char *path, long len) { return ((int)SYS(129, path, len, 0, 0, 0, 0)); }
void sync(void) { (void)SYS(36, 0, 0, 0, 0, 0, 0); }
int symlink(const char *a, const char *b) { return ((int)SYS(57, a, b, 0, 0, 0, 0)); }
/* rename: bin/sh's io.c provides its own (file-move helper). */

/* gtty(fd, sgttyb) and stty: the old sgtty ioctls. */
int gtty(int fd, void *arg) { return (ioctl(fd, TIOCGETP, arg)); }
int stty(int fd, void *arg) { return (ioctl(fd, TIOCSETP, arg)); }

/* pause(): no pause syscall in 2.11BSD; select with no descriptors
 * and no timeout sleeps until a signal interrupts it. */
int pause(void)
{
	long r = __syscall6(93, 0, 0, 0, 0, 0, 0);
	if (r < 0 && r >= -4095)
		errno = (int)-r;
	return (-1);
}

/* times(): no times syscall; sh's `time' accounting reads zeros. */
long times(void *buf)
{
	if (buf) {
		long *p = (long *)buf;
		p[0] = p[1] = p[2] = p[3] = 0;
	}
	return (0);
}

extern void sigtramp(void);

int sigaction(int signo, const struct sigaction *ns,
    struct sigaction *os)
{
	/* kern_sig2.c's args: sigtramp first (the ia16 stack-arg slot),
	 * then signum/ns/os. Passing trampoline fourth made every
	 * sigaction fail EINVAL (signum read the ns pointer). */
	return ((int)SYS(31, sigtramp, signo, ns, os, 0, 0));
}

int sigreturn(void *scp)
{
	return ((int)SYS(103, scp, 0, 0, 0, 0, 0));
}

/* alarm via setitimer(ITIMER_REAL): getty/login/virtual-time arms. */
unsigned alarm(unsigned sec)
{
	/* struct itimerval layout (sys/time.h), before its include below */
	struct { long i_sec, i_usec, v_sec, v_usec; } it, oit;
	extern int setitimer();

	it.i_sec = it.i_usec = it.v_usec = 0;
	it.v_sec = (long)sec;
	if (setitimer(0 /* ITIMER_REAL */, &it, &oit) < 0)
		return (0);
	return ((unsigned)oit.v_sec);
}

/* system(): fork + /bin/sh -c + wait (tar's replace mode uses it
 * for sort/awk pipelines; SIGINT/SIGQUIT ignored in the parent). */
int system(const char *cmd)
{
	struct sigaction ign, oldint, oldquit;
	int pid, status;

	if (cmd == 0)
		return (0);
	ign.sa_handler = (void *)1;		/* SIG_IGN */
	ign.sa_mask = 0;
	ign.sa_flags = 0;
	(void)sigaction(SIGINT, &ign, &oldint);
	(void)sigaction(SIGQUIT, &ign, &oldquit);
	pid = fork();
	if (pid < 0) {
		(void)sigaction(SIGINT, &oldint, (struct sigaction *)0);
		(void)sigaction(SIGQUIT, &oldquit, (struct sigaction *)0);
		return (-1);
	}
	if (pid == 0) {
		struct sigaction dfl;
		dfl.sa_handler = (void *)0;	/* SIG_DFL */
		dfl.sa_mask = 0;
		dfl.sa_flags = 0;
		(void)sigaction(SIGINT, &dfl, (struct sigaction *)0);
		(void)sigaction(SIGQUIT, &dfl, (struct sigaction *)0);
		execl("/bin/sh", "sh", "-c", cmd, (char *)0);
		_exit(127);
	}
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR) {
			status = -1;
			break;
		}
	}
	(void)sigaction(SIGINT, &oldint, (struct sigaction *)0);
	(void)sigaction(SIGQUIT, &oldquit, (struct sigaction *)0);
	return (status);
}

/* abort(): SIGABRT with default disposition, then _exit. */
void abort(void)
{
	struct sigaction dfl;

	dfl.sa_handler = (void *)0;	/* SIG_DFL */
	dfl.sa_mask = 0;
	dfl.sa_flags = 0;
	(void)sigaction(SIGABRT, &dfl, (struct sigaction *)0);
	(void)kill(getpid(), SIGABRT);
	_exit(134);
}

/* --- brk/sbrk ----------------------------------------------------
 * The kernel's sbrk(69) takes the absolute new break address and
 * returns <0 on error (kern_mman.c). curbrk starts at _end (the
 * linker's end-of-bss symbol); the kernel clamps below the image. */
extern char _end;
static char *curbrk = &_end;
static char *minbrk = &_end;

int brk(void *addr)
{
	char *want = (char *)addr;
	long r;
	if (want < minbrk)
		want = minbrk;
	r = __syscall6(69, (long)want, 0, 0, 0, 0, 0);
	if (r < 0 && r >= -4095) {
		errno = (int)-r;
		return (-1);
	}
	curbrk = want;
	return (0);
}

void *sbrk(long incr)
{
	char *old = curbrk;
	if (incr == 0)
		return (old);
	if (brk(curbrk + incr) < 0)
		return ((void *)-1);
	return (old);
}

/* --- strings ----------------------------------------------------- */

unsigned long strlen(const char *s)
{
	const char *p = s;
	while (*p)
		p++;
	return ((unsigned long)(p - s));
}

char *strcpy(char *d, const char *s)
{
	char *r = d;
	while ((*d++ = *s++) != '\0')
		;
	return (r);
}

char *strcat(char *d, const char *s)
{
	char *r = d;
	while (*d)
		d++;
	while ((*d++ = *s++) != '\0')
		;
	return (r);
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return ((unsigned char)*a - (unsigned char)*b);
}

int strncmp(const char *a, const char *b, unsigned long n)
{
	while (n-- && *a && *a == *b) {
		a++;
		b++;
	}
	return (n == (unsigned long)-1 ? 0 :
	    (unsigned char)*a - (unsigned char)*b);
}

char *strchr(const char *s, int c)
{
	for (;;) {
		if (*s == (char)c)
			return ((char *)s);
		if (*s == '\0')
			return (0);
		s++;
	}
}

char *index(const char *s, int c) { return (strchr(s, c)); }

char *strrchr(const char *s, int c)
{
	const char *last = 0;
	for (;;) {
		if (*s == (char)c)
			last = s;
		if (*s == '\0')
			break;
		s++;
	}
	return ((char *)last);
}

char *rindex(const char *s, int c) { return (strrchr(s, c)); }

char *strncpy(char *d, const char *s, unsigned long n)
{
	char *r = d;
	while (n && *s) {
		*d++ = *s++;
		n--;
	}
	while (n--)
		*d++ = 0;
	return (r);
}

char *strncat(char *d, const char *s, unsigned long n)
{
	char *r = d;
	while (*d)
		d++;
	while (n-- && *s)
		*d++ = *s++;
	*d = 0;
	return (r);
}

char *strdup(const char *s)
{
	unsigned long n = strlen(s) + 1;
	char *p = (char *)malloc(n);
	if (p)
		strcpy(p, s);
	return (p);
}

void *memcpy(void *d, const void *s, unsigned long n)
{
	char *dd = d;
	const char *ss = s;
	while (n--)
		*dd++ = *ss++;
	return (d);
}

void *memset(void *d, int c, unsigned long n)
{
	char *dd = d;
	while (n--)
		*dd++ = (char)c;
	return (d);
}

void *memmove(void *d, const void *s, unsigned long n)
{
	char *dd = d;
	const char *ss = s;
	if (dd < ss) {
		while (n--)
			*dd++ = *ss++;
	} else {
		dd += n;
		ss += n;
		while (n--)
			*--dd = *--ss;
	}
	return (d);
}


int memcmp(const void *a, const void *b, unsigned long n)
{
	const unsigned char *x = a, *y = b;
	while (n--) {
		if (*x != *y)
			return (*x - *y);
		x++;
		y++;
	}
	return (0);
}

void *bcopy(const void *s, void *d, unsigned long n)
{
	return (memcpy(d, s, n));
}

void bzero(void *d, unsigned long n)
{
	memset(d, 0, n);
}

int bcmp(const void *a, const void *b, unsigned long n)
{
	return (memcmp(a, b, n));
}

void *memchr(const void *s, int c, unsigned long n)
{
	const unsigned char *p = s;
	while (n--) {
		if (*p == (unsigned char)c)
			return ((void *)p);
		p++;
	}
	return (0);
}

/* --- stdio -------------------------------------------------------
 * Upstream layout (include/stdio.h): FILE is struct _iobuf, the
 * standard streams are _iob[0..2], and getc/putc are macros over
 * _cnt/_ptr with _filbuf/_flsbuf as the slow paths -- which is
 * what bin/echo.c and friends are compiled against. Buffers are
 * malloc'd lazily by _filbuf/fopen; stderr is unbuffered. */

struct _iobuf _iob[3] = {
	{ 0, 0, 0, 0, _IOREAD, 0 },
	{ 0, 0, 0, 0, _IOWRT, 1 },
	{ 0, 0, 0, 0, _IOWRT|_IONBF, 2 },
};

int _flsbuf(int c, FILE *fp)
{
	if (fp->_flag & _IORW) {	/* upstream flsbuf.c mode switch */
		fp->_flag |= _IOWRT;
		fp->_flag &= ~(_IOEOF|_IOREAD);
	}
	if (fp->_flag & _IOERR)
		return (EOF);
	if (fp->_ptr && fp->_ptr > fp->_base) {
		long done = 0, want = fp->_ptr - fp->_base;
		while (done < want) {
			long r = write(fp->_file, fp->_base + done,
			    (unsigned long)(want - done));
			if (r <= 0) {
				fp->_flag |= _IOERR;
				return (EOF);
			}
			done += r;
		}
	}
	if (fp->_flag & _IONBF) {
		if (write(fp->_file, (char *)&c, 1) != 1) {
			fp->_flag |= _IOERR;
			return (EOF);
		}
		fp->_cnt = 0;
		return (c);
	}
	if (fp->_base == 0) {
		fp->_base = fp->_ptr = (char *)malloc(BUFSIZ);
		if (fp->_base == 0)
			return (EOF);
		fp->_bufsiz = BUFSIZ;
	}
	*fp->_ptr++ = (char)c;
	fp->_cnt = fp->_bufsiz - (int)(fp->_ptr - fp->_base);
	return (c);
}

int _filbuf(FILE *fp)
{
	long r;
	if (fp->_flag & _IORW) {	/* upstream filbuf.c mode switch */
		fp->_flag |= _IOREAD;
		fp->_flag &= ~_IOWRT;
	}
	if (fp->_base == 0) {
		fp->_base = fp->_ptr = (char *)malloc(BUFSIZ);
		if (fp->_base == 0)
			return (EOF);
		fp->_bufsiz = BUFSIZ;
	}
	r = read(fp->_file, fp->_base, (unsigned long)fp->_bufsiz);
	if (r <= 0) {
		fp->_flag |= _IOEOF;
		return (EOF);
	}
	fp->_cnt = (int)r - 1;
	fp->_ptr = fp->_base + 1;
	return ((unsigned char)fp->_base[0]);
}

static int
fflush_(FILE *f)
{
	if (f->_ptr && f->_ptr > f->_base) {
		long done = 0, want = f->_ptr - f->_base;
		while (done < want) {
			long r = write(f->_file, f->_base + done,
			    (unsigned long)(want - done));
			if (r <= 0)
				break;
			done += r;
		}
		f->_ptr = f->_base;
	}
	f->_cnt = f->_bufsiz;
	return (0);
}

FILE *fopen(const char *path, const char *mode)
{
	int flags = 0, fd;
	FILE *f;
	if (mode[0] == 'r')
		flags = (mode[1] == '+') ? 2 : 0;
	else if (mode[0] == 'w')
		flags = (mode[1] == '+') ? 2 : 1;
	else if (mode[0] == 'a')
		flags = (mode[1] == '+') ? 2 : 1;
	if (mode[0] == 'w' || mode[0] == 'a')
		flags |= 01000;		/* O_CREAT (sys/fcntl.h value) */
	if (mode[0] == 'a')
		flags |= 02000;		/* O_APPEND */
	fd = open(path, flags, 0666);
	if (fd < 0)
		return ((FILE *)0);
	f = (FILE *)malloc(sizeof(FILE));
	if (f == 0) {
		close(fd);
		return ((FILE *)0);
	}
	f->_cnt = 0;
	f->_ptr = f->_base = 0;
	f->_bufsiz = 0;
	f->_flag = (mode[0] == 'r') ? _IOREAD : _IOWRT;
	if (mode[1] == '+')
		f->_flag = _IORW;	/* upstream: '+' replaces, not adds */
	f->_file = (char)fd;
	return (f);
}

int fclose(FILE *f)
{
	fflush_(f);
	if (f != stdin && f != stdout && f != stderr) {
		close(f->_file);
		free(f->_base);
		free(f);
	}
	return (0);
}

int fputc(int c, FILE *f)
{
	if (--f->_cnt >= 0 && f->_ptr)
		return (*(unsigned char *)(f->_ptr++) = (char)c);
	return (_flsbuf(c, f));
}

int putc(int c, FILE *f) { return (fputc(c, f)); }
int putchar(int c) { return (fputc(c, stdout)); }

int fputs(const char *s, FILE *f)
{
	while (*s)
		fputc(*s++, f);
	return (0);
}

int puts(const char *s)
{
	fputs(s, stdout);
	fputc('\n', stdout);
	return (0);
}

int fgetc(FILE *f)
{
	if (--f->_cnt >= 0 && f->_ptr)
		return ((unsigned char)*f->_ptr++);
	return (_filbuf(f));
}

int getc(FILE *f) { return (fgetc(f)); }
int getchar(void) { return (fgetc(stdin)); }
int feof(FILE *f) { return (f->_flag & _IOEOF); }

/* getw/putw: word-at-a-time stdio (find's coded temp files; the
 * helpers bigram/code read the same format). 4-byte little-endian
 * here, self-consistent within our userland. */
int getw(FILE *f)
{
	unsigned long v = 0;
	int i, c;

	for (i = 0; i < 4; i++) {
		if ((c = fgetc(f)) == EOF)
			return (EOF);
		v |= (unsigned long)(unsigned char)c << (i * 8);
	}
	return ((int)v);
}

int putw(int w, FILE *f)
{
	int i;

	for (i = 0; i < 4; i++)
		if (fputc((w >> (i * 8)) & 0xff, f) == EOF)
			return (EOF);
	return (0);
}

int ungetc(int c, FILE *f)
{
	if (c == EOF)
		return (EOF);
	if (f->_base == 0) {
		long r;
		f->_base = (char *)malloc(BUFSIZ);
		if (f->_base == 0)
			return (EOF);
		f->_bufsiz = BUFSIZ;
		r = read(f->_file, f->_base + 1, BUFSIZ - 1);
		if (r < 0)
			r = 0;
		f->_cnt = (int)r;
		f->_ptr = f->_base + 1;
	}
	if (f->_ptr > f->_base) {
		*--f->_ptr = (char)c;
		f->_cnt++;
	} else {
		return (EOF);
	}
	f->_flag &= ~_IOEOF;
	return ((unsigned char)c);
}

char *fgets(char *buf, int n, FILE *f)
{
	int i = 0, c;
	while (i + 1 < n && (c = fgetc(f)) >= 0) {
		buf[i++] = (char)c;
		if (c == '\n')
			break;
	}
	if (i == 0 && c < 0)
		return ((char *)0);
	buf[i] = '\0';
	return (buf);
}

char *gets(char *buf)
{
	int i = 0, c;
	while ((c = fgetc(stdin)) >= 0 && c != '\n')
		buf[i++] = (char)c;
	if (i == 0 && c < 0)
		return ((char *)0);
	buf[i] = '\0';
	return (buf);
}

/* --- scanf family (minimal): %d %i %o %u %x %X %c %s %[...] %%.
 * Width, l/L length and * suppression are honoured. tar needs
 * %o/%lo/%s; literals and whitespace follow the usual rules. --- */
struct scan_src {
	FILE *f;
	const char *s;
};

static int scan_get(struct scan_src *src)
{
	if (src->f)
		return (fgetc(src->f));
	return (*src->s ? (unsigned char)*src->s++ : EOF);
}

static void scan_unget(struct scan_src *src, int c)
{
	if (c == EOF)
		return;
	if (src->f)
		(void)ungetc(c, src->f);
	else
		src->s--;
}

static int scan_isspace(int c)
{
	return (c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
	    c == '\v' || c == '\f');
}

static int vscan(struct scan_src *src, const char *fmt,
    __builtin_va_list ap)
{
	int assigned = 0;

	while (*fmt) {
		if (scan_isspace((unsigned char)*fmt)) {
			int c;
			while (scan_isspace((unsigned char)*fmt))
				fmt++;
			do
				c = scan_get(src);
			while (scan_isspace(c));
			scan_unget(src, c);
			continue;
		}
		if (*fmt != '%') {
			int c = scan_get(src);
			if (c == EOF)
				return (assigned ? assigned : EOF);
			if (c != (unsigned char)*fmt) {
				scan_unget(src, c);
				return (assigned);
			}
			fmt++;
			continue;
		}
		fmt++;
		{
			int suppress = 0, islong = 0, width = -1, c;
			char conv;

			if (*fmt == '*') {
				suppress = 1;
				fmt++;
			}
			if (*fmt >= '0' && *fmt <= '9') {
				width = 0;
				while (*fmt >= '0' && *fmt <= '9')
					width = width * 10 + (*fmt++ - '0');
			}
			while (*fmt == 'l' || *fmt == 'L') {
				islong = 1;
				fmt++;
			}
			conv = *fmt++;
			if (conv == '%') {
				c = scan_get(src);
				if (c == EOF)
					return (assigned ? assigned : EOF);
				if (c != '%') {
					scan_unget(src, c);
					return (assigned);
				}
				continue;
			}
			if (conv == 'c') {
				int want = width < 0 ? 1 : width, got = 0;
				char *dst = suppress ? (char *)0 :
				    __builtin_va_arg(ap, char *);
				while (got < want && (c = scan_get(src)) != EOF) {
					if (dst)
						dst[got] = (char)c;
					got++;
				}
				if (got == 0)
					return (assigned ? assigned : EOF);
				if (!suppress)
					assigned++;
				continue;
			}
			/* all remaining conversions skip whitespace */
			do
				c = scan_get(src);
			while (scan_isspace(c));
			if (c == EOF)
				return (assigned ? assigned : EOF);
			if (conv == 's' || conv == '[') {
				char *dst = suppress ? (char *)0 :
				    __builtin_va_arg(ap, char *);
				int n = 0, neg = 0;
				char setbuf[300];
				const char *setp = setbuf;
				if (conv == '[') {
					int si = 0;
					if (*fmt == '^') {
						neg = 1;
						fmt++;
					}
					if (*fmt == ']')
						setbuf[si++] = *fmt++;
					while (*fmt && *fmt != ']') {
						if (fmt[1] == '-' && fmt[2] &&
						    fmt[2] != ']') {
							int lo = (unsigned char)*fmt, hi, ch2;
							for (ch2 = lo; ch2 <= (unsigned char)fmt[2]; ch2++)
								setbuf[si++] = (char)ch2;
							(void)hi;
							fmt += 3;
						} else
							setbuf[si++] = *fmt++;
					}
					if (*fmt == ']')
						fmt++;
					setbuf[si] = 0;
				}
				for (;;) {
					int inset = 0, j;
					if (conv == '[') {
						for (j = 0; setp[j]; j++)
							if (setp[j] == c)
								inset = 1;
						if (neg ? inset : !inset)
							break;
					} else if (scan_isspace(c))
						break;
					if (width >= 0 && n >= width)
						break;
					if (dst)
						dst[n] = (char)c;
					n++;
					c = scan_get(src);
					if (c == EOF)
						break;
				}
				scan_unget(src, c);
				if (n == 0)
					return (assigned);
				if (dst)
					dst[n] = 0;
				if (!suppress)
					assigned++;
				continue;
			}
			/* numeric conversions */
			{
				unsigned long val = 0;
				int neg = 0, base = 10, ndig = 0, c2;

				if (conv == 'd' || conv == 'i') {
					if (c == '-') {
						neg = 1;
						c = scan_get(src);
					} else if (c == '+')
						c = scan_get(src);
				}
				if (conv == 'x' || conv == 'X')
					base = 16;
				else if (conv == 'o')
					base = 8;
				else if (conv == 'i' && c == '0') {
					base = 8;
					/* peek for 0x */
					c2 = scan_get(src);
					if (c2 == 'x' || c2 == 'X') {
						base = 16;
						c = scan_get(src);
					} else {
						scan_unget(src, c2);
					}
				}
				if ((conv == 'x' || conv == 'X') && c == '0') {
					/* optional 0x prefix */
					c2 = scan_get(src);
					if (c2 == 'x' || c2 == 'X')
						c = scan_get(src);
					else
						scan_unget(src, c2);
				}
				for (;;) {
					int d;
					if (c >= '0' && c <= '9')
						d = c - '0';
					else if (c >= 'a' && c <= 'f')
						d = c - 'a' + 10;
					else if (c >= 'A' && c <= 'F')
						d = c - 'A' + 10;
					else
						break;
					if (d >= base)
						break;
					if (width >= 0 && ndig >= width)
						break;
					val = val * (unsigned)base + (unsigned)d;
					ndig++;
					c = scan_get(src);
					if (c == EOF)
						break;
				}
				scan_unget(src, c);
				if (ndig == 0)
					return (assigned);
				if (!suppress) {
					if (conv == 'd' || conv == 'i') {
						long v = neg ? -(long)val : (long)val;
						if (islong)
							*__builtin_va_arg(ap, long *) = v;
						else
							*__builtin_va_arg(ap, int *) = (int)v;
					} else {
						if (islong)
							*__builtin_va_arg(ap, unsigned long *) = val;
						else
							*__builtin_va_arg(ap, unsigned int *) = (unsigned int)val;
					}
					assigned++;
				}
				continue;
			}
		}
	}
	return (assigned);
}

int fscanf(FILE *f, const char *fmt, ...)
{
	struct scan_src src;
	__builtin_va_list ap;
	int r;

	src.f = f;
	src.s = (const char *)0;
	__builtin_va_start(ap, fmt);
	r = vscan(&src, fmt, ap);
	__builtin_va_end(ap);
	return (r);
}

int scanf(const char *fmt, ...)
{
	struct scan_src src;
	__builtin_va_list ap;
	int r;

	src.f = stdin;
	src.s = (const char *)0;
	__builtin_va_start(ap, fmt);
	r = vscan(&src, fmt, ap);
	__builtin_va_end(ap);
	return (r);
}

int sscanf(const char *str, const char *fmt, ...)
{
	struct scan_src src;
	__builtin_va_list ap;
	int r;

	src.f = (FILE *)0;
	src.s = str;
	__builtin_va_start(ap, fmt);
	r = vscan(&src, fmt, ap);
	__builtin_va_end(ap);
	return (r);
}

long fread(void *ptr, unsigned long size, unsigned long nmemb, FILE *f)
{
	unsigned long want = size * nmemb, done = 0;
	char *p = ptr;
	while (done < want) {
		int c = fgetc(f);
		if (c < 0)
			break;
		*p++ = (char)c;
		done++;
	}
	return ((long)(done / (size ? size : 1)));
}

long fwrite(const void *ptr, unsigned long size, unsigned long nmemb, FILE *f)
{
	unsigned long want = size * nmemb, done = 0;
	const char *p = ptr;
	while (done < want) {
		fputc((unsigned char)*p++, f);
		done++;
	}
	fflush_(f);
	return ((long)nmemb);
}

void perror(const char *s)
{
	if (s && *s) {
		write(2, s, strlen(s));
		write(2, ": ", 2);
	}
	/* numeric fallback: no errlst table yet */
	{
		char b[16];
		int n = errno, i = 15;
		b[i] = 0;
		if (n == 0)
			b[--i] = '0';
		while (n) {
			b[--i] = '0' + n % 10;
			n /= 10;
		}
		write(2, b + i, strlen(b + i));
		write(2, "\n", 1);
	}
}

/* --- passwd/group (flat files) -----------------------------------
 * lib/libc/gen/getpwent.c wants DBM; a tiny flat-file reader over
 * /etc/passwd and /etc/group covers login/ls/who at our scale. */

#include <pwd.h>
#include <grp.h>

static FILE *pwfp;
static struct passwd pwres;
static char pwline[256];

static char *
pwfield(char **pp, int want)
{
	char *f = *pp, *p = f;
	int i = 0;
	while (*p && *p != ':')
		p++;
	if (want == i) {
		if (*p == ':') {
			*p = 0;
			*pp = p + 1;
		} else
			*pp = p;
		return (f);
	}
	if (*p == 0)
		return ((char *)0);
	*pp = p + 1;
	return (pwfield(pp, want - 1));
}

static struct passwd *
pwparse(char *line)
{
	char *p = line, *f;
	int len = 0;
	while (line[len] && line[len] != '\n')
		len++;
	line[len] = 0;
	if ((f = pwfield(&p, 0)) == 0)
		return ((struct passwd *)0);
	pwres.pw_name = f;
	pwres.pw_passwd = pwfield(&p, 0);
	f = pwfield(&p, 0);
	pwres.pw_uid = f ? atoi(f) : 0;
	f = pwfield(&p, 0);
	pwres.pw_gid = f ? atoi(f) : 0;
	f = pwfield(&p, 0);
	pwres.pw_change = f ? atol(f) : 0;
	f = pwfield(&p, 0);
	pwres.pw_class = f ? f : "";
	f = pwfield(&p, 0);
	pwres.pw_gecos = f ? f : "";
	f = pwfield(&p, 0);
	pwres.pw_dir = f ? f : "";
	f = pwfield(&p, 0);
	pwres.pw_shell = f ? f : "";
	f = pwfield(&p, 0);
	pwres.pw_expire = f ? atol(f) : 0;
	return (&pwres);
}

int setpwent(void)
{
	if (pwfp)
		fclose(pwfp);
	pwfp = fopen("/etc/passwd", "r");
	return (pwfp != 0);
}

int setpassent(int stayopen)
{
	(void)stayopen;
	return (setpwent());
}

void endpwent(void)
{
	if (pwfp) {
		fclose(pwfp);
		pwfp = 0;
	}
}

struct passwd *
getpwent(void)
{
	if (pwfp == 0)
		setpwent();
	if (pwfp == 0)
		return ((struct passwd *)0);
	if (fgets(pwline, sizeof(pwline), pwfp) == 0)
		return ((struct passwd *)0);
	return (pwparse(pwline));
}

struct passwd *
getpwnam(const char *name)
{
	setpwent();
	while (getpwent()) {
		if (strcmp(pwres.pw_name, name) == 0)
			return (&pwres);
	}
	return ((struct passwd *)0);
}

struct passwd *
getpwuid(int uid)
{
	setpwent();
	while (getpwent()) {
		if (pwres.pw_uid == uid)
			return (&pwres);
	}
	return ((struct passwd *)0);
}

static FILE *grfp;
static struct group gres;
static char grline[256];
static char *grmembers[32];

void setgrent(void)
{
	if (grfp)
		fclose(grfp);
	grfp = fopen("/etc/group", "r");
}

void endgrent(void)
{
	if (grfp) {
		fclose(grfp);
		grfp = 0;
	}
}

struct group *
getgrent(void)
{
	char *save, *p, *f;
	int i, len;
	if (grfp == 0)
		setgrent();
	if (grfp == 0)
		return ((struct group *)0);
	if (fgets(grline, sizeof(grline), grfp) == 0)
		return ((struct group *)0);
	len = 0;
	while (grline[len] && grline[len] != '\n')
		len++;
	grline[len] = 0;
	p = grline;
	f = p;
	while (*p && *p != ':')
		p++;
	if (*p)
		*p++ = 0;
	gres.gr_name = f;
	f = p;
	while (*p && *p != ':')
		p++;
	if (*p)
		*p++ = 0;
	gres.gr_passwd = f;
	f = p;
	while (*p && *p != ':')
		p++;
	if (*p)
		*p++ = 0;
	gres.gr_gid = atoi(f);
	save = p;
	for (i = 0; i < 31; i++) {
		while (*p == ',')
			p++;
		if (*p == 0)
			break;
		grmembers[i] = p;
		while (*p && *p != ',')
			p++;
		if (*p)
			*p++ = 0;
	}
	grmembers[i] = 0;
	gres.gr_mem = grmembers;
	(void)save;
	return (&gres);
}

struct group *
getgrnam(const char *name)
{
	setgrent();
	while (getgrent()) {
		if (strcmp(gres.gr_name, name) == 0)
			return (&gres);
	}
	return ((struct group *)0);
}

struct group *
getgrgid(int gid)
{
	setgrent();
	while (getgrent()) {
		if (gres.gr_gid == gid)
			return (&gres);
	}
	return ((struct group *)0);
}

/* --- misc helpers the gen/ pieces expect ----------------------- */

int atoi(const char *s)
{
	int v = 0, neg = 0;
	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '-') {
		neg = 1;
		s++;
	} else if (*s == '+')
		s++;
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return (neg ? -v : v);
}

long atol(const char *s)
{
	long v = 0;
	int neg = 0;
	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '-') {
		neg = 1;
		s++;
	} else if (*s == '+')
		s++;
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return (neg ? -v : v);
}

int fflush(FILE *f)
{
	return (fflush_(f));
}

void setbuf(FILE *f, char *buf)
{
	if (buf == 0) {
		f->_flag |= _IONBF;
		f->_cnt = 0;
	} else {
		f->_flag &= ~_IONBF;
		f->_base = f->_ptr = buf;
		f->_bufsiz = BUFSIZ;
		f->_cnt = 0;	/* empty: _filbuf fills it on first read */
	}
}

FILE *fdopen(int fd, const char *mode)
{
	FILE *f;

	if (fd < 0)
		return ((FILE *)0);
	f = (FILE *)malloc(sizeof(FILE));
	if (f == 0)
		return ((FILE *)0);
	f->_cnt = 0;
	f->_ptr = f->_base = 0;
	f->_bufsiz = 0;
	f->_flag = (mode[0] == 'r') ? _IOREAD : _IOWRT;
	if (mode[1] == '+')
		f->_flag = _IORW;	/* upstream: '+' replaces, not adds */
	if (mode[0] == 'a')
		lseek(fd, 0, 2);	/* L_XTND: append */
	f->_file = (char)fd;
	return (f);
}

void rewind(FILE *f)
{
	lseek(f->_file, 0, 0);
	f->_ptr = f->_base;
	f->_cnt = 0;
	f->_flag &= ~_IOEOF;
}

char *getenv(const char *name)
{
	char **ep;
	int nlen = 0;
	while (name[nlen])
		nlen++;
	for (ep = environ; ep && *ep; ep++) {
		if (strncmp(*ep, name, (unsigned long)nlen) == 0 &&
		    (*ep)[nlen] == '=')
			return (*ep + nlen + 1);
	}
	return ((char *)0);
}

/* gettimeofday via the kernel (116); timeval from sys/time.h. */
struct timeval;

int gettimeofday(struct timeval *tp, void *tzp)
{
	return ((int)SYS(116, tp, tzp, 0, 0, 0, 0));
}

int settimeofday(struct timeval *tp, void *tzp)
{
	return ((int)SYS(122, tp, tzp, 0, 0, 0, 0));
}

/* getwd: classic ../ climbing (2.11BSD has no getcwd syscall). */
#include <sys/dir.h>

static int
same_inode(struct stat *a, struct stat *b)
{
	return (a->st_dev == b->st_dev && a->st_ino == b->st_ino);
}

char *
getwd(char *buf)
{
	struct stat curst, dotdot, rootst;
	char *p = buf;
	int savefd, retok = 0;

	savefd = open(".", 0);
	if (savefd < 0)
		return ((char *)0);
	if (stat(".", &curst) < 0 || stat("/", &rootst) < 0) {
		close(savefd);
		return ((char *)0);
	}
	*p = 0;
	while (!same_inode(&curst, &rootst)) {
		char namebuf[512];
		DIR *dir;
		struct direct *de;
		char *found = 0;
		if (stat("..", &dotdot) < 0)
			break;
		dir = opendir("..");
		if (dir == 0)
			break;
		while ((de = readdir(dir)) != 0) {
			struct stat st;
			char path[600];
			/* compare by inode via stat of ../name */
			strcpy(path, "../");
			strcat(path, de->d_name);
			if (stat(path, &st) == 0 &&
			    same_inode(&st, &curst)) {
				found = de->d_name;
				break;
			}
		}
		closedir(dir);
		if (found == 0)
			break;
		/* prepend /name */
		{
			char tmp[512];
			strcpy(tmp, "/");
			strcat(tmp, found);
			strcat(tmp, p);
			strcpy(p, tmp);
		}
		if (chdir("..") < 0)
			break;
		if (stat(".", &curst) < 0)
			break;
	}
	if (p[0] == 0)
		strcpy(p, "/");
	retok = 1;
	fchdir(savefd);
	close(savefd);
	return (retok ? buf : (char *)0);
}

/* _getlogin: the utmp lookup (gen/getlogin.c calls it); no utmp
 * maintenance yet -- return NULL (callers fall back). */
char *_getlogin(void)
{
	return ((char *)0);
}

/* --- sockets -------------------------------------------------------
 * The syscall numbers are init_sysent.c's (97 socket, 98 connect,
 * 99 accept, 101 send, 102 recv, 104 bind, 105 setsockopt, 106
 * listen, 113 recvmsg, 114 sendmsg, 118 getsockopt, 125 recvfrom,
 * 133 sendto, 134 shutdown, 135 socketpair, 141 getpeername,
 * 150 getsockname); only AF_UNIX is registered in the kernel. */
#include <sys/socket.h>
#include <sys/un.h>

int socket(int domain, int type, int protocol)
{
	return ((int)SYS(97, domain, type, protocol, 0, 0, 0));
}

int flock(int fd, int op)
{
	return ((int)SYS(131, fd, op, 0, 0, 0, 0));
}

int fchown(int fd, int uid, int gid)
{
	return ((int)SYS(123, fd, uid, gid, 0, 0, 0));
}

int ftruncate(int fd, long length)
{
	return ((int)SYS(130, fd, length, 0, 0, 0, 0));
}

int getrlimit(int which, void *rlp)
{
	return ((int)SYS(144, which, rlp, 0, 0, 0, 0));
}

int setrlimit(int which, const void *rlp)
{
	return ((int)SYS(145, which, rlp, 0, 0, 0, 0));
}

int bind(int s, const void *name, unsigned long namelen)
{
	return ((int)SYS(104, s, name, namelen, 0, 0, 0));
}

int connect(int s, const void *name, unsigned long namelen)
{
	return ((int)SYS(98, s, name, namelen, 0, 0, 0));
}

int listen(int s, int backlog)
{
	return ((int)SYS(106, s, backlog, 0, 0, 0, 0));
}

int accept(int s, void *name, unsigned long *anamelen)
{
	return ((int)SYS(99, s, name, anamelen, 0, 0, 0));
}

int socketpair(int domain, int type, int protocol, int *rsv)
{
	return ((int)SYS(135, domain, type, protocol, rsv, 0, 0));
}

int shutdown(int s, int how)
{
	return ((int)SYS(134, s, how, 0, 0, 0, 0));
}

int setsockopt(int s, int level, int name, const void *val,
    unsigned long valsize)
{
	return ((int)SYS(105, s, level, name, val, valsize, 0));
}

int getsockopt(int s, int level, int name, void *val,
    unsigned long *avalsize)
{
	return ((int)SYS(118, s, level, name, val, avalsize, 0));
}

long sendto(int s, const void *buf, unsigned long len, int flags,
    const void *to, unsigned long tolen)
{
	return SYS(133, s, buf, len, flags, to, tolen);
}

long recvfrom(int s, void *buf, unsigned long len, int flags,
    void *from, unsigned long *fromlenaddr)
{
	return SYS(125, s, buf, len, flags, from, fromlenaddr);
}

long send(int s, const void *buf, unsigned long len, int flags)
{
	return SYS(101, s, buf, len, flags, 0, 0);
}

long recv(int s, void *buf, unsigned long len, int flags)
{
	return SYS(102, s, buf, len, flags, 0, 0);
}

long sendmsg(int s, const void *msg, int flags)
{
	return SYS(114, s, msg, flags, 0, 0, 0);
}

long recvmsg(int s, void *msg, int flags)
{
	return SYS(113, s, msg, flags, 0, 0, 0);
}

int getsockname(int s, void *name, unsigned long *anamelen)
{
	return ((int)SYS(150, s, name, anamelen, 0, 0, 0));
}

int getpeername(int s, void *name, unsigned long *anamelen)
{
	return ((int)SYS(141, s, name, anamelen, 0, 0, 0));
}

/* gethostbyname: no resolver (and no INET) on amd64; syslogd's
 * remote-host forwarding treats NULL as "unknown host". */
void *gethostbyname(const char *name)
{
	(void)name;
	return ((void *)0);
}

void *gethostbyaddr(const char *addr, unsigned long len, int type)
{
	(void)addr; (void)len; (void)type;
	return ((void *)0);
}

void *getservbyname(const char *name, const char *proto)
{
	(void)name; (void)proto;
	return ((void *)0);
}

int fsync(int fd)
{
	return ((int)SYS(95, fd, 0, 0, 0, 0, 0));
}

/* --- syslog ---------------------------------------------------------
 * Client side of syslogd(8): datagrams to _PATH_LOG (/dev/log).
 * Falls back to stderr when the daemon socket is unreachable,
 * which is also what date's time-set log wants on a bare boot. */
#include <stdarg.h>
#include <syslog.h>

static int sys_logfd = -1;
static char sys_tag[64];
static int sys_logopt, sys_fac = LOG_USER;

void openlog(const char *ident, int logopt, int facility)
{
	sys_tag[0] = 0;
	if (ident)
		strncpy(sys_tag, ident, sizeof(sys_tag) - 1);
	sys_logopt = logopt;
	if (facility)
		sys_fac = facility;
}

void closelog(void)
{
	if (sys_logfd >= 0)
		close(sys_logfd);
	sys_logfd = -1;
}

void vsyslog(int prio, const char *fmt, va_list ap)
{
	char buf[1024];
	char *p = buf;
	int wire = prio;

	if ((wire & LOG_FACMASK) == 0)
		wire |= sys_fac;
	if (sys_logfd < 0) {
		struct sockaddr_un sun;
		sys_logfd = socket(AF_UNIX, SOCK_DGRAM, 0);
		if (sys_logfd >= 0) {
			sun.sun_family = AF_UNIX;
			strcpy(sun.sun_path, _PATH_LOG);
			if (connect(sys_logfd, (struct sockaddr *)&sun,
			    (unsigned long)(sizeof(sun.sun_family) +
			    strlen(sun.sun_path))) < 0) {
				close(sys_logfd);
				sys_logfd = -1;
			}
		}
	}
	p += sprintf(p, "<%d>", wire);
	if (sys_tag[0]) {
		p += sprintf(p, "%s", sys_tag);
		if (sys_logopt & LOG_PID)
			p += sprintf(p, "[%d]", (int)getpid());
		p += sprintf(p, ": ");
	}
	(void)vsprintf(p, fmt, ap);
	if (sys_logfd >= 0) {
		if (send(sys_logfd, buf, (unsigned long)strlen(buf), 0) < 0)
			fprintf(stderr, "%s\n", buf + (strchr(buf, '>') ?
			    strchr(buf, '>') + 1 - buf : 0));
	} else
		fprintf(stderr, "%s\n", buf + (strchr(buf, '>') ?
		    strchr(buf, '>') + 1 - buf : 0));
}

void syslog(int prio, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsyslog(prio, fmt, ap);
	va_end(ap);
}

int getgroups(int ngroups, int *groups)
{
	return ((int)SYS(79, ngroups, groups, 0, 0, 0, 0));
}

int setgroups(int ngroups, int *groups)
{
	return ((int)SYS(80, ngroups, groups, 0, 0, 0, 0));
}

unsigned long strspn(const char *s, const char *accept)
{
	unsigned long n = 0;
	while (s[n] && strchr(accept, s[n]))
		n++;
	return (n);
}

unsigned long strcspn(const char *s, const char *reject)
{
	unsigned long n = 0;
	while (s[n] && strchr(reject, s[n]) == 0)
		n++;
	return (n);
}

char *strpbrk(const char *s, const char *accept)
{
	while (*s) {
		if (strchr(accept, *s))
			return ((char *)s);
		s++;
	}
	return ((char *)0);
}

#include <sys/sysctl.h>

/* gethostname/sethostname via sysctl(KERN_HOSTNAME); the kernel
 * keeps the name in kern_sysctl.c's hostname[] (empty at boot
 * until rc sets it from /etc/myname). */
#include <sys/utsname.h>

int uname(struct utsname *u)
{
	static const int mibs[5][2] = {
		{ CTL_KERN, KERN_OSTYPE },
		{ CTL_KERN, KERN_HOSTNAME },
		{ CTL_KERN, KERN_OSRELEASE },
		{ CTL_KERN, KERN_VERSION },
		{ CTL_HW, HW_MACHINE },
	};
	char *fields[5];
	int i;

	fields[0] = u->sysname;
	fields[1] = u->nodename;
	fields[2] = u->release;
	fields[3] = u->version;
	fields[4] = u->machine;
	bzero((char *)u, sizeof(*u));
	for (i = 0; i < 5; i++) {
		unsigned long n = 128;
		(void)sysctl((int *)mibs[i], 2, fields[i], &n, (void *)0, 0);
	}
	return (0);
}

int gethostname(char *name, unsigned long len)
{
	int mib[2];
	unsigned long n = len;

	mib[0] = CTL_KERN;
	mib[1] = KERN_HOSTNAME;
	if (sysctl(mib, 2, name, &n, (void *)0, 0) < 0)
		return (-1);
	return (0);
}

int sethostname(const char *name, unsigned long len)
{
	int mib[2];

	mib[0] = CTL_KERN;
	mib[1] = KERN_HOSTNAME;
	if (sysctl(mib, 2, (void *)0, (unsigned long *)0,
	    (void *)name, len) < 0)
		return (-1);
	return (0);
}

/* cfree: the pre-ANSI name ls.c still uses. */
void cfree(void *p) { free(p); }

/* sysctl: __sysctl(23) with kern_sysctl.c's sysctl_args slots. */
int sysctl(int *name, unsigned long namelen, void *oldp,
    unsigned long *oldlenp, void *newp, unsigned long newlen)
{
	return ((int)SYS(23, name, namelen, oldp, oldlenp, newp, newlen));
}

int vhangup(void) { return ((int)SYS(76, 0, 0, 0, 0, 0, 0)); }

int execle(const char *path, const char *arg0, ...)
{
	char *argv[64];
	int i = 0;
	__builtin_va_list ap;
	char *a;
	__builtin_va_start(ap, arg0);
	argv[i++] = (char *)arg0;
	for (;;) {
		a = __builtin_va_arg(ap, char *);
		if (a == 0 || i >= 63)
			break;
		argv[i++] = a;
	}
	argv[i] = 0;
	{
		/* BSD execle: one envp (char **) argument after the NULL */
		char **envv = __builtin_va_arg(ap, char **);
		__builtin_va_end(ap);
		return ((int)SYS(59, path, argv, envv, 0, 0, 0));
	}
}

int sigprocmask(int how, void *set, void *oset)
{
	return ((int)SYS(32, how, set, oset, 0, 0, 0));
}

int sigpending(void *set)
{
	return ((int)SYS(34, set, 0, 0, 0, 0, 0));
}

int sigsuspend(void *set)
{
	return ((int)SYS(107, set, 0, 0, 0, 0, 0));
}

/* select() (93): for sleep.c and friends. */
struct timeval;
extern long __syscall6(long, long, long, long, long, long, long);

int select(int nfds, fd_set *in, fd_set *out, fd_set *ex,
    struct timeval *tv)
{
	long r = __syscall6(93, nfds, (long)in, (long)out, (long)ex,
	    (long)tv, 0);
	if (r < 0 && r >= -4095) {
		errno = (int)-r;
		return (-1);
	}
	return ((int)r);
}

/* --- login-era helpers ------------------------------------------- */

int strcasecmp(const char *a, const char *b)
{
	for (;;) {
		int ca = (unsigned char)*a, cb = (unsigned char)*b;
		if (ca >= 'A' && ca <= 'Z')
			ca += 32;
		if (cb >= 'A' && cb <= 'Z')
			cb += 32;
		if (ca != cb)
			return (ca - cb);
		if (ca == 0)
			return (0);
		a++;
		b++;
	}
}

int strncasecmp(const char *a, const char *b, unsigned long n)
{
	while (n--) {
		int ca = (unsigned char)*a, cb = (unsigned char)*b;
		if (ca >= 'A' && ca <= 'Z')
			ca += 32;
		if (cb >= 'A' && cb <= 'Z')
			cb += 32;
		if (ca != cb)
			return (ca - cb);
		if (ca == 0)
			return (0);
		a++;
		b++;
	}
	return (0);
}

int getdtablesize(void) { return (64); }

int setpriority(int which, int who, int prio)
{
	return ((int)SYS(96, which, who, prio, 0, 0, 0));
}

int getpriority(int which, int who)
{
	return ((int)SYS(100, which, who, 0, 0, 0, 0));
}

int setlogin(const char *name)
{
	return ((int)SYS(43, name, 0, 0, 0, 0, 0));
}

/* quota(): no quotas configured (conf/AMD64 QUOTA off in effect). */
int quota(int cmd, int uid, char *arg, int arg2)
{
	(void)cmd; (void)uid; (void)arg; (void)arg2;
	errno = EINVAL;	/* login tolerates EINVAL from quota() */
	return (-1);
}

int execlp(const char *file, const char *arg0, ...)
{
	char *argv[64];
	int i = 0;
	__builtin_va_list ap;
	char *a;
	const char *path = getenv("PATH");
	char pathbuf[1024];
	if (path == 0)
		path = "/bin:/usr/bin";
	__builtin_va_start(ap, arg0);
	argv[i++] = (char *)arg0;
	for (;;) {
		a = __builtin_va_arg(ap, char *);
		if (a == 0 || i >= 63)
			break;
		argv[i++] = a;
	}
	argv[i] = 0;
	__builtin_va_end(ap);
	if (strchr(file, '/')) {
		execve(file, argv, environ);
		return (-1);
	}
	while (*path) {
		const char *colon = strchr(path, ':');
		int len = colon ? (int)(colon - path) : (int)strlen(path);
		if (len == 0)
			len = 1;
		if (len > 900)
			len = 900;
		strncpy(pathbuf, path, (unsigned long)len);
		pathbuf[len] = 0;
		if (pathbuf[len - 1] != '/')
			strcat(pathbuf, "/");
		strcat(pathbuf, file);
		execve(pathbuf, argv, environ);
		if (errno != ENOENT)
			return (-1);
		path = colon ? colon + 1 : path + strlen(path);
	}
	return (-1);
}

int execvp(const char *file, char **argv)
{
	const char *path = getenv("PATH");
	char pathbuf[1024];

	if (path == 0)
		path = "/bin:/usr/bin";
	if (strchr(file, '/')) {
		execve(file, argv, environ);
		return (-1);
	}
	while (*path) {
		const char *colon = strchr(path, ':');
		int len = colon ? (int)(colon - path) : (int)strlen(path);
		if (len == 0)
			len = 1;
		if (len > 900)
			len = 900;
		strncpy(pathbuf, path, (unsigned long)len);
		pathbuf[len] = 0;
		if (pathbuf[len - 1] != '/')
			strcat(pathbuf, "/");
		strcat(pathbuf, file);
		execve(pathbuf, argv, environ);
		if (errno != ENOENT)
			return (-1);
		path = colon ? colon + 1 : path + strlen(path);
	}
	return (-1);
}

int initgroups(const char *name, int basegid)
{
	int ngroups = 1;
	int *groups = (int *)malloc(sizeof(int) * 32);
	struct group *gr;
	if (groups == 0)
		return (-1);
	groups[0] = basegid;
	setgrent();
	while ((gr = getgrent()) != 0) {
		char **m;
		for (m = gr->gr_mem; *m; m++) {
			if (strcmp(*m, name) == 0 &&
			    ngroups < 32)
				groups[ngroups++] = gr->gr_gid;
		}
	}
	endgrent();
	setgroups(ngroups, groups);
	free(groups);
	return (0);
}

char *getlogin(void)
{
	static char namebuf[16];
	long r = __syscall6(39, (long)namebuf, 0, 0, 0, 0, 0);
	if (r < 0 && r >= -4095)
		return ((char *)0);
	return (namebuf);
}

/* login(utmp*): write the utmp record at this tty's slot. */
#include <utmp.h>
#include <sys/time.h>

int ttyslot(void);

void login(struct utmp *ut)
{
	int fd, slot;
	struct timeval tv;
	slot = ttyslot();
	if (slot < 0)
		return;
	fd = open(_PATH_UTMP, 2);
	if (fd < 0)
		return;
	gettimeofday(&tv, (void *)0);
	ut->ut_time = tv.tv_sec;
	lseek(fd, (long)slot * (long)sizeof(struct utmp), 0);
	write(fd, (char *)ut, sizeof(struct utmp));
	close(fd);
}

/* vfork == fork here (no shared-address-space trick in vm64). */
int vfork(void) { extern int fork(void); return (fork()); }

/* setitimer(83)/getitimer(86): kern_time.c's {which, itv, ovalue}. */
int setitimer(int which, const struct itimerval *value,
    struct itimerval *ovalue)
{
	return ((int)SYS(83, which, value, ovalue, 0, 0, 0));
}

int getitimer(int which, struct itimerval *value)
{
	return ((int)SYS(86, which, value, 0, 0, 0, 0));
}

/* 2.11BSD mount(spec, dir, flags) -> kernel smount(21). */
int mount(const char *spec, const char *dir, int flags)
{
	return ((int)SYS(21, spec, dir, flags, 0, 0, 0));
}

int umount(const char *dir)
{
	return ((int)SYS(22, dir, 0, 0, 0, 0, 0));
}

int statfs(const char *path, void *sb)
{
	return ((int)SYS(28, path, sb, 0, 0, 0, 0));
}

int fstatfs(int fd, void *sb)
{
	return ((int)SYS(29, fd, sb, 0, 0, 0, 0));
}

int getfsstat(void *buf, long bufsize, int flags)
{
	return ((int)SYS(30, buf, bufsize, flags, 0, 0, 0));
}

char *strtok(char *s, const char *delim)
{
	static char *save;
	char *p;
	if (s == 0)
		s = save;
	while (*s && strchr(delim, *s))
		s++;
	if (*s == 0) {
		save = s;
		return ((char *)0);
	}
	p = s;
	while (*s && strchr(delim, *s) == 0)
		s++;
	if (*s) {
		*s = 0;
		save = s + 1;
	} else
		save = s;
	return (p);
}
