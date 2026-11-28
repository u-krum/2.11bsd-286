/*
 * init.c - process 1 for the boot test: the first program the 286
 * kernel runs from its root file system.
 *
 * It opens the console as its standard input, output and error, runs
 * /bin/hello and /bin/systest one after the other as children, waiting
 * for each, and halts the machine, which syncs the disk on the way down. It exercises exec, fork, wait, the
 * console tty and reboot, which is what a booted system needs before
 * 2.11BSD's own init(8) can run.
 */

#define	RB_HALT	0x008

char	*hargv[] = { "hello", "from", "init", 0 };
char	*sargv[] = { "systest", 0 };

puts(s)
	register char *s;
{
	register char *p;

	for (p = s; *p; p++)
		;
	write(1, s, p - s);
}

putn(n)
	register int n;
{
	char buf[8];
	register char *p;

	p = &buf[7];
	*p = 0;
	if (n < 0) {
		puts("-");
		n = -n;
	}
	do {
		*--p = '0' + n % 10;
		n /= 10;
	} while (n);
	puts(p);
}

/* Run a program as a child, wait for it, and say how it ended. */
run(path, av)
	char *path, **av;
{
	int pid, status, w;

	pid = fork();
	if (pid < 0) {
		puts("init: fork failed\n");
		return;
	}
	if (pid == 0) {
		execv(path, av);
		puts("init: cannot exec ");
		puts(path);
		puts("\n");
		exit(127);
	}
	puts("init: started pid ");
	putn(pid);
	puts("\n");
	status = 0;
	while ((w = wait4(-1, &status, 0, 0)) != pid && w != -1)
		;
	puts("init: pid ");
	putn(w);
	if (status & 0177) {
		puts(" killed by signal ");
		putn(status & 0177);
	} else {
		puts(" exited with status ");
		putn((status >> 8) & 0377);
	}
	puts("\n");
}

main(argc, argv)
	int argc;
	char **argv;
{
	if (open("/dev/console", 2) != 0)
		reboot(RB_HALT);
	dup(0);
	dup(0);
	puts("init: running as pid ");
	putn(getpid());
	puts(", ");
	putn(argc);
	puts(" argument(s), argv[0] ");
	puts(argv[0]);
	puts("\n");

	run("/bin/hello", hargv);
	run("/bin/systest", sargv);
	sync();
	reboot(RB_HALT);
	return (0);
}
