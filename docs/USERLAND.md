# The userland

What runs above the kernel: the headers, libc, the programs, and the root
file system they are put on. Everything here is 2.11BSD's (patch level
431), imported verbatim in a commit of its own and changed after, so
`git log -p` on any upstream file shows exactly what the port did to it.
This file says what was changed and why, by class.

## Where it comes from

| here | upstream | what |
|---|---|---|
| `include/` | the distribution's installed `/usr/include` (`file6.tar.gz`) | the headers programs include |
| `lib/libc/` | `lib/libc` | libc: `gen`, `stdio`, `stdlib`, `string`, the three `compat-*` directories, and `pdp/` for reference |
| `lib/libc/i286/` | (new) | the 286's part of libc, in place of `pdp/` |
| `bin/`, `sbin/`, `ucb/`, `usr.bin/`, `usr.sbin/`, `libexec/` | the same | the programs the port builds |
| `usr.lib/` | `usr.lib/libutil`, `liberrlst`, `libtermlib`, `libcurses`, `libom` | `login()` and `logwtmp()`; `sys_errlist[]` for mkerrlst; termcap, curses, and libm (`libom`) |
| `usr.bin/yacc`, `usr.bin/lex` | the same | built for the host, to make the sources of `expr`, `make` and `awk`; and for the 286, at `/usr/bin` |
| `etc/` | `etc` | `/etc`, adapted to the 286 |

`include/` is the installed headers and not the source tree's
`include/`, which in the reference tree is older than the rest of it: its
`syscall.h` is from 1994 and numbers the system calls differently from
the patch 431 kernel, and it has no `stdlib.h`, `unistd.h`, `limits.h` or
`errlst.h`, which 431's libc includes. The installed headers match the
kernel and libc.

Three programs are new to the port: `httpd`, a web server
([NETWORK.md](NETWORK.md)); `fetch` ([FETCH.md](FETCH.md)); and
`unzip` (`usr.bin/unzip`), whose deflate is in `inflate.c` and whose CRC is
in assembly. `make -C sys unziptest` checks `unzip` against the host's zlib,
there and then in the system.

A fourth, `dpak` (`usr.bin/dpak`), is the 2.11BSD package manager from
`davepl/pdpsrc`'s `bsd/dpak` (client 1.6), built with the port's compiler.
It keeps the catalog and receipts under `/usr/local/lib/dpak` and installs
packages under `/usr/local`, as on the PDP-11: it downloads from the mirror
in `/usr/local/etc/dpak.conf` (or a directory) with `net.c`, verifies the
signed catalog and every archive with its own SHA-256 and RSA-2048 in
`crypto.c`, reads package tars itself, and records each file's mode, size and
CRC. What the port changed is three conditionals: `client.c` takes
`<sys/dir.h>` and `net.c` its own 2.11BSD declarations (there is no
`<dirent.h>` or `<termcap.h>`) under `i286` as under `pdp11`, and
`crypto.c`'s `release_key` is not `const`, which 2.11BSD's C does not have.
The published catalog's packages are PDP-11 executables; the client installs
and verifies them, but they do not run here. `make -C sys dpaktest` builds a
catalog signed for the test and drives the client through it in the system,
with no network.

A fifth, `pdpfetch` (`usr.bin/pdpfetch`), is the system summary from
`davepl/pdpsrc`'s `bsd/pdpfetch` (1.0): `sysctl`, `statfs`/`getfsstat`,
`/VERSION` and the passwd entry, with the PDP-11's front panel as its ASCII
logo. Three values had to be made true for this machine: this kernel's
`KERN_OSRELEASE` is already `2.11BSD` (upstream appends `BSD` to a bare
release), `HW_MODEL` is the 286's CPU number rather than a PDP-11 model, and
a kernel built without `UCB_METER` reports `freemem` as zero, so when the
free count is unavailable it shows the total instead of claiming that all of
it is in use. The logo's panel names the 80286. `make -C sys test` runs it.

`user/Makefile` builds it all with the port's compiler (`cc/cc286`,
docs/TOOLCHAIN.md), and writes `user/proto.build`, from which
`tools/mkfs211.py` makes the root file system (`sys/Makefile`).

## libc's 286 part (`lib/libc/i286`)

What upstream has in PDP-11 assembly, written again:

- `csu/crt0.s`: the start. Sets `environ`, and `__progname` to the last
  component of `argv[0]`, at address 0 of the data segment as upstream
  keeps it (so no object is at the null pointer); calls `main`, then
  `exit`. The common epilogue `cret` (docs/ABI.md section 4) is here.
