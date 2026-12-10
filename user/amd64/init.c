/*
 * init.c - the amd64 process 1, minimal: put /dev/console on the
 * standard descriptors, announce, and run the shell on it, forever
 * (respawning). The full 2.11BSD sbin/init (utmp, rc scripts,
 * multiuser) is A6 polish once the userland it needs exists; this
 * is the boot-to-shell step the plan's Phase 4 gate asks for.
 */

#include <fcntl.h>
#include <unistd.h>

extern char **environ;

static void
msg(const char *s)
{
	int n = 0;
	while (s[n])
		n++;
	write(2, s, (unsigned long)n);
}

main()
{
	int fd, st;
	char *argv[2];
	int pid;

	fd = open("/dev/console", O_RDWR);
	if (fd >= 0) {
		dup2(fd, 0);
		dup2(fd, 1);
		dup2(fd, 2);
		if (fd > 2)
			close(fd);
	}
	msg("2.11BSD/amd64 init: /bin/sh\n");
	argv[0] = "/bin/sh";
	argv[1] = (char *)0;
	for (;;) {
		pid = fork();
		if (pid == 0) {
			execve("/bin/sh", argv, environ);
			msg("init: cannot exec /bin/sh\n");
			_exit(127);
		}
		if (pid < 0) {
			msg("init: fork failed\n");
			return (1);
		}
		while (waitpid(pid, &st, 0) < 0)
			;
		msg("init: shell exited, respawning\n");
	}
}
