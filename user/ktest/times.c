/* times.c - the time of day, adjusting it, and the interval timers. */

#include "ktest.h"

int	alarms, valarms, palarms;

onalrm(sig)
{
	alarms++;
}

onvtalrm(sig)
{
	valarms++;
}

onprof(sig)
{
	palarms++;
}

/* microseconds from a to b */
long
since(a, b)
	struct timeval *a, *b;
{
	return ((b->tv_sec - a->tv_sec) * 1000000L +
	    (b->tv_usec - a->tv_usec));
}

times_()
{
	struct timeval t0, t1, set, tv, delta, odelta;
	struct itimerval it, got;
	struct timezone tz;
	long i;
	int n;

	part("times");
	call("gettimeofday", gettimeofday(&t0, &tz));
	yes("sane", t0.tv_sec > 100000000L &&
	    t0.tv_usec >= 0 && t0.tv_usec < 1000000L);
	tv.tv_sec = 1;
	tv.tv_usec = 100000L;
	call("select sleeps", select(0, (fd_set *)0, (fd_set *)0,
	    (fd_set *)0, &tv));
	gettimeofday(&t1, (struct timezone *)0);
	yes("long enough", since(&t0, &t1) >= 1000000L &&
	    since(&t0, &t1) < 3000000L);
	tv.tv_sec = 0;
	tv.tv_usec = 1000000L;
	call("select bad time", select(0, (fd_set *)0, (fd_set *)0,
	    (fd_set *)0, &tv));

	set.tv_sec = 500000000L;
	set.tv_usec = 0;
	call("settimeofday", settimeofday(&set, (struct timezone *)0));
	gettimeofday(&t1, (struct timezone *)0);
	yes("set", t1.tv_sec >= 500000000L && t1.tv_sec < 500000003L);
	yes("time()", time((long *)0) - t1.tv_sec < 3);
	t0.tv_sec += 2;
	call("settimeofday back",
	    settimeofday(&t0, (struct timezone *)0));

	delta.tv_sec = 0;
	delta.tv_usec = 400000L;
	call("adjtime", adjtime(&delta, (struct timeval *)0));
	delta.tv_usec = 0;
	/*
	 * What was left is not compared: upstream computes it as an int
	 * times mshz, which overflows (the port does it in a long).
	 */
	call("adjtime again", adjtime(&delta, &odelta));
	say("seconds left", odelta.tv_sec);

	signal(SIGALRM, onalrm);
	it.it_value.tv_sec = 10;
	it.it_value.tv_usec = 0;
	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 0;
	call("setitimer", setitimer(ITIMER_REAL, &it, (struct itimerval *)0));
	call("getitimer", getitimer(ITIMER_REAL, &got));
	yes("remaining", got.it_value.tv_sec >= 8 && got.it_value.tv_sec <= 10);
	call("alarm replaces it", alarm(0) >= 8);
	it.it_value.tv_sec = 0;
	it.it_value.tv_usec = 200000L;
	it.it_interval.tv_usec = 200000L;
	setitimer(ITIMER_REAL, &it, (struct itimerval *)0);
	while (alarms < 3)
		pause();
	say("repeats", (long)(alarms >= 3));
	it.it_value.tv_usec = 0;
	it.it_interval.tv_usec = 0;
	setitimer(ITIMER_REAL, &it, &got);
	say("interval was", (long)(got.it_interval.tv_usec > 100000L));
	getitimer(ITIMER_REAL, &got);
	say("off", got.it_value.tv_sec + got.it_value.tv_usec);

	signal(SIGVTALRM, onvtalrm);
	signal(SIGPROF, onprof);
	it.it_value.tv_usec = 100000L;
	it.it_interval.tv_usec = 100000L;
	call("virtual", setitimer(ITIMER_VIRTUAL, &it, (struct itimerval *)0));
	call("prof", setitimer(ITIMER_PROF, &it, (struct itimerval *)0));
	gettimeofday(&t0, (struct timezone *)0);
	do {
		for (i = 0; i < 10000; i++)
			;
		gettimeofday(&t1, (struct timezone *)0);
	} while ((valarms < 2 || palarms < 2) && t1.tv_sec - t0.tv_sec < 30);
	yes("virtual fires", valarms >= 2);
	yes("prof fires", palarms >= 2);
	it.it_value.tv_usec = 0;
	it.it_interval.tv_usec = 0;
	setitimer(ITIMER_VIRTUAL, &it, (struct itimerval *)0);
	setitimer(ITIMER_PROF, &it, (struct itimerval *)0);
	call("setitimer bad", setitimer(7, &it, (struct itimerval *)0));
	call("getitimer bad", getitimer(-1, &got));
	signal(SIGALRM, SIG_DFL);
	signal(SIGVTALRM, SIG_DFL);
	signal(SIGPROF, SIG_DFL);
	n = sleep(1);
}
