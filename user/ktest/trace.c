/* trace.c - ptrace: a child stopped, read, changed, stepped. */

#include "ktest.h"
#include <sys/ptrace.h>

int	value = 1111;

target()
{
	return (value);
}

pt(name, req, pid, addr, data)
	char *name;
	int req, pid, *addr, data;
{
	register int r;

	errno = 0;
	r = ptrace(req, pid, addr, data);
	if (errno)
		printf("%s errno %d\n", name, errno);
	else
		printf("%s ok\n", name);
	return (r);
}

trace(self)
	char *self;
{
	int pid, w, x, st;
	int *code;

	part("trace");
	pt("not traced", PT_CONTINUE, 30000, (int *)1, 0);
	if ((pid = forkf()) == 0) {
		ptrace(PT_TRACE_ME, 0, (int *)0, 0);
		kill(getpid(), SIGUSR1);
		done(target());
	}
	reap("child", pid);
	code = (int *)target;
	w = pt("read data", PT_READ_D, pid, &value, 0);
	say("value", (long)w);
	pt("write data", PT_WRITE_D, pid, &value, 42);
	say("value", (long)ptrace(PT_READ_D, pid, &value, 0));
	say("mine", (long)value);
	w = pt("read text", PT_READ_I, pid, code, 0);
	pt("write text", PT_WRITE_I, pid, code, w);
	pt("read u", PT_READ_U, pid, (int *)0, 0);
	pt("read past u", PT_READ_U, pid, (int *)30000, 0);
	pt("step", PT_STEP, pid, (int *)1, 0);
	reap("child", pid);
	pt("step", PT_STEP, pid, (int *)1, 0);
	reap("child", pid);
	pt("bad request", 99, pid, (int *)0, 0);
	pt("continue", PT_CONTINUE, pid, (int *)1, 0);
	reap("child", pid);

	if ((pid = forkf()) == 0) {
		ptrace(PT_TRACE_ME, 0, (int *)0, 0);
		execl(self, self, "traced", (char *)0);
		done(1);
	}
	reap("exec stops", pid);
	pt("continue", PT_CONTINUE, pid, (int *)1, 0);
	reap("child", pid);

	if ((pid = forkf()) == 0) {
		ptrace(PT_TRACE_ME, 0, (int *)0, 0);
		kill(getpid(), SIGINT);
		done(0);
	}
	reap("child", pid);
	pt("continue with a signal", PT_CONTINUE, pid, (int *)1, SIGTERM);
	/* a traced process stops at that one too */
	reap("child", pid);
	pt("kill", PT_KILL, pid, (int *)0, 0);
	reap("child", pid);
}
