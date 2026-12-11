# Work queue

The resumable list of what is left, for whoever picks the port up next,
person or agent. Work the earliest unchecked item whose dependencies are
done; each item says where to look and what "done" means. When an item is
finished, check it off here in the same commit, and add what you learned
that the next item needs. If an item turns out wrong, fix this file rather
than working around it.

Written 2026-11-27, after the toolchain was finished for user programs.

## Before you start

**Read these first:** [`README.md`](../README.md),
[`docs/ABI.md`](ABI.md), [`docs/OBJECT.md`](OBJECT.md),
[`docs/TOOLCHAIN.md`](TOOLCHAIN.md). For the kernel, the earlier port's
design document, `old-bsd-port/docs/PORT.md`, §3 (the constraints) and §4
(the order the kernel has to be ported in).

**The rules of this repository**, all of which have been applied so far:

- **Commits.** `CLAUDE.md` is not committed, but it says: never add an AI
  as author or co-author of a commit (no `Co-Authored-By` line), and use
  `john@ayxia.com` as the author email. Commit only when the owner asks;
  never push without being asked.
- **Upstream code goes in verbatim first.** Anything taken from 2.11BSD is
  committed exactly as upstream has it, in a commit of its own, before any
  change, so every later change shows as a diff against upstream. See how
  `cc/c0`, `cc/c1` and `cc/cpp` arrived (`git log --reverse -- cc/cpp`).
  The upstream source is `old-bsd-port/ref/2.11bsd/` (2.11BSD patch level
  431; provenance in `old-bsd-port/ref/UPSTREAM.md`). Never edit or build
  `ref/` trees.
- **Check against something that already works.** The real PDP-11 in SIMH
  is the oracle for anything the compiler does (`tools/pdp11`,
  `cc/tests286/mkexpect.sh`); nasm and GNU ld are the oracles for `as` and
  `ld`; the host's IEEE arithmetic for `float.s`. A test that says what
  the code is expected to do, written by the same hand as the code, is
  weaker than any of those; prefer a differential test.
- **Fix by class, not by instance.** When something fails, find every
  case of the same cause before fixing any of them: generate the cross
  product, sweep the whole tree, classify the failures. The operator tests
  (`cc/tests286/genops.py`) exist because the first kernel sweep found
  three missing code tables and the generated test then found a hundred.
  One failing case at a time is the slow way and leaves the rest.
- **Keep the 286 honest.** Output is 80286 code only (ABI §6): `cpu 286`
  heads every assembly file, so nasm refuses a 386 instruction; there is
  no near conditional jump; QEMU does not enforce segment limits or the
  null-selector check (PORT.md §7), so reason about protection from the
  architecture, not from what the emulator let through.

**The earlier port**, `old-bsd-port/`, is a separate local repository (no
remote; it is untracked here). It built a working boot path, machine layer
and part of the kernel with Smaller C. Its *design* is good and is the
reference for the kernel. Its *code* is a mixed inheritance:

- its 2.11BSD kernel sources (`bsd/sys/sys`, 46 files) are close to
  upstream: 1,193 of 19,037 lines changed, 18 files untouched;
- its headers (`bsd/include`) are upstream's with the 286 changes PORT.md
  §4 step 1 lists, K&R except four prototypes;
- its machine layer (`bsd/sys/ia16`, 8,000 lines) is Smaller C's ANSI C
  throughout, with inline assembly and Smaller C's calling convention,
  and is to be **rewritten**, using the old code for hints only. Do not
  carry Smaller C workarounds forward (PORT.md mentions several, such as
  "every variable a header defined is now `extern`" because Smaller C's
  linker had no common symbols; ours has them).

`tools/kernsweep.py old-bsd-port/bsd` measures how far the toolchain is
from that tree: with the four prototypes written K&R, all of
`bsd/sys/sys` and `bsd/build/gen` compile through `as`; the machine
layer does not compile at all.

**Practical notes** for running things here:

- The Bash tool's shell is zsh: an unquoted `$LIST` does not split into
  words, and a glob that matches nothing aborts the whole command (so
  `rm -f *.o` in an empty directory stops a `&&` chain).
- The PDP-11's root file system has no `head`, `tr` or `basename`; write
  results to files under `out/` and read them on the host
  (`tools/pdp11/pdprun.py`). A batch of 250 test programs takes about two
  minutes there.
- 2.11BSD's cc predefines `pdp11`; the 286 build defines nothing, so
  `#ifdef pdp11` is how a test gives the PDP-11 a different form of a case
  (`PDPFORMS` in `genops.py`).
- `make -C cc test` takes about a minute and must pass before any commit
  that touches the toolchain.

## State

| | |
|---|---|
| cpp, c0, c1, as, ld, lib286 | done for user programs; `make -C cc test` passes |
| operator coverage | 38,290 generated cases agree with the PDP-11, through both toolchains |
| kernel | boots in QEMU to 2.11BSD's init, single-user and multi-user; `make -C sys test` drives a session on its console (`sys/test.script`), `make -C sys run` boots to the VGA screen, `run-serial` gives the console to the terminal |
| kernel machine layer | `sys/ia16`: locore, descriptor tables, traps and system calls, the u-area switch, process memory, console (a VT100 on VGA text, keyboard; or the serial port), clock, IDE disk and floppy (block and raw), `/dev/mem` |
| multi-segment linking | selectors, stubs that keep every register, function pointers as segment-0 addresses, B286EXE boot done |
| libc | upstream's, with `lib/libc/i286` for the 286: startup, system call stubs, setjmp, printf's engine; `ld` reads archives |
| userland | upstream's Bourne shell, init, getty, login, and some 60 commands, in `bin`, `sbin`, `ucb`, `usr.bin`, `usr.sbin`, `libexec`; `user/` builds them and the root (docs/USERLAND.md) |
| self-hosting | the 286 fetches the sources, builds the toolchain, yacc and lex, build helpers, libraries and programs from them (`make -C sys selftest` and `maketest`); its programs match the host's; the kernel does not yet build there (Phase 6) |

