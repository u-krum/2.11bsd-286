# 2.11BSD for the 80286

A port of 2.11BSD, the last Unix for the PDP-11, to the Intel 80286 in
protected mode. The port is built with 2.11BSD's own C compiler, Dennis
Ritchie's, retargeted from the PDP-11 to the 286. That way the system can
eventually build itself on the 286, and the compiler stays the one
2.11BSD's sources were written for.

## How the work is checked

Every step is checked against something that already works, rather than
against what it is expected to do:

- **The real PDP-11 is the oracle.** A stock 2.11BSD runs in SIMH
  (`tools/pdp11`). Each compiler pass was first built on the host still
  targeting the PDP-11, and its output was compared byte for byte with
  that of the same pass running on the PDP-11. Only then was it
  retargeted. The 286 test programs print what they printed on the
  PDP-11, and that output is their expected result.
- **Upstream code is imported verbatim, then changed.** c0, c1 and cpp
  each arrive in a commit of their own that is exactly 2.11BSD's source,
  so every later change is a diff against upstream.
- **The port's own tools are checked against existing ones.** `as`
  against nasm, `ld` against GNU ld, and the floating-point library
  against the host's IEEE arithmetic.

## State

| part | where | state |
|---|---|---|
| `cpp` | `cc/cpp` | 2.11BSD's preprocessor, built on the host; output matches the PDP-11's |
| `c0` | `cc/c0` | 2.11BSD's first pass, retargeted to the 286 |
| `c1` | `cc/c1` | 2.11BSD's code generator, retargeted: every operator on `char` to `double`, structures, bit-fields; the 2.11BSD kernel's own sources compile |
| `as` | `cc/as` | the port's assembler: the nasm subset c1 writes, out to a BSD286 object |
| `ld` | `cc/ld` | the port's linker: one code segment and a 0411 executable for programs; several code segments for the kernel, with generated stubs between them |
| runtime | `cc/lib286` | `long` multiply and divide, and IEEE floating point in software |
| kernel | `sys` | boots in QEMU from its own root file system to 2.11BSD's init, single-user and multi-user |
| libc | `lib/libc` | upstream's, with the 286's startup, system call stubs, `setjmp`, `printf` engine and float helpers in `lib/libc/i286` |
| userland | `bin`, `sbin`, `ucb`, `usr.bin`, `usr.sbin`, `libexec`, `etc` | upstream's: the Bourne shell, init, getty and login, and some 60 commands (ls, cp, ed, sed, grep, sort, tar, find, fsck, ...); `user/` builds them and the root file system |
| networking | `sys/net`, `sys/netinet` | 2.11BSD's TCP/IP over loopback and an NE2000, with its programs (`docs/NETWORK.md`) |
| HTTPS | `usr.bin/fetch` | `fetch`, new to the port: copies files over TLS 1.3 and HTTP, **without authenticating the server** (`docs/FETCH.md`) |
| zip | `usr.bin/unzip` | `unzip`, new to the port: lists, tests and extracts zip archives (`usr.bin/unzip/unzip.1`) |
| self-hosting | `tools/selfbuild.sh` | the 286 fetches this tree from GitHub (`getsrc`), and builds the toolchain, build helpers, libraries and userland with 2.11BSD's Makefiles; the resulting programs match the host's. The kernel is not yet built there ([below](#building-on-the-286)) |

The kernel work builds on an earlier attempt, the separate repository
checked out at `old-bsd-port/` (it is not part of this one). It has a
working boot path and machine layer, and part of the 2.11BSD kernel, all
compiled with Smaller C. Its `docs/PORT.md` is the design reference for
the kernel: the 64K code segment, 32-bit arithmetic, user mode, and the
order the kernel has to be ported in.

## Building and testing

The tools are host-built K&R C, so the 286 can later build them itself.
On macOS with Homebrew:

```sh
brew install nasm qemu x86_64-elf-binutils open-simh
make -C cc          # cpp, c0, c1, as, ld
make -C cc test     # every test
make -C sys test    # build the kernel, libc, the userland and a root disk,
                    # and boot it through a scripted session
make -C sys test-8086
                    # build the real-mode 8086 kernel and its root, the
                    # same userland built for the 8086, and boot it through
                    # single-user, rc, a login and halt
make -C sys test-8086-full
                    # test's whole session on the 8086, less its cctest
                    # and network steps (a few minutes)
make -C sys CPU=8086 run
                    # boot the 8086 build for use (run-serial, vgatest
                    # and the rest take CPU=8086 too)
make -C sys nettest # boot it with a network card and test that
make -C sys unziptest # unzip(1) on the host and in the system
make -C sys fetchtest # fetch(1) copies files from GitHub: needs the Internet
make -C sys selftest  # the system fetches this tree and builds from it
make -C sys maketest  # the system builds and compares the programs and
                    # libraries with 2.11BSD's Makefiles
make -C sys vttest  # the console's VT100 emulator, on the host
make -C sys vgatest # boot it to its screen and keyboard and test those
make -C sys run     # boot it, its console the VGA screen in QEMU's window
make -C sys run QDISPLAY=curses   # that screen on this terminal
make -C sys run-serial  # its console on this terminal, by the serial port
make -C sys install-kernel  # put the new kernel on the disk as /unix
```

The console is the PC's own: a VT100 on the VGA's 80 by 25 text screen,
and the keyboard ([`docs/CONSOLE.md`](docs/CONSOLE.md)). The boot floppy
can ask for the first serial port instead, which is what the scripted
tests do.

`make -C sys run` comes up single-user, as 2.11BSD does when booted with
no flags: a root shell on the console. Control-D there runs `/etc/rc` and
goes multi-user, to getty's `login:`; root has no password. `halt` syncs
the disk and ends QEMU; so does closing QEMU's window (with `run-serial`,
Ctrl-A x), without the sync. The disk,
`sys/build/hd.raw`, 120MB, keeps what is written to it (`make run` gives it a
disk label if it has none); `make -C sys disk` starts it again from the
built root.

The system boots the kernel just built, but the disk keeps its own
`/unix`, by whose symbols `ps`, `w`, `netstat` and `dmesg` read the kernel.
After the kernel changes, `run` warns that they differ, and they fail (`ps:
not enough memory for saving info`) until, with the system halted, `make -C
sys install-kernel` puts the new one there; the rest of the disk is kept.

`make -C cc test` runs:

- cpp against the PDP-11's;
- `as` against nasm, and `ld` against GNU ld;
- c0's constant folding;
- every floating-point helper against the host's IEEE arithmetic;
- the 286 test programs in QEMU, built once through nasm and GNU ld and
  once through the port's own `as` and `ld`, each time compared with what
  the PDP-11 printed: ten written by hand, and some 38,000 generated
  cases (`cc/tests286/genops.py`) covering every operator, type and
  operand shape c1 has a code table for.

`make -C sys test` boots the system and drives its console from
`sys/test.script`: the kernel's own test programs (one of them,
`user/ktest`, compared line for line with the PDP-11), the shell, files,
filters, the editor, tar and find, an fsck of the root afterwards, an
interrupt from the keyboard, then multi-user, a login, and halt. Every
answer the script waits for must come.

