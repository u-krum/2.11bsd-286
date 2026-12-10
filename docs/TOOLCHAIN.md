# The 286 cross toolchain

The four programs that turn C into a runnable image, what each is now,
and how to check it. `docs/ABI.md` says what the compiler emits and
`docs/OBJECT.md` what the assembler and linker write; this is the map.

```
file.c ──cpp──> file.i ──c0──> file.1, file.2 ──c1──> file.s ──as──> file.o
                                                                      │
                          rt.o, lib286/*.o ───────────────────────────┴──ld──> image
```

| tool | directory | what it is | state |
|---|---|---|---|
| `cpp` | `cc/cpp` | 2.11BSD's preprocessor, imported and built on the host | **done**: output matches the PDP-11's byte for byte |
| `c0` | `cc/c0` | 2.11BSD's first pass, retargeted to the 286 | done |
| `c1` | `cc/c1` | 2.11BSD's code generator, retargeted | done for `int`, `long`, `float`, structures, bit-fields |
| `as` | `cc/as` | the assembler: nasm's subset in, a BSD286 object out | **done** for the language c1 and the runtime use |
| `ld` | `cc/ld` | the linker: objects in, a flat pair of files or an image out | **done** for one code segment; the kernel's several segments are next |

`usr.bin/f77` is a separate front end for this same code generator.  Its
first pass emits the DMR intermediate records in `putdmr.c`; `c1` turns
them into 286 assembly.  The host-only huge yacc run builds f77's parser,
and the target `f77pass1` is linked in four code segments by
`user/f77pass1.recipe`.  `sys/test.script` compiles and runs a Fortran
program through the installed driver, pass, assembler, linker and runtime
libraries.

For a program, `cc/cc286` is the driver, as 2.11BSD's `cc` is: it runs
the passes over each `.c`, `as` over each `.s`, and links the objects after
the userland's `crt0.o` with its `libc.a` (from `user/build/lib`, which
`make -C user libc` makes), into a 0411 executable. It takes `-c`, `-S`,
`-E`, `-o`, `-D`, `-U`, `-I`, `-lname` and `-m map`, and predefines
`i286`, as the PDP-11's `cc` predefines `pdp11`. Yacc programs go through
upstream's yacc, built for the host (`user/Makefile`).

## Building it

```
make -C cc		build all five
make -C cc test		test all five
```

The tools are host-built K&R C, the same way `c0` and `c1` are, so that
the 286 can build them itself once it can run them. `cpp`, `as` and `ld`
each have their own Makefile saying what the host needs and the target
does not.

## Testing it

There are no unit tests for the tools; there are **differential** tests.
Each tool is compared against the thing it is meant to replace, on the
real inputs the port uses:

| test | compares | against |
|---|---|---|
| `cc/cpp/test/cpptest.py` | `cpp` on a set of macro and conditional inputs | `/lib/cpp` in the reference 2.11BSD under SIMH |
| `cc/as/test/asmtest.py` | every section `as` writes for the runtime, the loader and c1's output of every test | `nasm` |
| `cc/ld/test/ldtest.py` | the image `ld` links for every test | `nasm`, GNU `ld` and `objcopy`, with `tools/run286/link.ld` |
| `cc/lib286/test/fptest.py` | every floating-point helper in `float.s`, on generated cases | the host's IEEE arithmetic |
| `cc/tests286/run.sh` | what each test program prints and its exit status | what the same program did on a PDP-11 |
| `tools/kernsweep.py` | a kernel tree's sources through `cpp`, `c0`, `c1` and `as` | that they compile at all: a measure, not a test |
| `sys`'s `make test` | the system booted in QEMU from a root `tools/mkfs211.py` makes of the userland, its console driven by `sys/test.script` | every answer the script waits for: `user/systest.c`'s checks of exec, fork, wait, pipes, signals and preemption; the shell and the commands; an fsck of the root; multi-user, a login, and a clean halt |

`tools/kaddr.py` names the kernel function a code address is in, from
`ld`'s map; the kernel's trap report and its stack dumps give addresses.

`cc/tests286/run.sh` runs the programs in QEMU through `tools/run286`.
Besides the ten written by hand there are the operator tests, `o_*`,
which `cc/tests286/genops.py` generates: every operator, every type
from `char` to `double`, every operand shape from a constant to a
pointer computed at run time and a call's result, and the value used,
tested and discarded, some 36,000 cases in all. Their sources are made
when the tests run; what the PDP-11 printed for them is kept in
`cc/tests286/expect/ops`. A code table c1 lacks, or one that computes
the wrong thing, shows up there rather than in the kernel.
With `AS` and `LD` set to `cc/as/as` and `cc/ld/ld` it builds them with
the port's own tools instead of nasm and GNU ld; `make -C cc test` does
both, so the same ten programs are built two independent ways and must
print the same thing.

Two differences are expected and masked rather than chased:

- nasm keeps a relocation's addend in the field, `as` keeps it in the
  relocation (`docs/OBJECT.md` section 2). The fields are masked when
  comparing objects; the linked images are compared in full.
- GNU `ld` places common symbols in a hash order of its own, so an
  address in one image need not be the address in the other. The
  relocations that point at commons are masked in `ldtest.py`; every
  other byte must match.

`tools/run286/run286.py --as cc/as/as --ld cc/ld/ld` assembles `boot.asm`
and `rt.asm` with the port's tools too, which is the check that they can
build the loader's own code. `--image` boots a B286EXE through
`imageboot.asm` and `imageload.asm`; those two files are checked byte for
byte with both assemblers as well.

## The kernel path

User programs are one code segment and one data segment, which is what
`ld -f flat` writes and what `tools/run286` boots. The kernel is the
middle model of `docs/ABI.md` section 1: several code segments, one data
segment, only `CS` ever changing. That needs two things that are not
built at the cross-toolchain level:

1. **The segment recipe** is in `ld -T` already: `module kernel/ufs.o 1`
   puts a module's code in code segment 1, and the image format numbers
   the segments. A direct call across a boundary is redirected to a
   linker-generated thunk. A function address, data function-pointer
   table, jump, or branch that cannot fit the ABI is refused rather than
   mislinked.
2. **The stub pair** the earlier port designed
   (`old-bsd-port/docs/PORT.md` section 3.1.3): a near thunk in the
   caller's segment and a far entry in the callee's, generated from the
   segment recipe and the calls the linker sees. The thunk and entry keep
   the ordinary near C frame, while `ld -m` reports each segment's
   generated code and the image carries linker-defined shadow-frame
   symbols for context switching.

The remaining kernel work is the actual ported tree and machine layer;
the toolchain and its two-segment QEMU boot path now exercise the bridge
before that larger input exists.