---

## Phase 1: what the toolchain still needs for the kernel

These are toolchain changes; each lands with its test and must keep
`make -C cc test` passing.

- [x] **1.1 Name a symbol's segment in assembly.** `as` writes `R_SEG16`
  only for the segment half of `call far S:N` with a constant `N`
  (`cc/as/ins.c`, `emitseg`; OBJECT.md §2). The stubs below need a far
  pointer to a function in another segment, `dw _f, seg _f` in nasm's
  syntax. Add `seg SYMBOL` as an expression `as` accepts in `dw` (and as
  a `push` or `mov` immediate), producing `R_SEG16`. Check it the usual
  way: snippets in `cc/as/test/asmtest.py` compared with nasm's
  `-f elf32` output, masked as relocations already are, and a case in
  `cc/ld/test/ldtest.py`'s `SEGCASES` that the linker resolves to the
  right segment number. Done when OBJECT.md §2 can describe `dw seg f`
  as working, not as missing.

- [x] **1.2 Decide what `R_SEG16` writes, and make the image say it.**
  `ld` writes the segment *number*; a far pointer needs a *selector*
  (OBJECT.md §5: `SEL_SEG_BASE + 8*n` if the kernel's GDT has one
  descriptor per image segment in order). Either give `ld` an option for
  the selector base and stride (`-S base`), or keep numbers and have the
  loader relocate them, which needs a list of where they are. The first
  is simpler and is what the earlier port's GDT layout implies
  (`old-bsd-port/bsd/sys/i286/machine.h`, the `SEL_*` definitions).
  Record the decision in OBJECT.md §4–5.

