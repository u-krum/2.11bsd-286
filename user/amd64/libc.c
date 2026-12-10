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
int unlink(const char *path) { return ((int)SYS(10, path, 0, 0, 0, 0, 0)); }
int link(const char *oldp, const char *newp) { return ((int)SYS(9, oldp, newp, 0, 0, 0, 0)); }
int access(const char *path, int mode) { return ((int)SYS(33, path, mode, 0, 0, 0, 0)); }
int stat(const char *path, struct stat *sb) { return ((int)SYS(38, path, sb, 0, 0, 0, 0)); }
int fstat(int fd, struct stat *sb) { return ((int)SYS(62, fd, sb, 0, 0, 0, 0)); }
int mknod(const char *path, int mode, int dev)
{
	return ((int)SYS(14, path, mode, dev, 0, 0, 0));
}
long readlink(const char *path, char *buf, unsigned long n)
{
	return SYS(58, path, buf, n, 0, 0, 0);
}
int chroot(const char *path) { return ((int)SYS(61, path, 0, 0, 0, 0, 0)); }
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
	return ((int)SYS(31, signo, ns, os, sigtramp, 0, 0));
}

int sigreturn(void *scp)
{
	return ((int)SYS(103, scp, 0, 0, 0, 0, 0));
}

/* alarm: no kernel timer syscall in 2.11BSD; sh's timeout.h arms are
 * signal-based delays it sits out anyway. Stub: nothing to arm. */
unsigned alarm(unsigned sec)
{
	(void)sec;
	return (0);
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
	f->_flag = (mode[0] == 'r') ? _IOREAD :
	    (mode[1] == '+') ? _IORW : _IOWRT;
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
	return (0);
}

static int
vfmt(FILE *f, char *outbuf, const char *fmt, __builtin_va_list ap)
{
	int count = 0;
	char numbuf[40];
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
		/* flags/width (minimal: '-', '0', digits) */
		int left = 0, zero = 0, width = 0;
		while (*fmt == '-' || *fmt == '0' || *fmt == '+') {
			if (*fmt == '-')
				left = 1;
			if (*fmt == '0')
				zero = 1;
			fmt++;
		}
		while (*fmt >= '0' && *fmt <= '9')
			width = width * 10 + (*fmt++ - '0');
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
		} else if (conv == 's') {
			str = __builtin_va_arg(ap, char *);
			if (str == 0)
				str = "(null)";
			len = (int)strlen(str);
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
	fflush_(stdout);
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
		fflush_(f);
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
