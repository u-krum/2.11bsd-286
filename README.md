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
| kernel | `sys` | boots in QEMU from its own root file system and runs `/sbin/init` in user mode: fork, exec, wait, pipes, signals, preemption, sync and halt |
| user programs | `user` | a crt0, system call stubs, and the boot test's init and programs |
| libc, userland | | not started |
| self-hosting | | not started |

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
make -C sys test    # build the kernel and a root disk, and boot it
```

`make -C cc test` runs:

- cpp against the PDP-11's;
- `as` against nasm, and `ld` against GNU ld;
- c0's constant folding;
- every floating-point helper against the host's IEEE arithmetic;
- the 286 test programs in QEMU, built once through nasm and GNU ld and
  once through the port's own `as` and `ld`, each time compared with what
  the PDP-11 printed: ten written by hand, and some 36,000 generated
  cases (`cc/tests286/genops.py`) covering every operator, type and
  operand shape c1 has a code table for.

The tests that need the PDP-11 (cpp's, and regenerating
`cc/tests286/expect`) need the reference system set up as
[`tools/pdp11/README.md`](tools/pdp11/README.md) describes. It is about a
minute's work and is not committed.

## Layout

```
cc/            the compiler, assembler, linker and runtime; cc/Makefile builds them
  c0 c1 cpp    2.11BSD's passes, with the host build and the retargeting
  as ld        the port's assembler and linker
  lib286       the runtime: long.s, float.s
  tests286     programs run in QEMU, with the PDP-11's output as expected
sys/           the kernel: 2.11BSD's sys/sys and sys/h, and i286, the machine layer
user/          the programs on the boot test's root file system
docs/          what the parts must agree on
tools/
  pdp11        the 2.11BSD reference system in SIMH, and how to drive it
  run286       boot 16-bit code in QEMU and capture what it prints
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
- [`tools/pdp11/README.md`](tools/pdp11/README.md): the reference system.
- [`docs/TODO.md`](docs/TODO.md): the work queue, what is left in the
  order it has to be done, and the rules the work follows.

The tag `c1-pdp11` is c1 built on the host and still targeting the
PDP-11, as it was verified against `/lib/c1`.
