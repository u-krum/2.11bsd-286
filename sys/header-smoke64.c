/*
 * LP64 layout checks for the amd64 port (docs/AMD64.md).
 *
 * The i286 counterpart (header-smoke.c) is a target program because
 * the Ritchie c0 cannot sizeof(struct) in an array bound. Host
 * x86_64-elf-gcc/clang can, so these are _Static_asserts evaluated at
 * compile time: build with
 *	x86_64-elf-gcc -DKERNEL -D__amd64__ -I<sys-include> -c
 * and a wrong offset fails the build. Every constant below is the
 * i286 on-disk layout as tools/mkfs211.py and tools/disklabel.py
 * write it; tools/checkfs64.py reads a real mkfs211 image by the
 * same numbers.
 */
#include <sys/param.h>
#include <sys/types.h>
#include <sys/fs.h>
#include <sys/inode.h>
#include <sys/disklabel.h>
#include <sys/stat.h>
#include <sys/buf.h>

/* --- scalar widths (LP64) --- */
_Static_assert(sizeof(long) == 8, "LP64 long");
_Static_assert(sizeof(int) == 4, "int 32");
_Static_assert(sizeof(void *) == 8, "pointer 64");
_Static_assert(sizeof(u32) == 4 && sizeof(s32) == 4, "fixed 32-bit");
_Static_assert(sizeof(daddr_t) == 4, "daddr_t is the on-disk s32 block width (iget copies)");
_Static_assert(sizeof(size_t) == 8, "size_t LP64");
_Static_assert(sizeof(memaddr) == 8, "memaddr is a page frame number");
_Static_assert(sizeof(dev_t) == 4, "dev_t int");
_Static_assert(sizeof(label_t) == 64, "label_t: 8 unsigned longs");

/* --- machine params --- */
_Static_assert(NBPG == 4096 && PGSHIFT == 12, "click is the 4K page");
_Static_assert(ctob(3) == 12288, "ctob");
_Static_assert(btoc(4097) == 2, "btoc");
_Static_assert(ctod(1) == 8, "ctod: page to 512B blocks");
_Static_assert(DEV_BSIZE == 1024, "1K filesystem blocks unchanged");
_Static_assert(INT_MAX == 2147483647, "INT_MAX LP64");
_Static_assert(LONG_MAX == 9223372036854775807L, "LONG_MAX LP64");

/* --- dinode: 64 bytes, mkfs211 "<HHHHI" + 7I + pad + times --- */
_Static_assert(sizeof(struct dinode) == 64, "dinode size");
_Static_assert(offsetof(struct dinode, di_icom1.ic_mode) == 0, "di_mode");
_Static_assert(offsetof(struct dinode, di_icom1.ic_size) == 8, "di_size");
_Static_assert(offsetof(struct dinode, di_addr[0]) == 12, "di_addr");
_Static_assert(offsetof(struct dinode, di_addr[6]) == 36, "di_addr[6]");
_Static_assert(offsetof(struct dinode, di_reserved[0]) == 40, "di_reserved");
_Static_assert(offsetof(struct dinode, di_flags) == 50, "di_flags");
_Static_assert(offsetof(struct dinode, di_icom2.ic_atime) == 52, "di_atime");
_Static_assert(offsetof(struct dinode, di_icom2.ic_ctime) == 60, "di_ctime");
_Static_assert(INOPB == 16, "inodes per block");
_Static_assert(NINDIR == 256, "256 indirects per 1K block");

/* --- superblock: 446 bytes, mkfs211 "<HIh" + 50I + ... --- */
_Static_assert(sizeof(struct fs) == 446, "fs size");
_Static_assert(offsetof(struct fs, fs_isize) == 0, "fs_isize");
_Static_assert(offsetof(struct fs, fs_fsize) == 2, "fs_fsize");
_Static_assert(offsetof(struct fs, fs_nfree) == 6, "fs_nfree");
_Static_assert(offsetof(struct fs, fs_free[0]) == 8, "fs_free");
_Static_assert(offsetof(struct fs, fs_ninode) == 208, "fs_ninode");
_Static_assert(offsetof(struct fs, fs_inode[0]) == 210, "fs_inode");
_Static_assert(offsetof(struct fs, fs_flock) == 410, "fs_flock");
_Static_assert(offsetof(struct fs, fs_time) == 414, "fs_time");
_Static_assert(offsetof(struct fs, fs_tfree) == 418, "fs_tfree");
_Static_assert(offsetof(struct fs, fs_tinode) == 422, "fs_tinode");
_Static_assert(offsetof(struct fs, fs_fsmnt[0]) == 428, "fs_fsmnt");
_Static_assert(offsetof(struct fs, fs_lasti) == 440, "fs_lasti");
_Static_assert(offsetof(struct fs, fs_flags) == 444, "fs_flags");
_Static_assert(sizeof(struct fblk) == 202, "fblk size");
_Static_assert(offsetof(struct fblk, df_free[0]) == 2, "df_free");

/* --- disklabel: 216 bytes, tools/disklabel.py HEAD/PART --- */
_Static_assert(sizeof(struct disklabel) == 216, "disklabel size");
_Static_assert(sizeof(struct partition) == 12, "partition size");
_Static_assert(offsetof(struct disklabel, d_magic) == 0, "d_magic");
_Static_assert(offsetof(struct disklabel, d_secperunit) == 48, "d_secperunit");
_Static_assert(offsetof(struct disklabel, d_drivedata[0]) == 68, "d_drivedata");
_Static_assert(offsetof(struct disklabel, d_magic2) == 108, "d_magic2");
_Static_assert(offsetof(struct disklabel, d_checksum) == 112, "d_checksum");
_Static_assert(offsetof(struct disklabel, d_npartitions) == 114, "d_npartitions");
_Static_assert(offsetof(struct disklabel, d_partitions[0]) == 120, "d_partitions");
_Static_assert(offsetof(struct partition, p_size) == 0, "p_size");
_Static_assert(offsetof(struct partition, p_offset) == 4, "p_offset");
_Static_assert(offsetof(struct partition, p_fsize) == 8, "p_fsize");

/* --- stat stays a 32-bit layout on amd64 --- */
_Static_assert(offsetof(struct stat, st_dev) == 0, "st_dev");
_Static_assert(offsetof(struct stat, st_size) == 20, "st_size");
_Static_assert(offsetof(struct stat, st_atime) == 24, "st_atime");
_Static_assert(sizeof(struct stat) == 64, "stat size kept");

/* --- buf: in-core only; transfer counts widened, b_phys 64-bit --- */
_Static_assert(sizeof(((struct buf *)0)->b_phys) == 8, "b_phys phys addr width");

int header_smoke64_dummy;	/* this file is compile-time asserts only */
