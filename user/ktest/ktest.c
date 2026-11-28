/*
 * ktest.c - what the kernel's system calls do, printed a line at a time,
 * so that the 286's kernel can be compared with the PDP-11's running the
 * same program: the expected output (ktest.out) is what 2.11BSD printed
 * on the PDP-11 (mkexpect.sh).  Where the two machines may rightly differ
 * - sizes, addresses, rates - a line says only whether what must be true
 * is.  Each part is a file here.  Run it by its full path, which it execs.
 */

#include "ktest.h"

char	*dir = "/tmp/ktdir";

/* "name value" */
say(name, v)
	char *name;
	long v;
{
	printf("%s %ld\n", name, v);
}

yes(name, v)
	char *name;
	int v;
{
	printf("%s %s\n", name, v ? "yes" : "NO");
}

/* a call's result: its value, or -1 and why */
call(name, v)
	char *name;
	int v;
{
	if (v == -1)
		printf("%s -1 errno %d\n", name, errno);
	else
		printf("%s %d\n", name, v);
	return (v);
}

/* whether a call worked, when its value may differ */
ok(name, v)
	char *name;
	int v;
{
	if (v == -1)
		printf("%s -1 errno %d\n", name, errno);
	else
		printf("%s ok\n", name);
	return (v);
}

/* fork with nothing buffered to be printed twice */
forkf()
{
	register int pid;

	fflush(stdout);
	if ((pid = fork()) < 0)
		call("fork", pid);
	return (pid);
}

/* end a child: _exit() after its output */
done(code)
	int code;
{
	fflush(stdout);
	_exit(code);
}

/* wait for the child pid, and say how it ended or stopped */
reap(name, pid)
	char *name;
	int pid;
{
	int status, w;

	status = -1;
	while ((w = wait4(pid, &status, WUNTRACED, (struct rusage *)0)) != pid)
		if (w == -1 && errno != EINTR) {
			call(name, w);
			return (-1);
		}
	if ((status & 0377) == 0177)
		printf("%s stopped %d\n", name, status >> 8);
	else if (status & 0177)
		printf("%s signal %d%s\n", name, status & 0177,
		    status & 0200 ? " core" : "");
	else
		printf("%s exit %d\n", name, status >> 8);
	return (status);
}

/* make the file name, holding text */
mkfile(name, text)
	char *name, *text;
{
	register int fd;

	if ((fd = creat(name, 0644)) < 0) {
		call("creat", fd);
		return;
	}
	write(fd, text, strlen(text));
	close(fd);
}

long
fsize(name)
	char *name;
{
	struct stat st;

	if (stat(name, &st) < 0)
		return (-1L);
	return ((long)st.st_size);
}

part(name)
	char *name;
{
	printf("-- %s\n", name);
	fflush(stdout);
}

main(argc, argv)
	int argc;
	char **argv;
{
	if (argc > 1)
		return (execed(argc, argv));
	/* a line at a time: a part that hangs shows how far it got */
	setlinebuf(stdout);
	umask(022);
	mkdir(dir, 0755);
	if (chdir(dir) < 0) {
		call("chdir", -1);
		return (1);
	}
	files();
	descriptors(argv[0]);
	pipes();
	signals();
	times_();
	resources();
	ids();
	trace(argv[0]);
	sysctls();
	logs(argv[0]);
	formats();
	chdir("/");
	call("rmdir", rmdir(dir));
	printf("-- end\n");
	return (0);
}
