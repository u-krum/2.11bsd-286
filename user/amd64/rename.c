/* rename(2) wrapper, kept out of libc.o: bin/sh's io.c defines its
 * own rename() (fd dup helper) with the same symbol. mv links this. */
#include <sys/types.h>
#include <sys/stat.h>

extern long __syscall6(long, long, long, long, long, long, long);
extern int errno;

int rename(const char *oldp, const char *newp)
{
	long r = __syscall6(128, (long)oldp, (long)newp, 0, 0, 0, 0);
	if (r < 0 && r >= -4095) {
		errno = (int)-r;
		return (-1);
	}
	return (0);
}
