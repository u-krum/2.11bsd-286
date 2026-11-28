/* files.c - modes, owners, times, flags, links, names, file systems. */

#include "ktest.h"
#include <sys/mount.h>

files()
{
	struct stat st;
	struct timeval tv[2];
	struct statfs fs, all[4];
	char buf[64];
	register int fd, n;

	part("files");
	say("umask", (long)umask(027));
	mkfile("a", "0123456789");
	stat("a", &st);
	say("mode", (long)(st.st_mode & 07777));
	umask(022);
	call("chmod", chmod("a", 0600));
	stat("a", &st);
	say("mode", (long)(st.st_mode & 07777));
	call("chown", chown("a", 7, 3));
	stat("a", &st);
	say("uid", (long)st.st_uid);
	say("gid", (long)st.st_gid);
	call("chown -1", chown("a", -1, 0));
	stat("a", &st);
	say("uid", (long)st.st_uid);
	say("gid", (long)st.st_gid);

	tv[0].tv_sec = 100000L;
	tv[0].tv_usec = 0;
	tv[1].tv_sec = 200000L;
	tv[1].tv_usec = 0;
	call("utimes", utimes("a", tv));
	stat("a", &st);
	say("atime", (long)st.st_atime);
	say("mtime", (long)st.st_mtime);

	call("truncate", truncate("a", 4L));
	say("size", fsize("a"));
	call("truncate longer", truncate("a", 5000L));
	say("size", fsize("a"));
	fd = open("a", O_RDWR);
	lseek(fd, 4998L, 0);
	buf[0] = buf[1] = 'x';
	call("read the hole", read(fd, buf, sizeof (buf)));
	say("zeros", (long)(buf[0] + buf[1]));
	call("ftruncate", ftruncate(fd, 2L));
	say("size", fsize("a"));
	call("fsync", fsync(fd));
	call("fchmod", fchmod(fd, 0640));
	call("fchown", fchown(fd, 0, 0));
	fstat(fd, &st);
	say("mode", (long)(st.st_mode & 07777));
	close(fd);

	call("chflags immutable", chflags("a", UF_IMMUTABLE));
	call("open immutable", open("a", O_WRONLY));
	call("unlink immutable", unlink("a"));
	call("chmod immutable", chmod("a", 0666));
	call("chflags append", chflags("a", UF_APPEND));
	call("open append for write", open("a", O_WRONLY));
	fd = ok("open appending", open("a", O_WRONLY | O_APPEND));
	call("write", write(fd, "zz", 2));
	close(fd);
	say("size", fsize("a"));
	call("chflags none", chflags("a", 0));
	stat("a", &st);
	say("flags", (long)st.st_flags);

	call("link", link("a", "b"));
	stat("b", &st);
	say("nlink", (long)st.st_nlink);
	call("link over", link("a", "b"));
	call("symlink", symlink("a", "s"));
	n = call("readlink", readlink("s", buf, sizeof (buf)));
	if (n > 0)
		printf("target %.*s\n", n, buf);
	lstat("s", &st);
	yes("lstat sees the link", (st.st_mode & S_IFMT) == S_IFLNK);
	say("through it", fsize("s"));
	call("readlink of a file", readlink("a", buf, sizeof (buf)));
	call("unlink", unlink("a"));
	say("other name", fsize("b"));
	say("dangling", fsize("s"));

	call("mkdir", mkdir("d", 0755));
	call("mkdir again", mkdir("d", 0755));
	mkfile("d/f", "f");
	call("rmdir not empty", rmdir("d"));
	call("unlink a directory", rmdir("b"));
	mkfile("c", "ccc");
	call("rename over a file", rename("c", "b"));
	say("size", fsize("b"));
	say("old", fsize("c"));
	call("rename a directory", rename("d", "e"));
	say("moved", fsize("e/f"));
	call("rename into itself", rename("e", "e/g"));
	call("rename missing", rename("nothing", "x"));
	call("mkdir", mkdir("e/sub", 0755));
	stat("e", &st);
	say("directory nlink", (long)st.st_nlink);
	call("access", access("b", R_OK | W_OK));
	call("access x", access("b", X_OK));
	call("mknod", mknod("null", S_IFCHR | 0666, makedev(1, 2)));
	fd = ok("open it", open("null", O_RDWR));
	call("read null", read(fd, buf, sizeof (buf)));
	call("write null", write(fd, buf, sizeof (buf)));
	close(fd);

	n = statfs("/tmp", &fs);
	call("statfs", n);
	yes("blocks", fs.f_blocks > 0 && fs.f_bfree <= fs.f_blocks);
	yes("files", fs.f_files > 0 && fs.f_ffree <= fs.f_files);
	printf("mounted on %s\n", fs.f_mntonname);
	n = getfsstat(all, sizeof (all), MNT_NOWAIT);
	yes("getfsstat", n >= 1);
	call("statfs missing", statfs("nothing", &fs));
	call("umount a directory", umount("e"));

	unlink("e/f");
	rmdir("e/sub");
	rmdir("e");
	unlink("null");
	unlink("s");
	unlink("b");
}
