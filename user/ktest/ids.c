/* ids.c - who a process is, and what that lets it do. */

#include "ktest.h"

showids(name)
	char *name;
{
	printf("%s: uid %d %d gid %d %d\n", name, getuid(), geteuid(),
	    getgid(), getegid());
}

showgroups()
{
	int g[NGROUPS];
	register int i, n;

	n = getgroups(NGROUPS, g);
	printf("groups %d:", n);
	for (i = 0; i < n; i++)
		printf(" %d", g[i]);
	printf("\n");
}

ids()
{
	int g[4], pid, p[2], fd, me, st;
	char name[20], c;

	part("ids");
	showids("start");
	g[0] = 0;
	g[1] = 5;
	g[2] = 20;
	call("setgroups", setgroups(3, g));
	showgroups();
	call("getgroups small", getgroups(1, g));
	call("setgroups too many", setgroups(NGROUPS + 1, g));
	call("setlogin", setlogin("somebody"));
	call("getlogin", getlogin() != 0);
	printf("login %s\n", getlogin());
	setlogin("root");

	me = getpid();
	call("getpgrp", getpgrp(0) >= 0);
	yes("getpid", me > 1 && getppid() > 0);
	if ((pid = forkf()) == 0) {
		call("setpgrp", setpgrp(0, getpid()));
		yes("own group", getpgrp(0) == getpid());
		done(0);
	}
	reap("child", pid);
	call("getpgrp nobody", getpgrp(30000));
	if ((pid = forkf()) == 0) {
		setpgrp(0, getpid());
		pause();
		done(0);
	}
	sleep(1);
	call("killpg", killpg(pid, SIGTERM));
	reap("group", pid);

	mkfile("secret", "s");
	chmod("secret", 0600);
	mkfile("shared", "s");
	chown("shared", 0, 5);
	chmod("shared", 0640);
	chmod(dir, 0777);
	if ((pid = forkf()) == 0) {
		call("setgid", setgid(10));
		call("setgroups", setgroups(1, g));
		call("setuid", setuid(100));
		showids("child");
		call("setuid root", setuid(0));
		call("seteuid root", seteuid(0));
		call("setgid other", setgid(11));
		call("setgroups", setgroups(1, g));
		call("setlogin", setlogin("x"));
		call("open secret", open("secret", O_RDONLY));
		call("access secret", access("secret", R_OK));
		call("chmod", chmod("secret", 0666));
		call("chown", chown("secret", 100, 10));
		call("chroot", chroot(dir));
		call("mknod", mknod("dev", S_IFCHR | 0666, 0));
		call("settimeofday", settimeofday((struct timeval *)0,
		    (struct timezone *)0));
		{
			struct timeval tv;

			tv.tv_sec = 1;
			tv.tv_usec = 0;
			call("settimeofday", settimeofday(&tv,
			    (struct timezone *)0));
			call("adjtime", adjtime(&tv, (struct timeval *)0));
		}
		call("reboot", reboot(0));
		call("kill root", kill(getppid(), SIGTERM));
		ok("create", fd = creat("mine", 0644));
		{
			struct stat s;

			stat("mine", &s);
			say("its uid", (long)s.st_uid);
			say("its gid", (long)s.st_gid);
		}
		call("give it away", chown("mine", 0, 0));
		unlink("mine");
		done(0);
	}
	reap("child", pid);
	if ((pid = forkf()) == 0) {
		g[0] = 5;
		setgroups(1, g);
		setegid(5);
		call("seteuid", seteuid(100));
		showids("effective");
		ok("group may read", open("shared", O_RDONLY));
		call("not write", open("shared", O_WRONLY));
		call("secret", open("secret", O_RDONLY));
		call("access uses the real id", access("secret", R_OK));
		call("seteuid back", seteuid(0));
		showids("back");
		ok("secret", open("secret", O_RDONLY));
		done(0);
	}
	reap("child", pid);
	if ((pid = forkf()) == 0) {
		call("chroot", chroot(dir));
		chdir("/");
		ok("inside", open("/secret", O_RDONLY));
		call("outside", open("/etc/passwd", O_RDONLY));
		call("up", open("/../etc/passwd", O_RDONLY));
		done(0);
	}
	reap("child", pid);

	/* a set-user-id program: this one, run by another user */
	g[0] = 0;
	setgroups(1, g);
	unlink("secret");
	unlink("shared");
	chmod(dir, 0755);
}
