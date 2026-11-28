# The middle model for user programs

A design, not yet built.  Chosen 2026-11-28: user programs get several
code segments and keep one data segment.  `csh` and `vi` need it; both
have more than 64K of code and much less than 64K of data.

## What is chosen, and what is not

The kernel's scheme (OBJECT.md section 5) is used for programs too:
c0 and c1 are unchanged and emit near calls, `ld` redirects a call that
crosses segments through stubs, and a function pointer stays 16 bits, an
offset in segment 0.  Upstream's C does not change.

Not chosen:

- **Far calls from the compiler**, as Xenix's middle model had.  It
  removes the limits below, but a function pointer becomes 32 bits or
  still needs a stub, c1's argument offsets and every assembly routine
  change, and upstream code that keeps a function's address in an int
  breaks.  It is the fallback if a program cannot be laid out.
- **A large model** (32-bit data pointers).  `csh` has about 12K of data
  and bss and `ex` about 25K before they run; code is their only
  problem.

## Measured: both programs fit

Trial links of upstream's sources, unchanged, with today's `ld` and
stubs, two code segments.  The placement was searched for by relinking,
moving modules between segments.  These images were linked, not run.

| | code | modules that call through a pointer | segment 0 | segment 1 | stubs |
|---|---|---|---|---|---|
| `csh` | 85K | 12.6K | 38,029 | 65,456 | about 18K |
| `ex` (`vi`) | 93K | 46.5K | 61,617 | 55,203 | about 24K |

(The last three columns are what was linked; "stubs" is the two segments'
total less the code.  A segment holds 65,535 bytes.)  `csh` here is built
with libc's `printf` engine, not the one the port still has to give it.

What constrains a placement:

1. A module that calls through a pointer must be in segment 0.  This is
   what makes `vi` tight: 46K of it cannot move.
2. The system call stubs `jmp cerror`, and only calls are redirected, so
   they stay with `cerror`.
3. Taking the address of a `static` function outside segment 0 is
   refused.  No module of either program is caught by this.

## The stubs

A far entry is 83 bytes for each function called from another segment,
and a thunk 11 bytes for each caller segment.  `ex` has 250 far entries,
and `ld` allows 256 (`MAXXCALL`).  Two changes, in `ld` only:

- Move the far entry's body into one routine in each segment, leaving a
  few bytes per function.  By count this returns well over 10K in `ex`;
  not yet built or measured.
- Raise `MAXXCALL`.

The kernel uses the same stubs, so it changes with them and its tests
cover them.

## The shadow stack

A crossing keeps the far return in `_xcall_frames`, 8 bytes a level, in
the program's data segment, and stops with `int 3` past `XCALL_MAX`, 40.
That is too few here: at module level, 73 of `csh`'s and 105 of `ex`'s
cross-segment calls lie on a call cycle, so recursion can cross without a
fixed bound.  A user link gets 256 levels (2K of data); the kernel keeps
40, in its u area.  (`ld`'s `cmp bx,XCALL_MAX` writes only the low byte
of the constant now.)  How deep the two programs really go is to be
measured when they run.  An overflow is a `SIGTRAP`.

A signal handler may interrupt a stub: the entry claims its level before
filling it and releases it after emptying it, so a handler's own
crossings use higher levels.

## The executable

Upstream's overlaid format, 0431, which the port dropped from
`sys/h/exec.h` and `include/a.out.h` still refers to: the `exec` header, then `struct ovlhdr` (`max_ovl` and
`ov_siz[15]`), the text of segment 0 (`a_text`), the other code segments
in order, and the data.  Here the "overlays" are all in core at once, at
their own selectors.  A program of one code segment stays 0411, byte for
byte as now.  At most 4 code segments.

## Selectors

The stubs hold selectors, so they are fixed: segment 0 is `USEL_CODE`
(0x0b) as now, and segments 1 to 3 are new descriptors after the
kernel's last (0x7b, 0x83, 0x8b with RPL 3).  The context switch loads
them with the other two (`gdt_user()`); a segment a program lacks is not
present.  `ld` takes the selectors for a user link.  An LDT is not
needed.

## The kernel

| where | change |
|---|---|
| `kern_exec.c` | accept 0431; the sizes of the other segments |
| `vm_text.c` | one allocation for the text, each segment at a click boundary; load each |
| `seg.h`, `vm286.c`, `pm286.c` | `NUSEG` and `u_segd` grow; `estabur()`'s limit is per segment; load the descriptors |
| `trap.c` | `userframe()` forces CS to `USEL_CODE`: keep it if it is one of the process's, and check IP against that segment's limit |
| `machdep.c` | `sendsig()` runs the handler in segment 0; the context gains `sc_cs`, which `sigreturn()` checks |
| `fork`, `core`, `ps` | nothing expected: the text is shared and the u area carries the descriptors |

`ptrace`'s instruction-space requests and profiling take a 16-bit address,
so they reach segment 0 only, as upstream's did the base of an overlaid
program.

## libc

`setjmp` and `longjmp` must work from any segment.  `ld` gives each code
segment its own copy of them, as it already does for `cret`, so `setjmp`
is never reached through a stub.  It saves CS and `_xcall_depth` besides
what it saves now (`jmp_buf` has three words spare); `longjmp` restores
the depth and returns far.  A signal handler left by `longjmp` is covered
by the same restore.

The signal trampoline stays in segment 0.

## The build

Each program's placement is a recipe checked in beside its entry in
`user/Makefile`, as the kernel's is (`SEG1`), and `cc286` passes it to
`ld`.  A program that outgrows its recipe fails to link.  A tool that
proposes a recipe is worth keeping; one that keeps the busiest calls
inside a segment is better, and the cost of a crossing (about thirty
instructions and two transfers between segments) has not been measured
under load.

## Order of work

1. `ld`: shared far entry, `MAXXCALL`, per-link depth; the kernel's tests.
2. `ld -f aout` with several segments; its tests.
3. Kernel: descriptors, `exec`, text, traps and signals.
4. libc `setjmp`; a test program of two segments in the boot test:
   calls and pointers across, recursion, `longjmp`, a signal taken in
   segment 1, `fork`, two copies sharing the text.
5. `csh`, then `vi`, each with its recipe and tests.

Not covered: running `ld` on the 286 (TODO 5.3).
