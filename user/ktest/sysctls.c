/* sysctls.c - what __sysctl tells, and the little it lets change. */

#include "ktest.h"
#include <sys/sysctl.h>

char	big[12000];

ctl(a, b, old, len, new, newlen)
	int a, b;
	char *old;
	size_t *len;
	char *new;
	size_t newlen;
{
	int mib[2];

	mib[0] = a;
	mib[1] = b;
	return (sysctl(mib, 2, old, len, new, newlen));
}

cint(name, a, b)
	char *name;
	int a, b;
{
	int v;
	size_t len;

	len = sizeof (v);
	v = 0;
	if (ctl(a, b, (char *)&v, &len, (char *)0, 0) < 0)
		return (call(name, -1));
	printf("%s %d\n", name, v);
	return (v);
}

sysctls()
{
	char name[64], old[64];
	size_t len, oldlen;
	struct timeval boot;
	long l;
	int mib[4], pid, i, n, found;
	struct kinfo_proc *kp;

	part("sysctl");
	len = sizeof (name);
	call("ostype", ctl(CTL_KERN, KERN_OSTYPE, name, &len, (char *)0, 0));
	printf("is %s, length %d\n", name, (int)len);
	len = sizeof (name);
	ok("osrelease", ctl(CTL_KERN, KERN_OSRELEASE, name, &len,
	    (char *)0, 0));
	printf("is %s\n", name);
	len = sizeof (l);
	ok("osrevision", ctl(CTL_KERN, KERN_OSREV, (char *)&l, &len,
	    (char *)0, 0));
	say("is", l);
	len = sizeof (big);
	ok("version", ctl(CTL_KERN, KERN_VERSION, big, &len, (char *)0, 0));
	yes("has the system", strncmp(big, "2.11", 4) == 0);
	len = 3;
	call("short buffer", ctl(CTL_KERN, KERN_OSTYPE, name, &len,
	    (char *)0, 0));
	len = 0;
	ok("size only", ctl(CTL_KERN, KERN_OSTYPE, (char *)0, &len,
	    (char *)0, 0));
	say("needs", (long)len);

	len = sizeof (old);
	ctl(CTL_KERN, KERN_HOSTNAME, old, &len, (char *)0, 0);
	oldlen = len;
	ok("set hostname", ctl(CTL_KERN, KERN_HOSTNAME, (char *)0,
	    (size_t *)0, "ktesthost", 9));
	len = sizeof (name);
	ctl(CTL_KERN, KERN_HOSTNAME, name, &len, (char *)0, 0);
	printf("hostname %s\n", name);
	gethostname(name, sizeof (name));
	printf("gethostname %s\n", name);
	call("sethostname", sethostname(old, (int)oldlen));
	l = 12345678L;
	call("sethostid", sethostid(l));
	say("gethostid", gethostid());
	sethostid(0L);

	cint("ngroups", CTL_KERN, KERN_NGROUPS);
	{
		int v = 0;

		len = sizeof (v);
		ok("maxproc", ctl(CTL_KERN, KERN_MAXPROC, (char *)&v, &len,
		    (char *)0, 0));
		yes("some", v > 10);
	}
	cint("argmax", CTL_KERN, KERN_ARGMAX);
	cint("securelevel", CTL_KERN, KERN_SECURELVL);
	cint("posix1", CTL_KERN, KERN_POSIX1);
	cint("job control", CTL_KERN, KERN_JOB_CONTROL);
	cint("saved ids", CTL_KERN, KERN_SAVED_IDS);
	cint("ncpu", CTL_HW, HW_NCPU);
	cint("pagesize", CTL_HW, HW_PAGESIZE);
	len = sizeof (boot);
	ok("boottime", ctl(CTL_KERN, KERN_BOOTTIME, (char *)&boot, &len,
	    (char *)0, 0));
	yes("before now", boot.tv_sec > 0 && boot.tv_sec <= time((long *)0));
	{
		struct clockinfo {
			int hz, tick, profhz, stathz;
		} c;

		len = sizeof (big);
		ok("clockrate", ctl(CTL_KERN, KERN_CLOCKRATE, big, &len,
		    (char *)0, 0));
		bcopy(big, (char *)&c, sizeof (c));
		yes("hz", c.hz == 60 || c.hz == 100);
	}
	len = sizeof (big);
	ok("loadavg", ctl(CTL_VM, VM_LOADAVG, big, &len, (char *)0, 0));
	len = sizeof (big);
	ok("vmmeter", ctl(CTL_VM, VM_METER, big, &len, (char *)0, 0));
	len = sizeof (name);
	ok("machine", ctl(CTL_HW, HW_MACHINE, name, &len, (char *)0, 0));
	len = sizeof (name);
	ok("model", ctl(CTL_HW, HW_MODEL, name, &len, (char *)0, 0));
	len = sizeof (l);
	ok("physmem", ctl(CTL_HW, HW_PHYSMEM, (char *)&l, &len,
	    (char *)0, 0));
	yes("some", l > 100000L);
	len = sizeof (name);
	ok("cs_path", ctl(CTL_USER, USER_CS_PATH, name, &len, (char *)0, 0));
	printf("is %s\n", name);
	cint("line max", CTL_USER, USER_LINE_MAX);

	mib[0] = CTL_KERN;
	mib[1] = KERN_PROC;
	mib[2] = KERN_PROC_PID;
	mib[3] = getpid();
	len = sizeof (big);
	ok("proc by pid", sysctl(mib, 4, big, &len, (char *)0, 0));
	say("entries", (long)(len / sizeof (struct kinfo_proc)));
	kp = (struct kinfo_proc *)big;
	yes("is me", kp->kp_proc.p_pid == getpid() &&
	    kp->kp_proc.p_ppid == getppid() && kp->kp_eproc.e_ruid == 0);
	mib[2] = KERN_PROC_ALL;
	len = sizeof (big);
	ok("all processes", sysctl(mib, 3, big, &len, (char *)0, 0));
	n = len / sizeof (struct kinfo_proc);
	found = 0;
	for (i = 0; i < n; i++)
		if (kp[i].kp_proc.p_pid == getpid() ||
		    kp[i].kp_proc.p_pid == 1)
			found++;
	say("with me and init", (long)found);
	mib[1] = KERN_FILE;
	len = sizeof (big);
	ok("files", sysctl(mib, 2, big, &len, (char *)0, 0));
	yes("some open", len > sizeof (struct file));
	mib[1] = KERN_INODE;
	len = sizeof (big);
	i = sysctl(mib, 2, (char *)0, &len, (char *)0, 0);
	ok("inodes size", i);
	yes("some", len > 100);
	mib[1] = KERN_TEXT;
	len = 0;
	ok("texts size", sysctl(mib, 2, (char *)0, &len, (char *)0, 0));

	call("unknown", ctl(CTL_KERN, 99, name, &len, (char *)0, 0));
	call("unknown top", ctl(99, 1, name, &len, (char *)0, 0));
	mib[0] = CTL_KERN;
	call("one component", sysctl(mib, 1, name, &len, (char *)0, 0));
	call("read only", ctl(CTL_KERN, KERN_OSTYPE, (char *)0,
	    (size_t *)0, "x", 1));
	if ((pid = forkf()) == 0) {
		setuid(99);
		call("not root", ctl(CTL_KERN, KERN_HOSTNAME, (char *)0,
		    (size_t *)0, "x", 1));
		call("sethostname", sethostname("x", 1));
		done(0);
	}
	reap("child", pid);
}