## The 8086

`CPU=8086` is a separate real-mode build. It keeps the generic 2.11BSD
kernel and the existing 16-bit object format, but uses 8086-only code,
real-mode IVT interrupts, paragraph-based process segments and a real-mode
boot loader. The root is the 286's userland (`user/proto`), built again
for the 8086 into `user/build8086`; it comes up single-user, Control-D
runs `/etc/rc` (`sys/ia16/rc8086`) and goes multi-user to getty's
`login:`. Real mode has no privilege or hardware bounds checks.

The own assembler's `-8` mode rejects 80186/286 instructions and expands
immediate pushes and shifts which the C compiler emits. The linker generates
8086-valid cross-segment stubs and packs the kernel's segments into fixed
physical paragraphs. QEMU does not provide an actual 8086 CPU model, so the
scripted boot uses 1MB real mode while the assembler and final link provide
the instruction-level 8086 check.

Every process has a 64K data segment, and 640K holds the kernel and only
a few of those, so the 8086 kernel swaps, as 2.11BSD does on the PDP-11,
to swap partition `b` (`sys/sys/vm_swap.c`): when core runs short another
process is swapped out, and when no 64K piece can be made for a fork's
child the child is made on swap for `sched()` to bring in. A process's
data segment and u area come back wherever there is room. A text cannot
move, since `setjmp()` and the cross-segment frames of a program of several
code segments keep a code segment's paragraph in the data segment: it goes
out when the last of its users in core does, and comes back to the same
core, which data may borrow meanwhile and is swapped out of to let it back
(`sys/sys/vm_text.c`). Data segments, u areas and buffers are taken by the
click from the top of core, and texts from the bottom in whole 4K units
(`sys/sys/subr_rmap.c`; the 4K is for QEMU, which slows badly when data
shares a page with code). Each code segment of a program of several is in
core of its own, where it fits: the stubs between them find one another's
paragraphs in a table the kernel writes into the data segment at exec (its
offset is the 0431 header's `max_ovl`), so no piece bigger than 64K is
ever needed.

What the 8086 does not have:

- the network: the kernel boots with it off, so `rc8086` starts no
  netstart, syslogd, inetd, rwhod or httpd (`/etc/rc.local`); the programs
  are on the root;
- `hack`: its link recipe balances its three code segments to the byte for
  the 286's thunks, and the 8086's longer ones push two past 64K;
- the cctest files: they are the 286 compiler's expected output, which
  the 8086's `cc` (8086 code, `as -8`) does not write. The compiler itself
  is on the root (self-hosting is not a goal of this build).

The tests that need the PDP-11 (cpp's, and regenerating
`cc/tests286/expect`) need the reference system set up as
[`tools/pdp11/README.md`](tools/pdp11/README.md) describes. It is about a
minute's work and is not committed.

## Building on the 286

The system gets its sources over the network. In `make -C sys run`, go
multi-user (control-D), log in as root, and:

```sh
getsrc
cd /usr/src/2.11bsd-286-main
sh tools/selfbuild.sh
```

`getsrc` fetches the main branch's zip archive from GitHub and unzips it
under `/usr/src`. `selfbuild.sh` builds from it, in `/usr/obj`, what the
system can build so far: `yacc`, `lex`, the compiler, assembler and linker,
and the programs and scripts a build runs to make sources and data files.
It installs nothing. A disk made before `getsrc` was added does not have it
(`make -C sys disk`, which loses what was written to the old one).

**`fetch` does not check who the server is** ([`docs/FETCH.md`](docs/FETCH.md)),
so anyone who can change the traffic can choose what gets compiled and run.

## Layout

```
cc/            the compiler, assembler, linker and runtime; cc/Makefile builds them
  c0 c1 cpp    2.11BSD's passes, with the host build and the retargeting
  as ld        the port's assembler and linker
  lib286       the runtime: long.s, float.s
  tests286     programs run in QEMU, with the PDP-11's output as expected
sys/           the kernel: 2.11BSD's sys/sys and sys/h, and ia16, the machine layer
include/       2.11BSD's /usr/include (the installed one, from the distribution)
lib/libc/      2.11BSD's libc; i286/ is the 286's part of it
bin/ sbin/ ucb/ usr.bin/ usr.sbin/ usr.lib/ libexec/ etc/
               2.11BSD's programs, libraries and /etc, those the port builds
user/          builds the userland and the root file system's proto;
               hello.c and systest.c are the kernel's test programs
docs/          what the parts must agree on
tools/
  pdp11        the 2.11BSD reference system in SIMH, and how to drive it
  run286       boot 16-bit code in QEMU and capture what it prints;
               session.py, the system for use, or with its console on a script
  vttest       the console's VT100 emulator, tested on the host
  disklabel.py a 2.11BSD disk label written on a disk image
  mkfs211.py   a 2.11BSD file system made on the host, from a proto file
  mkerrlst.py  /etc/syserrlst, the error messages, as mkerrlst would write it
  c0compare.py, c1compare.py   a pass on the host against the same pass on the PDP-11
  argorder.py  calls whose result may depend on argument order
ref/pdp11/     the reference system's disks (not committed)
```

## Documents

- [`docs/ABI.md`](docs/ABI.md): what the compiler emits and everything
  else must agree with. Memory model, data layout, registers, calls,
  helper calls, instructions.
- [`docs/OBJECT.md`](docs/OBJECT.md): the object format, the image
  format, and how the linker places code segments.
- [`docs/TOOLCHAIN.md`](docs/TOOLCHAIN.md): the pipeline from C to an
  image, how each tool is tested, and what the kernel still needs.
- [`docs/USERLAND.md`](docs/USERLAND.md): libc and the programs, what
  the port changed in upstream's and why, and how the root is made.
- [`docs/FETCH.md`](docs/FETCH.md): `fetch`, its TLS and its limits.
- [`tools/pdp11/README.md`](tools/pdp11/README.md): the reference system.
- [`docs/TODO.md`](docs/TODO.md): the work queue, what is left in the
  order it has to be done, and the rules the work follows.

The tag `c1-pdp11` is c1 built on the host and still targeting the
PDP-11, as it was verified against `/lib/c1`.
