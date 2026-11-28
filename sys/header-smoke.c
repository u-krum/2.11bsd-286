/*
 * ABI/layout checks for the ported 2.11BSD headers.  The 2.11BSD c0 does
 * not accept sizeof(struct type) in a K&R array dimension, so these are
 * target constants evaluated by a tiny 286 program rather than pretending
 * this compiler implements a modern static assert.
 */
#include <sys/param.h>
#include <sys/user.h>
#include <sys/proc.h>
#include <sys/buf.h>
#include <sys/map.h>
#include <sys/systm.h>
#include <sys/inode.h>
#include <sys/fs.h>
#include <sys/ioctl.h>
#include <sys/disklabel.h>
#include <sys/wait.h>
#include <sys/file.h>
#include <machine/seg.h>

#define CHECK(cond) if (!(cond)) return 1

int
main()
{
	union wait w;

	CHECK(ENDIAN == LITTLE);
	CHECK(NBPG == 512);
	CHECK(sizeof(long) == 4);
	CHECK(sizeof(daddr_t) == 4);
	CHECK(sizeof(off_t) == 4);
	CHECK(sizeof(time_t) == 4);
	CHECK(DEV_BSIZE == 1024);
	CHECK(sizeof(struct dinode) == 64);
	CHECK(INOPB * sizeof(struct dinode) == DEV_BSIZE);
	CHECK(NINDIR == 256);
	CHECK(sizeof(struct fs) <= SBSIZE);
	CHECK(ctob(3) == 192);
	CHECK(btoc(65) == 2);
	CHECK(ctod(9) == 2);
	CHECK(CKILL == 025);
	CHECK(CEOF == 004);
	CHECK(CINTR == 003);
	CHECK(TIOCGETP == (('t' << 8) | 8));
	CHECK(DIOCGDINFO == (('d' << 8) | 101));
	/* the disk label as tools/disklabel.py writes it */
	CHECK(sizeof(struct disklabel) == 216);
	CHECK(sizeof(struct partition) == 12);
	CHECK((char *)&((struct disklabel *)0)->d_secperunit == (char *)48);
	CHECK((char *)&((struct disklabel *)0)->d_magic2 == (char *)108);
	CHECK((char *)&((struct disklabel *)0)->d_npartitions == (char *)114);
	CHECK((char *)&((struct disklabel *)0)->d_partitions[0] ==
	    (char *)120);
	CHECK(sizeof(label_t) == 22);
	CHECK(sizeof(struct segd) == 8);
	CHECK(sizeof(struct fps) == 100);
	CHECK(sizeof(struct sigcontext) == 30);
	CHECK(sizeof(union wait) == sizeof(int));
	CHECK(FREAD == 1 && FWRITE == 2);
	CHECK(FFLAGS(O_RDONLY) == FREAD);
	CHECK(FFLAGS(O_WRONLY) == FWRITE);
	CHECK(FFLAGS(O_RDWR) == (FREAD|FWRITE));
	CHECK(O_NONBLOCK == FNDELAY && FNONBLOCK == FNDELAY);
	CHECK(FREAD + FWRITE + FNDELAY + FAPPEND + FSHLOCK + FEXLOCK +
	    FASYNC + FFSYNC + FCREAT + FTRUNC + FEXCL + FMARK + FDEFER ==
	    0x3eff);
	CHECK(RO == 02 && RW == 06);
	w.w_status = (36 << 8);
	CHECK(WIFEXITED(w) && WEXITSTATUS(w) == 36);
	return 0;
}
