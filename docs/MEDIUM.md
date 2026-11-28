# The middle model for user programs

Built, with `csh` and `vi` on it.  Chosen 2026-11-28: user programs get several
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

## The stubs and the shadow stack (done)

A far entry was 83 bytes for each function called from another segment.
It is now 6, which jump to a routine of 110 bytes that each segment has
once (OBJECT.md section 5), and there may be 512 of them, not 256.  The
kernel uses the same stubs.  Trial links again, with the new ones:

| | segment 0 | segment 1 | stubs, before and now |
|---|---|---|---|
| `csh` | 24,806 | 64,688 | about 18K, 4K |
| `ex` | 49,330 | 48,460 | about 24K, 5K |

So `vi` has some 16K to spare in each segment.

A crossing keeps the far return in `_xcall_frames`, 8 bytes a level.
The kernel's 40 levels are too few for a program: at module level, 73 of
`csh`'s and 105 of `ex`'s cross-segment calls lie on a call cycle, so
recursion can cross without a fixed bound.  A program gets 256 levels (2K
of data).  How deep the two really go is to be measured when they run.
An overflow is a `SIGTRAP`.

A signal handler may interrupt a stub: a level is claimed before it is
filled and released after it is emptied, so a handler's own crossings use
higher ones.

**Segments stop short of 64K.**  `ld` allows 65535 bytes, but `ldplace.py`
places at most 0xf000.  `phantasia`, linked with segments of 64316 and
64328 bytes, hung at its first call: QEMU's log shows the instruction
fetched exactly 64K below the thunk it was in, at offset 0xf7f3 of
segment 1, whose base is not on a page boundary.  The same program in three
segments runs.  This is taken to be the emulator's; it has not been
reduced to a small case or tried on other hardware.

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
| `machdep.c` | `sendsig()` runs the handler in segment 0; the context gains `sc_cs`, which `userframe()` checks on the way out |
| `fork`, `core`, `ps` | nothing expected: the text is shared and the u area carries the descriptors |

`ptrace`'s instruction-space requests and profiling take a 16-bit address,
so they reach segment 0 only, as upstream's did the base of an overlaid
program.

## libc

`setjmp` and `longjmp` work from any segment, as the kernel's do: the
`jmp_buf`, now 16 words, keeps CS, `_xcall_depth` and the shadow frame at
the top besides the registers and mask, and `longjmp` restores the shadow
stack and returns far (ABI.md section 8).  A signal handler left by
`longjmp` is covered by the same restore.

The signal trampoline and the system call stubs stay in segment 0, with
`cerror`.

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
   Done.
2. `ld -f aout` with several segments; its tests.  Done.
3. Kernel: descriptors, `exec`, text, traps and signals.  Done.
4. libc `setjmp`; `user/mseg`, a program of three segments in the boot
   test: calls and pointers across, recursion, `longjmp`, signals,
   `fork`, a second copy sharing the text.  Done.
5. `csh`, then `vi`, each with its recipe and tests.  Done: `csh` is
   linked in two segments of about 44K, `ex` in 49K and 45K.

`ld` runs on the 286 and links these there too (TODO 5.3).