- [x] **1.3 The cross-segment call stubs in `ld`.** The design is PORT.md
  §3.1.3 (a near thunk in the caller's segment, a far entry in the
  callee's, a far pointer in the shared data segment), but it was written
  for Smaller C, whose callee-saved registers were `bx` and `bp`. Ours
  are `si`, `di` and `bp` (ABI §3–4), and `bx` is scratch, so re-derive
  which registers the stubs must keep. The essential trick does not
  change: `far_X` lifts the far return address off, steps back onto the
  arguments, makes a near call, and steps back for the `retf`, so the
  callee sees an ordinary near frame with its arguments at `[bp+4]`.
  - Where: `cc/ld/ld.c`, which already refuses a call or a function's
    address that crosses code segments ("crosses a segment without a
    stub", "takes the address of ... in another code segment"). Instead
    of refusing a cross-segment `R_REL16` call, redirect it to a thunk
    the linker generates in the caller's segment, and generate one far
    entry per callee in the callee's segment. A thunk is a fixed-size
    edit of an existing `call rel16`: no layout change in the caller.
  - The function's *address* taken across segments stays refused
    (ABI §1: function pointers are near; a table and its functions
    share a segment).
  - **Also refuse a data table that points across segments.** Today a
    function's address in a data section is allowed, because ld cannot
    know which segment's code reads it. The earlier port's
    `tools/segstub.py` used the rule "a module that stores a function's
    address in its data must be in that function's segment"; adopt it,
    so `bdevsw`, `cdevsw` and their drivers cannot be split by mistake.
  - Test: `ldtest.py` gains linked images that run. The simplest is a
    test program built from two modules in two code segments, booted by
    a loader that understands `-f image` (1.4), which prints through a
    cross-segment call and back.
  - Done when a two-segment program runs in QEMU and the stub sizes are
    in `ld`'s map (`-m`), per segment.

- [x] **1.4 A loader for `-f image`.** `tools/run286/boot.asm` boots only
  `-f flat` (one code segment, one data segment). The kernel's image has
  several code segments (OBJECT.md §4). Write the stage-1 loader that
  reads a `B286EXE` image, copies each segment to its `load` address,
  builds the GDT with one descriptor per segment, enters protected mode
  and jumps to the entry. The earlier port's stage 1,
  `old-bsd-port/bsd/sys/i286/boot286.asm` (292 lines, 363 of 510 bytes
  used), does all of this for an MZ executable, and its comments say why
  each step is done the way it is (A20, per-track reads; PORT.md §7 and
  `ref/kernel286/BUGS.md` there). Adapt it; do not re-derive the mode
  switch. It must assemble with nasm and with `cc/as` (run286 already
  checks its own `boot.asm` both ways).

- [x] **1.5 A 286 instruction check over linked images.** The earlier
  port's `make cpucheck` (`old-bsd-port/bsd/tools/cpucheck.sh`)
  disassembled every image and failed on anything newer than a 286. c1's
  output is checked by nasm's `cpu 286`, but hand-written assembly built
  with `cc/as` is not: confirm that `cc/as` refuses 386 instructions and
  operand-size prefixes (it implements only what it was written for, but
  verify with snippets), or add the image check.

- [x] **1.6 The system call interface, in ABI §8.** How a user program
  reaches the kernel (the earlier machine layer installs gate `0x80` at
  DPL 3), where the arguments are (on the user stack, as the C call left
  them, read by the kernel through the user data selector), and how the
  result and `errno` come back (2.11BSD's on the PDP-11 is the carry
  set and the error number in `r0`; `ax` is the obvious counterpart). Decide it before writing the trap path (3.6) and libc
  (phase 5); record it in ABI.md.

- [x] **1.7 `setjmp`/`longjmp` and `label_t`, in ABI §8.** The kernel's
  `save()`/`resume()` and libc's `setjmp` need the registers ABI §4 keeps
  across a call: `si`, `di`, `bp`, `sp`, and the return address, and for
  the kernel the code segment, since a `longjmp` may land in another
  segment. ABI §8 also notes that the floating-point accumulators and
  the helpers' work areas are one copy per program: decide whether
  signal delivery saves them (the kernel's sendsig, phase 3) and say so.

  Phase 1 learned: the current bridge uses an 11-byte caller thunk and a
  70-byte callee entry; `_xcall_depth` plus 40 six-byte shadow frames are
  linker-defined in DS. A process switch must save and restore all 242
  bytes, and `label_t`'s depth puts a non-local jump back at the frame
  depth matching its saved stack. The B286EXE test loader copies the
  sector-aligned records into protected-mode segments and leaves the
  stack in the final data segment at top.

## Phase 2: the kernel tree

- [x] **2.1 Import upstream's kernel sources verbatim.** A new top-level
  `sys/` mirroring upstream's: `sys/h` (70 headers), `sys/sys` (68
  sources), `sys/conf` (the templates: `param.c`, `ioconf.c`, `newvers.sh`
  and the rest), from `old-bsd-port/ref/2.11bsd/sys/`. One commit,
  nothing changed, the message naming patch level 431 and the source of
  the files, as c0's import did. Leave out what the port will not build
  (`net*`, `vax*`, `pdpif`, `pdpmba`, `pdpstand`, `bootrom`, `mdec`,
  `autoconfig`); `sys/pdp` is the machine-dependent code being replaced,
  and is worth importing too, read-only, so the 286 versions can be
  diffed against what they replace.

- [x] **2.2 The headers.** Port `sys/h` the way PORT.md §4 step 1
  describes, using the earlier port's `bsd/include/sys` and
  `bsd/include/machine` as the hint (diff them against upstream to see
  each change, then make the ones that still apply). Things that differ
  from the earlier port because the compiler differs:
  - ours has common symbols (`.comm`), so headers keep upstream's
    definitions; the earlier port's "everything `extern`" is not needed;
  - ours has bit-fields, so `union wait` keeps them;
  - ours is K&R, so no prototypes (`machine/seg.h` and `sys/u32.h` in the
    earlier port have four; write them K&R or drop `u32.h`, which only
    tested Smaller C's ABI);
  - `long` is low word first (ABI §2), so anything that splits a long by
    word (`hiint`, `loint`, the PDP-11's `ka6`-style macros) changes.
  Gate: every upstream `sys/sys/*.c` preprocesses with `cc/cpp` and its
  include set compiles with no definition of a symbol twice, as the
  earlier port's `tools/header-deps.sh` checked; and the sizes that are
  wrong silently (the scalar types, `struct dinode`, the click
  conversions, the ioctl numbers) are asserted at compile time, as its
  `tools/header-smoke.c` does. Port both tools.

  Phase 2 learned: the K&R front end cannot use `sizeof(struct)` in an
  array bound, so `sys/header-smoke.c` is a target-side QEMU program that
  checks the same ABI, on-disk and bit-field values. `sys/header-deps.sh`
  compiles 67 active headers and 67 selected kernel include sets through
  `cpp`, `c0`, `c1` and `as`; UNIBUS and configured-out Ingres are kept
  in the imported tree but excluded from the active build.

- [x] **2.3 The kernel build.** `sys/Makefile`: `make kernel`, and
  `make test`, which boots it with a root made from `user/`. A `sys/Makefile` (or a build under
  `sys/ia16/`) that compiles with `cc/cpp`, `cc/c0`, `cc/c1` and `cc/as`,
  generates `param.c`, `ioconf.c` and the device-count headers from a
  machine configuration (the earlier port's `bsd/conf/I286`,
  `tools/mkconf.sh` and `tools/confread.sh` do config's part and nothing
  else; PORT.md §3.6 says why upstream's `config` is not usable), writes
  `vers.c` (`tools/newvers.sh`), and links with `ld -T` and a segment
  recipe into `-f image`. `tools/kernsweep.py` is the measure while this
  grows: point it at `sys/` once the tree has the same layout.

## Phase 3: the machine layer, rewritten

`sys/ia16/`, in K&R C and the nasm subset (ABI §7), to this repository's
ABI. Each item is a rewrite of the earlier port's file of the same name:
read it for what it does and why, then write it for this compiler.
Smaller C's ANSI prototypes, `asm()` blocks and `-cpu286` workarounds do
not come across; where the old code used inline assembly, write a small
assembly module with C-callable functions following ABI §4 instead.

The order is the dependency order; each step has a boot test (3.12).

- [x] **3.1 `start286.asm`**: the kernel's entry from stage 1, the stacks,
  zeroing `.bss` (our `ld` puts `.bss` and commons after `.data` in the
  data segment, OBJECT.md §2), and the C entry. Also `cret` for each code
  segment (ABI §4: linked once into each code segment), and the
  per-segment helpers `long.s` and `float.s` need (decide whether each
  code segment gets its own copy of the helpers or calls them through
  stubs; a copy per segment is simpler and costs a few K each).
- [x] **3.2 `pm286.c` and the descriptor tables**: GDT, IDT, the
  descriptors for every image segment (with 1.2's numbering), the
  physical window (`phys.c`) and the 8259A.
- [x] **3.3 `trap.c` and the trap entry**: exceptions and interrupts to
  C, with the register frame `reg.h` describes (rewrite `reg.h` and
  `psl.h` for the 286; the earlier port's `trap.c` reports faults).
- [x] **3.4 The console**: `cons.c` (VGA text output) and `kbd.c`.
  Consider also writing everything the console prints to QEMU's debug
  console (port `0xe9`), as `tools/run286/rt.asm` does: the tests can
  then read the kernel's output as text, rather than out of VGA memory
  as the earlier port's `tools/test.sh` had to.
- [x] **3.5 Clock**: the 8253, `clkstart()` and the clock interrupt
  (PORT.md §3.5: the 286 has no time-of-day; the earlier port's
  `machdep.c` says what it did).
- [x] **3.6 `machdep.c`**: `startup()` (free core from what stage 1's BIOS
  query found), the `spl` functions (every level above 0 is interrupts
  off), `boot()`; `kern_i286.c`; `libkern.c` (`bcopy`, `bzero`, `bcmp`,
  `ffs`, `strlen`, `insque`, `remque`, `copystr`), written with the
  string instructions in an assembly module. The direction flag is clear
  always (ABI §3).
- [x] **3.7 The block drivers**: `hd.c` over `ata.c` (the IDE disk, by
  interrupt, its buffers queued in the order they come; polled until
  2026-11-29), with 2.11BSD disk labels and the raw device through
  `physio`; `fd.c`, the NEC765 driver and its block and raw devices in one
  file (1.44MB, interrupt and DMA), whose strategy routine is synchronous
  and has no queue.  Tested by `user/systest.c`
  (`systest` and `systest floppy`), fsck on the raw root, and
  `tools/fdcheck.py`, which reads the floppy image from outside.
- [x] **3.8 `conf.c`**: the device switches, upstream's shape, configured-
  out drivers as `nodev`. It and its drivers share a segment with their
  callers through the tables (ABI §1; 1.3's check enforces it).
- [x] **3.9 `mem.c`, `memdev.c`, `rmap.c`, `vm286.c`**: memory, `/dev/mem`,
  and the process memory layout. PORT.md §3.3 and §4 step 1 ("Process
  layout") describe the decisions: one data segment per process, the
  user structure, the descriptor prototypes in `u.u_segd`.
- [x] **3.10 The debug shell** (not written: the kernel's messages on
  the debug console carry what the tests check) (`dbgshell.c`, 1,165 lines) is optional. It
  was the earlier port's only way in before there was a user mode, and
  its `bsd` and `bio` commands were how the tests read back state. Write
  as little of it as the tests need, or none, if the kernel's own
  messages on the debug console carry what the tests check.
- [x] **3.11 Stand-ins** (`unported.c`; none are left: everything the
  kernel calls is ported): one function per upstream routine
  not yet ported, each doing what the real one would in a kernel that has
  not got that far, or panicking, and naming the upstream file that
  replaces it. Porting that file deletes the stand-in, or the link fails
  on the duplicate. Keep it; it is how the kernel links before it is
  whole.
- [x] **3.12 The kernel test harness.** A boot of the image in QEMU with
  assertions on its output, run by `make test` in the kernel's
  directory. Base it on `tools/run286/run286.py` (headless QEMU, the debug
  console, `isa-debug-exit` for the result) rather than on VGA scraping.
  What to assert, at each step, is what the earlier port's `bsd/tools/
  test.sh` asserted: protected mode reached, a deliberate `#GP` reported
  rather than triple-faulting, timer and keyboard interrupts delivered,
  sectors read from each disk, then the BSD side as it arrives.

### What the block drivers taught

- **`u.u_segd` has no base addresses.**  `sureg()` computes them into the
  descriptor table from `p_daddr` and `p_textp`; the prototypes hold only
  limits and access.  `physio` read zero from them, so raw transfers went
  to low memory: they "worked" (counts, errors and end of file were all
  right) and moved the wrong bytes.  Only a test that compared data said
  so.
- **Two upstream bugs in code no PDP-11 configuration ran this way:**
  `partition_check()` cut a transfer at a partition's end to twice the
  sectors left (`dbtob()` counts 1K blocks), and a driver that shortens
  `b_bcount` must add what it cut to `b_resid`, or `physio` counts it as
  transferred.
- **The block and raw devices of a mounted file system do not agree**
  until its delayed writes are out; compare them on a partition nothing
  is using.
- **Nothing swaps.**  `fork` and `exec` fail with ENOMEM instead (the
  comments in `kern_fork.c`, `vm_proc.c`, `vm_text.c`).  `swap()` reaches
  the disk correctly now, but `swapin`/`swapout` still move data and
  stack as the PDP-11's separate pieces: swapping would need them
  rewritten for a process's one 64K segment.

## Phase 4: the 2.11BSD kernel proper

In PORT.md §4's order; the earlier port got through step 3. Its
`bsd/sys/sys` is the hint for each file: diff it against upstream to see
what it changed and why (its PORT.md entries explain most changes), keep
the changes that are about the 286, and drop the ones that were about
Smaller C. Each step is a boot test.

- [x] **4.1 The first sources and `main()`**: `subr_prf.c`, `subr_rmap.c`,
  `subr_xxx.c`, `param.c`, then `init_main.c`'s `main()` with `startup()`,
  `cinit()`, `pqinit()`, `xinit()`, `ihinit()`, `bhinit()`, `binit()`,
  `nchinit()`, `clkstart()`, and the sources whose routines it calls
  (`kern_proc.c`, `kern_sig2.c`, `vm_text.c`, `ufs_bio.c`, `ufs_inode.c`,
  `ufs_namei.c`). The changes PORT.md §4 step 2 lists (segment 5 gone:
  the name cache and buffers are in the data segment; `mapin()` takes an
  address) still apply. Gate: the version line, then `no root device`.
  (Since changed for the buffers, to make room in the data segment: their
  data is outside it, mapped one at a time into a window, and `NBUF` is
  32; `sys/ia16/seg.h`.)
- [x] **4.2 The segment layout.** By now the kernel will not fit one code
  segment. Use PORT.md §3.1.4–3.1.5: segment 0 the machine layer and the
  hot, much-called code; segment 1 the file system; others along
  subsystem interfaces. `ld -m` reports each segment's size; add a check
  that fails the build with the headroom left, as the earlier port's
  `make size` did.
- [x] **4.3 The 4.1 file system**: the `ufs_*.c` sources, ~9,000 lines,
  with `daddr_t` (a `long`) in every signature (PORT.md §3.2). The biggest
  single step. Needs a way to make file system images on the host: the
  earlier port's `bsd/tools/mkfs211.py` is a start. Gate: the root
  mounts, and a file written by the host tool is read back.
- [x] **4.4 System calls**: `init_sysent.c`, `sys_generic.c`,
  `kern_descrip.c`, the trap gate and the dispatcher, to 1.6's interface.
- [x] **4.5 Processes and memory**: `kern_fork.c`, `kern_exec.c`,
  `kern_exit.c`, `vm_proc.c`, `vm_sched.c`, `vm_swap.c`, `vm_swp.c`,
  `kern_synch.c`; user mode (PORT.md §3.4) and the context switch, with
  1.7's `label_t`. Gate: process 1 runs a program from the root.
- [x] **4.6 Signals**: `kern_sig.c`, `sendsig` and the signal trampoline,
  with 1.7's decision about the floating-point state.
- [x] **4.7 The tty layer**: `tty.c`, `tty_subr.c`, `tty_tty.c`,
  `tty_conf.c`, behind the console and keyboard. Gate: a shell prompt.
  The boot test types at it: erase and kill, an interrupt that ends a
  `sleep` and not the shell, end of file, getty and login.
- [x] **4.8 The rest of what upstream configures**: `user/ktest` calls
  what `kern_time.c`, `kern_resource.c`, `kern_prot*.c`, `kern_acct.c`,
  `kern_sysctl.c`, `subr_log.c`, `sys_process.c`, `sys_pipe.c`,
  `kern_descrip.c` and the file calls offer, and the boot test compares
  what it prints with what the PDP-11 printed.  The log devices and
  `/dev/fd` were missing from `conf.c`.  Not covered: quotas (not
  configured), the tty ioctls beyond what the session types at, reboot
  by root other than `halt`.  Networking was left out here; it has been
  added since (NETWORK.md).

### What 4.8 taught

- **The differential test works for the kernel too.**  `user/ktest`
  runs on both machines (`user/ktest/mkexpect.sh`); add a line there for
  any system call that matters, and print only what both machines should
  agree on.  The two differences it found at first were a missing device
  and the test's own mistakes; it runs there as `cc -i`, so that text is
  shared as it is on the 286.
- **Writing for both:** a `long` passed where an `int` is declared reads
  as its other half on the PDP-11 (`FD_ISSET`, `sigismember`); declare
  what returns a long; the reference system has no `/usr`, `sleep` or
  `tail`, so the sources are preprocessed on the host with upstream's
  headers.
- **Upstream overflows an int** multiplying a count of ticks by `mshz`
  (`adjtime`'s answer, `select`'s recheck of its deadline).  The port
  does it in a long.
- **A process chooses its own program counter** (`sigreturn`, `ptrace`,
  a handler's address).  `userret()` checks it against the code
  segment's limit; QEMU would not have.
- **Not compared:** what is left of an `adjtime`, and whether `profil`
  counts anything (the reference system counted nothing; why is not
  known).  `user/systest.c` checks the port's.

### What the boot taught, for what comes next

- **Function pointers in a two-segment kernel.** A near pointer means
  one thing only in one segment. `ld` now resolves every function's
  address to a segment-0 one (a thunk for a function elsewhere) and
  refuses a module that calls through a pointer anywhere but segment 0
  (OBJECT.md section 5). Choose `SEG1` in `sys/Makefile` by that: `ld`
  names the module if a choice breaks it.
- **A long-returning function needs its declaration in scope.** c0
  assumes `int` and quietly drops the high word (`printf("%D",
  ata_size())` printed garbage until `ata_size` was declared). Upstream
  declares its own; new machine-layer code must too.
- **Debugging a hung or crashed kernel**: the QEMU monitor (`info
  registers` over `-monitor tcp:...`) and `tools/kaddr.py` with the map
  (`sys/build/I286.map`) name the function an address is in; a trap in
  the kernel prints its frame, and a jump through a null pointer to
  segment 0's offset 0 is caught and reported with its stack.
- **The kernel stack** is 4K in a 6K u area; `boot()` prints how much of
  it any process ever used (830 bytes in the boot test), and `trap()`
  panics if the guard word below it is overwritten.

## Phase 5: libc, userland, self-hosting

PORT.md §5. Outline only; plan it in detail when phase 4 is near done.

- [x] **5.1 libc**: upstream's `gen`, `stdio`, `stdlib`, `string` and
  `compat-*`, with `lib/libc/i286` in place of `pdp` (docs/USERLAND.md).
  `printf` always formats floating point. Not built: `nsym` (it reads
  PDP-11 a.out symbol tables), `net`, `inet`, `ns`.
- [x] **5.2 The startup file and `a.out`**: `ld -f aout`,
  `lib/libc/i286/csu/crt0.s`.
- [x] **5.4 A userland to use**: the Bourne shell, init, getty, login,
  mkpasswd, fsck, update and the everyday commands, on a root
  `user/Makefile` makes; single-user and multi-user, as 2.11BSD comes up.
- [x] **5.5 More of the userland**, each as a verbatim import and a port
  commit, added to `user/Makefile` and `user/proto`: termcap and
  curses (`usr.lib/libtermlib`, `libcurses`), then `more`, `vi` (`ucb/ex`,
  overlaid on the PDP-11, so it may need splitting or a diet), `csh`;
  `ps`, `w` and `dmesg`, which read the kernel's memory by symbol and so
  need an `nlist` for the B286EXE image, and the image on the root;
  `awk`, `make`, `diff`; `disklabel`, `newfs`, `mkfs`, and `mount` of
  a second file system (the floppy driver is there; nothing on the
  system makes a file system yet).
  Done so far: termcap, curses and `more`; `diff`, `make`, `ar`;
  `disklabel`, `newfs`, `mkfs`, and a second file system on `hd0d`.
  `user/cmdtest` compares `diff`, `make` and `ar` with the PDP-11.
  `ps`, `w` and `dmesg`, with `nlist` and the kernel on the root.
  `awk`, with upstream's `lex` built for the host and `libm` (`libom`).
  `csh` and `vi` (`ex`), which have more than 64K of code and are linked
  in two code segments (5.7).  `user/cmdtest` compares `awk` and `csh`
  with the PDP-11's.
- [x] **5.6 The floating-point state across a signal**: the a.out
  header's seventh word is `fltstate`'s address, and `sendsig` and
  `sigreturn` save and restore it (ABI §8; `user/systest.c`'s
  `fltsignals`, which fails without it).
- [x] **5.7 The middle model for programs** (docs/MEDIUM.md): several
  code segments, one data segment, by the kernel's linker stubs.  In
  order: smaller stubs and a deeper shadow stack in `ld`; `ld -f aout`
  with segments; the kernel; libc's `setjmp` and a boot test program
  (`user/mseg`); then `csh` and `vi`.  Done.
- [x] **5.3 The tools themselves on the 286**: cpp, c0, c1, as and ld
  are host-built K&R C so that they can be built by this compiler; build
  them for the 286 and run them there. The goal of the project is a
  2.11BSD that builds itself.
  Done: `cpp`, `c0`, `c1`, `as`, `ld` and `cc` are on the root, with
  the headers and libraries.  `make -C sys selftest` builds each from its
  source on the 286, and each comes out as the host built it.  `as` and
  `ld` keep in files what a 64K data segment cannot hold.
  What building the rest of the system there still needs: `make`'s rules
  for it, `yacc`, `lex` and the other tools the build runs on the host,
  and the sources on a disk.
- [x] **5.8 The games**: upstream's `games/` on the root, except the PDP-11
  assembly ones (docs/USERLAND.md, "The games"); `hunt` came with the
  network.  All start;
  they have not been played through.  The PDP-11 assembly games
  (`games/pdp`) are not to be ported (decided 2026-11-28).

### What the userland taught, for what comes next

- **`blktochr()` returns a major number**, unlike `chrtoblk()`, which
  returns a device.  The port's returned a device, and every mount
  called whatever lay that far past `cdevsw`; the root's happened to
  survive it.  Only mounting a second file system showed it.
- **The interval timers count whole seconds**, as upstream's do:
  `setitimer` rounds any microseconds up to a second, so a test that
  wants many signals sends them from another process.
- **A pending signal is not delivered right after `swtch()`** on the way
  back to user mode (upstream's `trap()` is the same): it waits for the
  next trap.  A test that wants signals in the middle of a computation
  keeps system calls out of its loop.
- **`exit` does not end an interactive 2.11BSD shell**, on the PDP-11
  either (checked there): end of file does. The boot test leaves
  single-user with control-D. (Since changed here: `exit` leaves it,
  `bin/sh/xec.c`.)
- **The Bourne shell writes above its break** and relied on a fault to
  grow it. The kernel keeps what is above the break as the process's
  (USERLAND.md); a program that misbehaves the same way gets the same.
- **Set the owner with the mode.** A setuid program is setuid to its
  owner: login owned by bin ran as bin, and quietly could not read the
  real password. `user/proto` gives each file upstream's owner.
- **The kernel can trace a process's system calls** with a few lines in
  `trap.c`'s `syscall()` (number, arguments, result, error, for a given
  `u.u_comm`); it found the login problem in one run, after several
  experiments on the program had only moved it about.
- **Look for the PDP-11's word order** where a long meets an int:
  USERLAND.md has the one case found (`dd`).

## Phase 6: the system builds itself

5.3 left the toolchain building itself.  What follows is what the host
still does in a build, in the order it can be taken over; each step ends
with something built on the 286 that comes out as the host built it, in
`make -C sys selftest` or a test beside it.

- [x] **6.1 yacc and lex.**  Upstream's, on the root with `yaccpar`,
  `ncform` and `nrform` where upstream installs them.  The self-build
  makes `yacc` and `lex` there, `cpp` from `cpy.y` with that yacc, and
  has lex make awk's scanner as the host's did.
- [x] **6.2 The other programs a build runs.**  The self-build makes each
  on the 286, runs it on the build's inputs, and compares with what the
  host made: `cvopt` (whose `table.c` goes into the `c1` built there),
  `mkstr` for `ex` and for `battlestar`, awk's `proc`, warp's `sm`,
  2.11BSD's `strfile` and `initdeck` (which agree with
  `tools/gamedata.py`, but for two pointers `initdeck` writes out by
  accident), `mkerrlst`, `mksys.sh`, `mkconf.sh` and `newvers.sh`.
  The three scripts, and `confread.sh`, were rewritten for the 286's shell
  (below); they run on the host as before.
- [x] **6.3 The sources on the 286.**  Not put on the disk image: the
  system fetches them.  `getsrc` (`etc/getsrc`, `/usr/bin/getsrc`) copies
  the main branch's zip archive from GitHub with `fetch` and unzips it
  under `/usr/src`; `sh tools/selfbuild.sh`, at the top of that tree,
  builds there what 6.1 and 6.2 build, in `/usr/obj`.  The self-build
  test does the same with an archive of the working tree that the host
  serves, so it needs no Internet.  The tree is 13MB, 21MB on the disk;
  the root's 100MB takes it.  `fetch` does not authenticate the server
  (docs/FETCH.md).
- [ ] **6.4 Upstream's Makefiles.**  `user/Makefile` and `sys/Makefile`
  are GNU make's, but 2.11BSD's own, beside the sources, are written for
  the make on the 286: they are what the system is to build with.
  `make -C sys maketest` runs them there, in several machines at once,
  and all 179 programs they are asked for come out
  (`tools/makefiles.py`).  What they needed is in docs/USERLAND.md,
  "2.11BSD's Makefiles".  Left:
  - **`hack` is not byte-identical to the host's.**  Its `crypt` and
    `xstr` Makefile rules still compress the strings, while the host
    build leaves them in the objects.  It now links on the 286.
  - The manual pages: each `all` also wants `/usr/man/manroff` and
    `nroff`, which are not on the root, and whose sources are not in the
    tree; `make` reports them and goes on (`-k`).
  - Nor are `install` targets checked.
- [x] **6.5 The libraries.**  Upstream's Makefiles build `libc.a`,
  `crt0.o` and the six of `usr.lib` on the 286, `libc`'s with `lorder` and
  `tsort`, and `ld` takes the archive.  `make -C sys maketest` compares
  every member with the host's: all are the same, but for 11 of the 17 in
  `libm` (below).
  - Open: the 286's `atof()` (`lib/libc/pdp/gen/atof.c`, upstream's C,
    written for the PDP-11's 56-bit doubles) is a unit in the last place
    low for some long constants, such as `.26842548195503973794141e3`.
    The 286's `c0` converts with it, so what the system compiles can differ
    in a constant's last bit from what the host compiles, `libm` among it.
    A correctly rounded conversion would end that.
- [x] **6.6 The userland.**  `make -C sys maketest` compares every
  program upstream's Makefiles build on the 286 with the host's root:
  all but `hack` compare byte for byte.  Five Makefiles leave strings in
  their objects as the host build does instead of extracting them with
  `xstr`; link order matches `user/Makefile`, backgammon's build date is
  not regenerated, and host C compilation uses basenames so `__FILE__`
  does not embed the checkout path.  Generated-source programs and the
  special `a.out`/`talkd`/`xinstall` output names are included.  `hack`'s
  older `crypt`/`xstr` build (6.4) is the known exception.
- [ ] **6.7 The kernel**, installed and booted.  `ld` links it in a 64K
  data segment; the boot loader (`tools/run286`) is assembled by the
  host's `nasm`; `tools/segcheck.py` needs a stand-in.
- [ ] **6.8 A disk that boots**, made there with `disklabel`, `newfs` and
  what installs the loader.

What the 286's `sh` (2.11BSD's) does not have, for the scripts and
makefiles still to come: `$(...)`, shell functions, `$((...))`,
`${name%pattern}`, `read -r` and `[!...]`; and under `set -e` it leaves
at any command that fails, one before `||` or an `if`'s test among them.

Fixed: `proc: table full` from `mkconf.sh` on the 286 (the shell tried
again ten seconds later).

- The processes that piled up were the first commands of pipelines: they
  had written their output, were runnable, and had init for a parent, so
  nothing waited for them.  None was lost: two idle seconds and all were
  gone.
- 2.11BSD's scheduler, which the port has unchanged, runs the newest of
  the best priority first (`setrq` puts a process at the head of the run
  queue and `swtch` takes the first), so an old one waits for the
  processor to have nothing newer.  The PDP-11 leaves them too (`` for i
  in ...; do x=`echo a | sed s/a/b/`; done; ps axl ``), but a few, and ran
  `mkconf.sh` with none left.
- The difference was the disk: the 286's driver was polled, so a command
  that read the disk never left the processor idle.  With the driver run
  by interrupt (3.7) the same loops leave none, and the scheduler is
  upstream's still.

Suspected, not confirmed: a host build with a long path in a generated
`# line` made the 286's `c0` fail; its `filename[64]` is the likely
cause.  `selfbuild.sh` copies each program's sources to the directory it
builds in, so 6.3 did not meet it; 6.4, if it compiles across
directories, may.

## Toolchain follow-ups that are not on the kernel's path

Real, smaller, and independent; take them when convenient.

- [x] **c0 crashes on a cascade of errors.** The PDP-11's c0 dumps core
  on the same input.  c0 now stops after 20 errors, or at a fault once it
  has reported one (`cc/c0/c01.c`, `giveup()`).
- [x] **`ltest()` is unexercised.** Looked for: forty shapes of long
  condition, every source in the tree and every test reach it never.  The
  one table entry that asks for flags in a register (`F?`, optable's
  pointer difference) is for ints, and a long's truth is compiled as a
  comparison before any table is tried.  It stays as a guard.
- [x] **2.11BSD's own c0 semantics for `unsigned long`.** The cause is
  the cast, not the sum: `(long)(a / b)` divides signed.  In ABI.md §2,
  with the other place found (mixing with `long` takes the left operand's
  type).  Left as the PDP-11 has it.
- [x] **`&=` on a bit-field** (`cc/c1/c12.c`, `lvfield`); the operator
  tests compare it with the PDP-11.
- [x] **NaN.** `float.s` has one quiet NaN (ABI.md §5), checked against
  the host; `printf` writes it and the infinities, over which it looped.
  A comparison with a NaN still says "greater", as c1 has three answers.
- [x] **ldtest's corpus** includes the operator tests.
- [x] **cpp has `#elif`** now, which 2.11BSD's never did, checked against
  the host's (`cc/cpp/test/input/elif.c`).

---

## amd64 port (in progress; plan: .kilo/plans/1796865833931-amd64-port-plan.md, ABI: docs/AMD64.md)

- [x] **A0.1 Multiboot2 + long mode probe** (`tools/probe64`): GRUB
  i386-pc ISO on q35 boots ELF64 kernel to 64-bit C; serial + VGA
  text verified. QEMU `-kernel` rejects ELF64 Multiboot2 (use GRUB).
  Long mode is FOUR-level paging; `.equ` absolute table symbols
  assemble to garbage (register addressing only).
- [x] **A0.3 AHCI probe**: PCI 8086:2922, BAR5 MMIO, IDENTIFY
  (`QEMU HARDDISK`, LBA48), polled DMA read/write round-trip.
  FIS at cmdtable+0, PRDT at +0x80; stop port before reprogramming
  PxCLB; port arrives running (PxCMD 0xc017). Compile kernels
  `-mno-sse` or GCC emits faulting SSE memsets.
- [x] **A0.2 132x43**: best-available proven 80x25@0xB8000 (GRUB
  default, writes+cursor from long mode). GRUB framebuffer-request
  tag aborts GRUB 2.12 ("unsupported tag: 0x8"). Kernel CRTC 132x43
  mechanism still open; fallback ladder in AMD64.md SS6.
- [x] **A1 Headers**: `sys/amd64/` machine headers; LP64 sweep of
  `sys/h` guarded by `__amd64__` (fixed-width on-disk types, packed
  `struct fs`, 64-bit `label_t`/`sigcontext`); `header-smoke64`
  asserts pass (gcc + clang) and `tools/checkfs64.py` cross-reads an
  mkfs211 image by the same offsets. i286 `make -C sys header-smoke`
  still passes.
- [x] **A2 Kernel skeleton**: locore.S entry + IDT/trap stubs (reg.h
  frame), trap.c exception reporting, machdep.c PIC remap + PIT
  clkstart (200 ticks/2s), spl*, CMOS toyclk, TSS; startup() seeds
  coremap from the MB2 top above _end (130500 clicks at click 539
  under 512MB; generated param.c/ioconf.c via mkconf.sh links);
  subr_prf SysV-varargs printf. Gate reached (`make -C sys -f
  Makefile64 run64`): version banner + `mem: 521972 KB conventional`,
  then init_main's main() inits the tables and panics `iinit` at
  mountfs() on the missing AHCI driver -- 2.11BSD's own code, no
  stub printf. `sweep64`: 66/68 sys/sys compile LP64 (excluded:
  sys_net (INET), vm_swp). Bugs found en route:
  lidt descriptor must be packed; iretq skips vec+err; #BP frame rip
  must not be incremented. amd64/conf.c skeleton switches (major 1
  nodev until Phase 5) and TEMP stubs in machdep.c (vm64's
  sureg/expand/swapin/out, procxmt, estabur) mark Phase 4 seams.
  Remaining Phase-2-plan items (vm64.c, syscall entry, sendsig) are
  tracked under A4.
- [ ] **A3 Console**: DONE so far: cons.c serial (COM1) console --
  cninit/cnopen/cnread/cnwrite/cnioctl/comintr, tty layer linked,
  shell I/O on serial. Remaining: vga.c 132x43-or-fallback, vt100
  param, kbd.c (PS/2), VGA as console choice in cninit; `vgatest64`.
- [x] **A4 Kernel proper (core)**: LP64 sweep (65/68 sys/sys compile;
  excluded networking + vm_swp), vm64.c per-process page tables
  (kernel PML4[0] shared, user above 512GB), SYSRET syscall entry +
  dispatch (rax=nr, -errno), ELF64 exec loader, fork deep page-copy,
  sendsig/sigreturn, fault-grown stack/data. ptrace works via
  regloc (untested interactive). Remaining polish: job-control
  signal paths exercised interactively, swap (none phase 1).
- [x] **A5 AHCI driver** (`sys/amd64/ahci.c`): polling, one port,
  DMA EXT, disklabel via readdisklabel, majors 1/3; mounts root.
- [x] **A6 libc + userland + multiuser**: `user/amd64` crt0+libc
  (upstream stdio layout; sh uses its blok allocator), /bin/sh from
  upstream sources (compiled -O0: an -O2 loop transform breaks
  setname's alphanum scan), core utilities (cat/cp/mv/rm/mkdir/
  rmdir/ln/chmod/chgrp/date/pwd/kill/sync/tee/who/ls/test/stty/
  echo/true/false/sleep/tty/basename/cmp/dd/df/du/grep/od/pr/tar/
  nice/time/find/xargs/sort/diff/ps/tsort/m4/expr/ed/sed/su/
  hostname/pagesize/mail/size/nm/passwd/printf/awk/chpass/make/ar, usr/bin
  touch/uniq/comm/rev/sum/cal/id/join/look/tr/split/uname,
  mount/umount/mknod/fsck/newfs/mkfs/syslogd; find bigram/code +
  diffh helpers in libexec; kernel ELF also installed as `/unix`
  for ps; TZif zoneinfo subset generated by `tools/mktzif.py`), real
  `sbin/init` running trimmed `user/amd64/rc` (upstream `update`
  daemon started; writes sync within 30s), `libexec/getty` +
  `bin/login` (root, empty password), real `/dev/mem`/`/dev/kmem`/
  `/dev/null`/`/dev/entropy` (amd64/mem.c) and raw-disk read/write
  (amd64/physio.c bounce buffer; newfs+mkfs+fsck verified clean on
  partition d). Gate: `tools/run64.py` boots multiuser
  to a serial shell prompt, runs commands -- SHELL PASS (echo
  hello-amd64 / val=amd64); `exit` respawns getty; a synced file
  persists across boots on the same disk, and sync-free via
  `update`. AF_UNIX sockets + `syslogd` on /dev/log are in
  (rc starts it; klog/kernel messages, init/login/su lines all
  verified in /var/log/messages). Remaining: fuller
  libc/utilities.
- [ ] **A7 Docs**: README amd64 block; confirm TODO states.
  Self-hosting (Ritchie c0/c1 retarget) is the follow-on project.
