/* resource.c - priorities, limits, usage, core files, profiling. */

#include "ktest.h"

unsigned short	prof[1050];

/* something to be profiled */
long
busy()
{
	struct rusage r;
	long i, x;

	x = 0;
	do {
		for (i = 0; i < 20000; i++)
			x += i;
		getrusage(RUSAGE_SELF, &r);
	} while (r.ru_utime.tv_sec == 0 && r.ru_utime.tv_usec < 600000L);
	return (x);
}

resources()
{
	struct rlimit rl, was;
	struct rusage r;
	int pid, i, fd, n;
	char buf[512];

	part("resources");
	errno = 0;
	call("getpriority", getpriority(PRIO_PROCESS, 0));
	call("setpriority", setpriority(PRIO_PROCESS, 0, 5));
	errno = 0;
	call("getpriority", getpriority(PRIO_PROCESS, 0));
	call("nice", nice(2));
	errno = 0;
	call("getpriority", getpriority(PRIO_PROCESS, getpid()));
	call("setpriority beyond", setpriority(PRIO_PROCESS, 0, 100));
	errno = 0;
	call("clipped", getpriority(PRIO_PROCESS, 0));
	call("setpriority below", setpriority(PRIO_PROCESS, 0, -100));
	errno = 0;
	call("clipped", getpriority(PRIO_PROCESS, 0));
	setpriority(PRIO_PROCESS, 0, 0);
	call("getpriority nobody", getpriority(PRIO_PROCESS, 30000));
	call("getpriority bad", getpriority(9, 0));
	if ((pid = forkf()) == 0) {
		setuid(99);
		call("raise priority", setpriority(PRIO_PROCESS, 0, -5));
		call("lower it", setpriority(PRIO_PROCESS, 0, 5));
		call("another's", setpriority(PRIO_PROCESS, getppid(), 5));
		done(0);
	}
	reap("child", pid);

	for (i = 0; i < RLIM_NLIMITS; i++) {
		n = getrlimit(i, &rl);
		printf("limit %d: %d %ld %ld\n", i, n,
		    i == RLIMIT_DATA || i == RLIMIT_STACK ||
		    i == RLIMIT_RSS ? 0L : rl.rlim_cur,
		    i == RLIMIT_DATA || i == RLIMIT_STACK ||
		    i == RLIMIT_RSS ? 0L : rl.rlim_max);
	}
	call("getrlimit bad", getrlimit(RLIM_NLIMITS, &rl));
	if ((pid = forkf()) == 0) {
		/* more than the output, which may be going to a file */
		rl.rlim_cur = 100000L;
		rl.rlim_max = 200000L;
		call("setrlimit", setrlimit(RLIMIT_FSIZE, &rl));
		setuid(99);
		rl.rlim_cur = 200000L;
		call("raise to the maximum", setrlimit(RLIMIT_FSIZE, &rl));
		rl.rlim_max = 300000L;
		call("raise the maximum", setrlimit(RLIMIT_FSIZE, &rl));
		getrlimit(RLIMIT_FSIZE, &rl);
		say("limit", rl.rlim_cur);
		done(0);
	}
	reap("child", pid);

	/* core files: the program's name and ".core" */
	unlink("ktest.core");
	if ((pid = forkf()) == 0)  {
		abort();
		done(0);
	}
	reap("abort", pid);
	yes("core written", fsize("ktest.core") > 0);
	unlink("ktest.core");
	if ((pid = forkf()) == 0)  {
		rl.rlim_cur = 0;
		rl.rlim_max = 0;
		setrlimit(RLIMIT_CORE, &rl);
		kill(getpid(), SIGQUIT);
		done(0);
	}
	reap("no core", pid);
	yes("core not written", fsize("ktest.core") < 0);

	call("profil", profil(prof, sizeof (prof), 0, 02000));
	busy();
	call("profil off", profil(prof, sizeof (prof), 0, 0));
	/*
	 * Whether samples arrive is not compared: the reference system
	 * counts none (user/systest.c checks the port's).
	 */

	call("getrusage", getrusage(RUSAGE_SELF, &r));
	yes("user time", r.ru_utime.tv_sec > 0 || r.ru_utime.tv_usec > 500000L);
	if ((pid = forkf()) == 0) {
		busy();
		fd = open("big", O_WRONLY | O_CREAT, 0644);
		for (i = 0; i < 20; i++)
			write(fd, buf, sizeof (buf));
		fsync(fd);
		done(0);
	}
	reap("child", pid);
	call("getrusage children", getrusage(RUSAGE_CHILDREN, &r));
	yes("their time", r.ru_utime.tv_sec > 0 || r.ru_utime.tv_usec > 500000L);
	yes("their output", r.ru_oublock > 0);
	call("getrusage bad", getrusage(5, &r));
	unlink("big");
}
