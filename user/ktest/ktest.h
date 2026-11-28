#include <sys/param.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <stdio.h>
#include <signal.h>
#include <errno.h>

extern	int errno;
extern	char *dir;
long	fsize(), lseek(), time(), gethostid();
