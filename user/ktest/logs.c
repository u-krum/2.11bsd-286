/* logs.c - the log device, and the accounting records that come by it. */

#include "ktest.h"
#include <sys/acct.h>

logs(self)
	char *self;
{
	struct acct a;
	int fd, pid, i, n, found;
	long waiting;
	char buf[128];

	part("log");
	fd = ok("open klog", open("/dev/klog", O_RDONLY));
	if (fd >= 0) {
		call("open it twice", open("/dev/klog", O_RDONLY));
		call("F_SETFL", fcntl(fd, F_SETFL, O_NONBLOCK));
		while (read(fd, buf, sizeof (buf)) > 0)
			;
		call("empty", read(fd, buf, sizeof (buf)));
		waiting = -1;
		ok("FIONREAD", ioctl(fd, FIONREAD, &waiting));
		say("waiting", waiting);
		close(fd);
		ok("open again", n = open("/dev/klog", O_RDONLY));
		close(n);
	}
	call("no such log", open("/dev/nolog", O_RDONLY));

	part("accounting");
	fd = ok("open acctlog", open("/dev/acctlog", O_RDONLY));
	if (fd < 0)
		return;
	fcntl(fd, F_SETFL, O_NONBLOCK);
	while (read(fd, (char *)&a, sizeof (a)) > 0)
		;
	if ((pid = forkf()) == 0) {
		for (i = 0; i < 30000; i++)
			;
		done(0);
	}
	reap("child", pid);
	if ((pid = forkf()) == 0) {
		setuid(99);
		kill(getpid(), SIGKILL);
		done(0);
	}
	reap("child", pid);
	found = 0;
	while ((n = read(fd, (char *)&a, sizeof (a))) == sizeof (a)) {
		if (strncmp(a.ac_comm, "ktest", 5) != 0)
			continue;
		found++;
		printf("record: uid %d flag %o\n", a.ac_uid, a.ac_flag & 0377);
		yes("begun", a.ac_btime > 0);
	}
	say("records", (long)found);
	close(fd);
}