- `sys/`: the system call stubs, by docs/ABI.md section 8. `mksys.sh`
  writes the ones upstream generates with `SYSCALL(name, kind)`, from the
  same lists and `include/syscall.h`; the rest are written out: `cerror`
  (and `errno`, a common), `_exit`, `fork` and `vfork` (the 286's vfork is
  fork: every process has its own data segment), `pipe`, `brk` and
  `sbrk` (starting from `_end`, which `ld` defines), the exec family,
  `sigaction` with its trampoline, `sigreturn`, `ptrace`, `setlogin`.
- `gen/setjmp.s`: `setjmp`/`longjmp` and `_setjmp`/`_longjmp`, with the
  `jmp_buf` docs/ABI.md section 8 describes; `gen/alloca.s`; `gen/modf.c`,
  `modf` and `ldexp` for IEEE doubles.
- `stdio/doprnt.c`: printf's engine, in C (upstream's is
  `pdp/stdio/doprnt.s`): upstream's conversions, with `D O X U` the long
  forms (2.11BSD's `%X` is long hex), and the flags and `*` widths;
  floating point always, through `ecvt`, `fcvt` and, for `%g`, `gcvt`:
  as on the PDP-11, a half is `.5` and 300000 is `3.e+05` (with `#`,
  which the PDP-11 did not have, `%g` is C's).  `ktest` compares the
  conversions with the PDP-11's.

The `long` and floating-point helpers (`cc/lib286`) are members of
`libc.a`, as `pdp/crt` was.

## What the port changed in upstream's code, and why

**`#ifdef pdp11` that means 16 bits.** 2.11BSD's cc predefines `pdp11`,
and upstream code uses it for what is true of any machine with 16-bit
ints and a 64K data space: a buffer that fits (`tail`, `sort`), a
`printf` format for a 16-bit `ino_t` (`find`), `rand()`'s 15-bit result,
`ndbm`'s 512-byte directory blocks, `malloc`'s granule, `valloc`, the
long `getw`/`putw`. `cc286` predefines `i286`, and each such place says
`#if defined(pdp11) || defined(i286)`. Places where `pdp11` means the
PDP-11 itself (init's `autoconfig`, overlays, the PDP-11's word order)
are left alone.

**Networking** is configured (NETWORK.md). `syslog()` still takes its
`pdp11` path, as no `syslogd` is built: it writes to
`/usr/adm/messages`, or the console.

**No overlays, so no `struct xexec`.** `include/a.out.h`'s offsets
(`N_TXTOFF` and the rest) are sums of the header's sizes for the 286, and
`strings` uses `struct exec`.

**Word order.** A `long` is low word first on the 286 and high word first
on the PDP-11, so code that passes a long where an int is declared gets
the other word. On the PDP-11 that is a bug that works only when the high
word happens to be the right int: `dd`'s `number(BIG)`, where the high
word of 2147483647 is 32767. `dd`'s `BIG` is 32767 on the 286, which is
what the PDP-11 saw. A search of every source built for a long constant
over 32767 passed to a function found no other.

**The tty's control characters.** The earlier port had changed
`sys/h/ttychars.h` and `ttydefaults.h` to `CTRL(x) ((x)&037)`, for Smaller
C; upstream's `('x'&037)` is back, which the port's cpp (2.11BSD's)
expands, and which `stty` and the kernel's `tty_pty.c` rely on.

**`/etc`.** `rc` is upstream's without what the port does not have
(fsck at boot, quotas, routed, named and lpd, accounting, savecore,
cron), and it builds the password data base the first time it runs
(below). `rc.local` starts nothing; `fstab` names `hd0a`; `motd` says
what this is.

**A host's pointers in an int.**  `lex` runs on the build's host, whose
pointers are wider than its ints.  Its parser's values are made `long`
(`YYSTYPE`), the strings its tree kept in `left[]` and `right[]` are in
`cclp[]`, and `error()` and `warning()` declare their arguments.

**The compiler on the 286.**  `cpp`'s tables are the PDP-11's sizes
(`SBSIZE`): the host's 60000 leave no room for a stack.  `as` keeps what
grows with its source in temporary files.  Two habits of a host are wrong
there: `0xffff` and `0x8000` are negative `int`s, so beside a `long` they
need an `L`; and 2.11BSD's `tolower()` changes whatever it is given, not
only capitals.

**Fortran 77.**  The upstream f77 front end writes Ritchie's DMR
intermediate format, which the retargeted `c1` already reads.
`f77pass1` occupies four code segments (`user/f77pass1.recipe`); its
frame-pointer register, initialized-data syntax and long constants are
retargeted in `usr.bin/f77`.  `/usr/bin/f77` runs it on the 286 and
links with `libU77`, `libF77`, `libI77`, `libm` and `libc`.  The old
`fakcu.o` cleanup stub is not put in the port's libc: the real
`findiop.o` cleanup routine is now loaded when `exit()` or Fortran stdio
needs it, avoiding two definitions of `__cleanup` in a single link.

**csh** needs two code segments (docs/MEDIUM.md): `user/csh.recipe`
places its modules, and `tools/ldplace.py` makes such a recipe again when
the program outgrows it.  Its `_doprnt`, which upstream has in assembly
(`doprnt11.s`) to write through the shell's `putchar()`, is libc's C one
turned the same way (`bin/csh/doprnt286.c`).  It is built with `-DTELL
-DFILEC`, not `-DVFORK`: the 286's vfork is fork, and csh built for vfork
counts on the parent seeing what the child did.

**ex and vi** need two code segments too (`user/ex.recipe`).  They are
built as upstream builds them, with `mkstr`, run on the host, taking the
error messages into `/usr/share/misc/exstrings`; the options are
upstream's without `-DVFORK`.  `:preserve` saves the file in `/usr/preserve` and mails the user about it;
`ex -r` recovers it.

**cc and ld.**  `cc` is upstream's, running `as` and `ld` as the 286's
take their arguments: `ld -f aout`, libraries found by name in `/lib` and
`/usr/lib`, no `c2` (so `-O` does nothing), and `-T` and `-m` passed on.
`ld` reads an object's symbols, relocations and bytes as it wants them and
writes the output as it goes.  `/usr/include` and the libraries are on the
root (`tools/protodev.py`).

## The development tools

Upstream's, on the root where upstream installs them: `strip`, `size` and
`nm` in `/bin`; `ranlib`, `lorder`, `install`, `mkdep`, `m4`, `join`,
`fgrep` and `egrep` in `/usr/bin`; `xstr`, `mkstr`, `ctags` and `unifdef`
in `/usr/ucb`; `chown` in `/usr/sbin`; with `ar`, `make`, `yacc`, `lex`,
`cc`, `as`, `ld` and `f77`.

What the port changed, as 2.11BSD's read the PDP-11's files and the port
has its own objects and images (OBJECT.md), described by `include/b286.h`:

- `nm` lists an object's symbols, alone or in an archive, and an image's,
  such as `/unix`'s;
- `size` adds up an object's sections or an image's segments, and a 0431
  program's further code segments, as upstream's did overlays;
- `ranlib` writes its index of the globals the members define.  `ld` does
  not need it, and skips it;
- `strip` is upstream's unchanged: `ld`'s programs carry no symbols, so
  there is nothing for it to take from them, and it refuses objects;
- `cc` takes `-z`, which with `-i`, `-n`, `-s`, `-x` and `-X` it does
  nothing with.

The boot test runs each (`sys/test.script`); their answers have not been
compared with the PDP-11's.

## 2.11BSD's Makefiles

The system's `make` builds the programs from upstream's Makefiles, on a
tree such as `getsrc` unpacks.  What the port changed for that, each
change marked `286 port` in its file:

- **Code over 64K** (docs/MEDIUM.md): `csh`, `ex`, `ftp` and the large
  games link with the recipe the host uses (`user/*.recipe`) where
  upstream's had PDP-11 overlays, or one text segment.  `ld` takes a
  module's last name in a recipe for an object built where its source is,
  and the system's `cc -mm` assembles with `as -m`, as `cc286 -M` (its
  `-M` is upstream's, for dependencies).  The libraries are named as the
  recipes name them, `-ltermcap`.
- `csh` takes `doprnt286.c` for the PDP-11's assembly.
- `csh`, `make`, `fsck`, `ex` and `monop` leave strings in their objects
  rather than running `xstr`; this is the host build's layout too, so both
  builds produce the same executable.
- `netstat` has no IMP or XNS; `adventure` is not run to save itself;
  `phantasia` is not told it is on a PDP-11; `xinstall` finds `ls`'s
  source beside it.
- `touch` exits with 0: it fell off the end of `main`, and `make` took
  what was left in `ax` for a failure.  Other programs that do so may
  show up the same way.
- `/usr/lib/libtermlib.a`, upstream's other name for `libtermcap`, and
  `<machine/trap.h>`, which dependency lists name.
- `ld` on the system kept offsets within an object file in 16 bits, and
  failed on objects over 64K.

The libraries build there too: `cd /usr/src/.../lib/libc; make`, and the
same in each of `usr.lib`'s.  `lib/libc/i286/Makefile` and
`i286/csu/Makefile` are the port's, in the place of the PDP-11's; the
others lost their profiled libraries and `ld -r`, which the port has not,
`libc`'s also `ns`, the monitor and the order `ar ma` gave it, and
`libln`'s `reject.o`, which does not compile alone.

`make -C sys maketest` checks the upstream Makefiles on the 286 and compares
each executable byte for byte with the host-built copy on the root.  It also
compares every library member.  The host build compiles from each source's
directory, both to match those Makefiles' working directory and to keep a
machine's absolute checkout path out of `__FILE__`.

## The root file system

`user/proto` lists it: the directories, `/dev`, `/etc`, every program, and
a few files the programs expect to find (`/var/run/utmp`,
`/usr/adm/wtmp`, `lastlog`, `messages`). Owners and modes are upstream's
install's: programs owned by bin; login, passwd, chpass (also `chfn` and
`chsh`) and su setuid root.

Accounts are kept as 2.11BSD keeps them: `vipw` adds or removes one (see
upstream's `adduser(8)` for the steps), `passwd` sets its password, and
only root and the members of group `wheel` may `su` to root. `root` ships
with no password. Two of upstream's sources needed changes: `passwd`
declares `random()`, whose `long` the 286 otherwise reads half of, which
made salts a password file cannot hold; and `chpass` writes years after
1999 correctly and no longer moves a date a day later each time it saves.

Two files 2.11BSD makes by running a program cannot be made that way,
because the root is made on the host before anything runs:

- **`/etc/syserrlst`**, the error messages, which `strerror` and `perror`
  read rather than keeping them in every program's data. `tools/mkerrlst.py`
  writes it as `mkerrlst(1)` would on the 286, from liberrlst's
  `sys_errlist[]`; the boot test runs the real `mkerrlst` and compares.
- **The password data base**, `/etc/passwd.dir` and `.pag`, which
  `getpwnam` needs: without it libc reads `master.passwd` directly but
  still takes the password field for an offset into it, so every
  password is wrong. `/etc/rc` builds it with `mkpasswd` the first time
  the system goes multi-user, as `vipw` does.

## The terminal

`libtermcap` and `libcurses` are upstream's (`usr.lib/libtermlib`,
`libcurses`), unchanged, as is `more`.  The terminals' descriptions are
`share/termcap/termcap.src` as it is, at `/usr/share/misc/termcap` with
`/etc/termcap` linked to it (upstream's install only moves the common
ones to the front, with `ex`).  The console is a VT100 on the screen
(`docs/CONSOLE.md`), or whatever terminal reads the serial line;
`/etc/ttys` says `vt100`, which login puts in `TERM`.
In single-user, say `TERM=vt100; export TERM`.  `/bin/cursestest`
(`user/cursestest.c`) is the boot test's check.

## Looking into the kernel

`ps` and `dmesg` read the kernel's memory by symbol; `w` (and `uptime`,
a link to it) reads processes' own pages.  All are setgid kmem.

- The running kernel is on the root as `/unix`, put there by the build,
  so it is the one booted.  Its symbols are at the end of the image
  (OBJECT.md section 4); `nlist(3)` reads those or an `a.out`'s, through
  `lib/libc/i286/gen/symtab286.c`.
- `ps` names ttys from `/var/run/psdatabase`, which `/etc/rc` makes with
  `ps -U`, as upstream's does.  Without it, as in a first single-user
  boot, `ps` shows a process's tty as unknown and lists little: say
  `ps -U` once.
- The kernel's data segment is not at physical address 0, so `dmesg`
  reads the message buffer's structure from `/dev/kmem` and the buffer
  from `/dev/mem`.

## The disks

| device | block | raw | what |
|---|---|---|---|
| `hd0a` | 1,0 | `rhd0a` 3,0 | the root, 100MB |
| `hd0b` | 1,1 | `rhd0b` 3,1 | swap, 4MB (nothing swaps yet) |
| `hd0c` | 1,2 | `rhd0c` 3,2 | the whole 120MB disk |
| `hd0d` | 1,3 | `rhd0d` 3,3 | 16MB for another file system (`newfs hd0d; mount /dev/hd0d /mnt`) |
| `fd0a`, `fd1a` | 0,0 0,8 | `rfd0a`, `rfd1a` 4,0 4,8 | a 1.44MB floppy; fd0 holds the kernel's boot image |

The IDE disk's partitions come from its 2.11BSD disk label, in sector 1
(`sys/h/disklabel.h`), which `tools/disklabel.py` writes from the host
(`sys/Makefile` has the layout); a disk with none is one partition, `a`,
and so has no swap, which the kernel insists on.  The `DIOCGDINFO`,
`DIOCSDINFO` and `DIOCWDINFO` ioctls read and rewrite it.  A raw
transfer is whole sectors.

The other character devices are the console (0,0), `mem`, `kmem` and
`null` (1,0 to 1,2), `tty` (2,0), the kernel's logs `klog`, `errlog` and
`acctlog` (5,0 to 5,2; process accounting records are read from the
last), and `/dev/fd/0` to `/dev/fd/29` with `stdin`, `stdout` and
`stderr` (6,n).

## The process's memory, and the Bourne shell

Core is given out in whole 4K units (`machine/machparam.h`).  The 286
needs no such thing; QEMU does, as it runs a program many times slower
when its data shares a 4K page with code it has translated.  Before, one
build of `csh` took more than four minutes where it takes five seconds,
depending on where in core the passes happened to land.

A 286 process has all of its 64K data segment from its first exec (the
stack is at the top of it, docs/ABI.md section 1), and QEMU does not
enforce segment limits, so a program can write above its break and
nothing faults. The Bourne shell does that deliberately: it grows its
stack area past the break and counted on the PDP-11's memory fault to
make it call `sbrk` (`bin/sh/fault.c`). For it to work, the kernel treats
what is above the break as the process's own: exec clears the whole
segment, `sbrk` does not clear what it adds, and `fork` copies the whole
segment (`sys/sys/kern_mman.c`, `sys/ia16/vm286.c`).

## The games

2.11BSD's `games/` is on the root at `/usr/games`, built from source by
`user/games.mk`; `user/proto.games` gives the files the owners and modes
upstream's Makefiles install them with.  Not built: `games/pdp` (`bj`,
`factor`, `moo`, `primes`, `ttt`, `chess` and `zork`, PDP-11 assembly;
`factor` and `primes` are the C ones).  `hunt`, which needs the network,
is built with the network's programs (NETWORK.md).  The assembly games are
not to be ported: decided, not left for later.

