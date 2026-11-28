/* signals.c - masks, the signal stack, interrupted calls. */

#include "ktest.h"

int	got[NSIG];
char	altstack[4096];
int	onalt;

catch(sig)
	int sig;
{
	got[sig]++;
}

where(sig)
	int sig;
{
	char c;

	got[sig]++;
	onalt = &c >= altstack && &c < altstack + sizeof (altstack);
}

/* the child's: signal its parent after a second */
later(sig)
	int sig;
{
	register int pid;

	if ((pid = forkf()) == 0) {
		sleep(1);
		kill(getppid(), sig);
		done(0);
	}
	return (pid);
}

signals()
{
	struct sigaction sa, old;
	struct sigaltstack ss, oss;
	sigset_t set, was, pend;
	int p[2], pid, n;
	char c;

	part("signals");
	sa.sa_handler = catch;
	sa.sa_mask = 0;
	sa.sa_flags = 0;
	call("sigaction", sigaction(SIGUSR1, &sa, &old));
	yes("was default", old.sa_handler == SIG_DFL);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	call("sigprocmask block", sigprocmask(SIG_BLOCK, &set, &was));
	kill(getpid(), SIGUSR1);
	say("held", (long)got[SIGUSR1]);
	call("sigpending", sigpending(&pend));
	yes("pending", sigismember(&pend, SIGUSR1) != 0);
	call("sigprocmask unblock", sigprocmask(SIG_UNBLOCK, &set,
	    (sigset_t *)0));
	say("delivered", (long)got[SIGUSR1]);

	sigprocmask(SIG_BLOCK, &set, (sigset_t *)0);
	pid = later(SIGUSR1);
	call("sigsuspend", sigsuspend(&was));
	say("delivered", (long)got[SIGUSR1]);
	sigprocmask(SIG_SETMASK, &was, &pend);
	yes("mask restored", sigismember(&pend, SIGUSR1) != 0);
	reap("signaller", pid);

	ss.ss_base = altstack;
	ss.ss_size = sizeof (altstack);
	ss.ss_flags = 0;
	call("sigaltstack", sigaltstack(&ss, (struct sigaltstack *)0));
	sa.sa_handler = where;
	sa.sa_flags = SA_ONSTACK;
	sigaction(SIGUSR2, &sa, (struct sigaction *)0);
	kill(getpid(), SIGUSR2);
	say("delivered", (long)got[SIGUSR2]);
	yes("on the signal stack", onalt);
	sa.sa_flags = 0;
	sigaction(SIGUSR2, &sa, (struct sigaction *)0);
	kill(getpid(), SIGUSR2);
	yes("on the signal stack", onalt);
	call("sigaltstack query", sigaltstack((struct sigaltstack *)0, &oss));
	yes("remembered", oss.ss_base == altstack);

	/* a read interrupted, and one restarted */
	pipe(p);
	sa.sa_handler = catch;
	sa.sa_flags = 0;
	sigaction(SIGUSR1, &sa, (struct sigaction *)0);
	pid = later(SIGUSR1);
	call("read interrupted", read(p[0], &c, 1));
	reap("signaller", pid);
	sa.sa_flags = SA_RESTART;
	sigaction(SIGUSR1, &sa, (struct sigaction *)0);
	got[SIGUSR1] = 0;
	if ((pid = forkf()) == 0) {
		sleep(1);
		kill(getppid(), SIGUSR1);
		sleep(1);
		write(p[1], "r", 1);
		done(0);
	}
	n = call("read restarted", read(p[0], &c, 1));
	say("after the signal", (long)got[SIGUSR1]);
	reap("signaller", pid);
	close(p[0]);
	close(p[1]);

	/* SIGCHLD */
	sa.sa_handler = catch;
	sa.sa_flags = 0;
	sigaction(SIGCHLD, &sa, (struct sigaction *)0);
	if ((pid = forkf()) == 0)
		done(4);
	reap("child", pid);
	yes("SIGCHLD", got[SIGCHLD] > 0);
	signal(SIGCHLD, SIG_DFL);

	call("kill nobody", kill(30000, SIGUSR1));
	call("kill bad signal", kill(getpid(), 99));
	call("kill 0", kill(getpid(), 0));
	call("catch SIGKILL", sigaction(SIGKILL, &sa, (struct sigaction *)0));
	if ((pid = forkf()) == 0) {
		signal(SIGINT, SIG_DFL);
		pause();
		done(0);
	}
	sleep(1);
	kill(pid, SIGSTOP);
	reap("stop", pid);
	kill(pid, SIGCONT);
	call("wait4 WNOHANG", wait4(pid, &n, WNOHANG, (struct rusage *)0));
	kill(pid, SIGTERM);
	reap("term", pid);
	call("wait with none", wait(&n));
}
