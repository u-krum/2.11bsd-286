/*
 * 286: _doprnt() for csh, whose own printf (printf.c) writes through the
 * shell's putchar() and not stdio: upstream's is doprnt11.s, PDP-11
 * assembly, "a special version of doprnt for csh".  This is libc's engine
 * (lib/libc/i286/stdio/doprnt.c) with its output turned the same way.  The
 * iop that printf() passes is 0 and is not used.
 */
#include <stdio.h>

#undef	putc
#undef	putchar
#define	putc(c, f)	putchar(c)

#include "../../lib/libc/i286/stdio/doprnt.c"