Each game was started on the 286, and many played a little.  None has been
played through.

- **Data.**  `fortunes.dat` and `cards.pck` hold longs, so the PDP-11's do
  not serve: `tools/gamedata.py` writes them as `strfile` and `initdeck`
  would here.  `battle_strings` comes from battlestar's `mkstr` (the same
  bytes as the distribution's) and warp's maps from its `sm`.  The rest is
  the source tree's, or imported from the distribution's `/usr`
  (`games/lib`, `share/dict/words`).
- **Large programs.**  `battlestar`, `hack`, `phantasia`, `rogue`,
  `sail`, `trek` and `warp` have several code segments, with recipes in
  `user/games/`.  `ld` spools its generated cross-segment stubs to a
  temporary file, so even `hack`'s 509 thunks fit its 64K data space.
- **adventure** upstream runs once at build time to save itself with its
  data read in.  Here it reads `glorkz` at each start.
- **phantasia**'s data files are made by its `setfiles`, which `/etc/rc`
  runs on the first multi-user boot.
- **rogue** wants a login name (`getlogin`), so it refuses the
  single-user shell.
- **Owners.**  `/usr/games/lib` belongs to daemon, whom the setuid games
  run as, so that rogue can make its score lock there.  Upstream's `dm`
  is not used.
- **`#ifdef pdp11` that means 16 bits** now also says `i286` in the games,
  as in libc.
- **`long` as `int`.**  An undeclared function returning `long` gives the
  286 the low word, where the PDP-11 gave the high.  `random()` is never
  negative in its high word and may be in its low, which made canfield
  shuffle outside its deck; it is declared where used.  canfield and
  cfscores also passed an `int` offset to `lseek` and printed longs with
  `%d`.
- **A game's own `start()`** collided with crt0's `_start`, which is C's
  name for it.  crt0's entry is now `start`, which `ld` takes by default
  for `-f aout`.

## What 2.11BSD does that may surprise

- `umount` of a named file system exits 1 when it succeeds: upstream's
  `main()` takes `umountfs()`'s 0 for failure.
- Booted with no flags, init comes up single-user. Control-D (end of
  file) goes multi-user; `exit` does not end an interactive shell, here
  or on the PDP-11. Before the single-user prompt, init says `Press ^D
  to enter multiuser mode.`, which upstream's does not.
- 2.11BSD's `tr` has no `\n`: say `\012`. Its `date` has no `+format`.
- The console line is 8 bits with no parity; getty writes even parity
  for the terminals of its day, and the console driver drops the eighth
  bit unless the tty is in 8-bit mode (`LITOUT` or `PASS8`).
