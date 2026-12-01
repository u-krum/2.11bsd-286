# The BSD286 object format and the linker

What `cc/as` writes, what `cc/ld` reads, and what the linker produces.
`docs/ABI.md` section 7 fixes the assembly language; this fixes what comes
after it, which ABI.md deliberately left open.

Decided 2026-11-27, with the kernel path as the first user: several code
segments sharing one data segment, every address in an object being an
offset in the segment its section is placed in.

## 1. Why not a.out or ELF

2.11BSD's a.out describes one text and one data segment, a PDP-11
relocation (`REXT`, `RLOC16`, ... with word order the 286 does not have),
and an overlay number. The port needs N code segments and 286
relocations; bending a.out means every field means something else.

ELF is the opposite problem: 32-bit fields, a 52-byte header and a
relocation dialect that has to be re-taught, all to describe two- and
three-byte quantities, on a machine we want to build its own tools on.

What is needed is small: sections, symbols, relocations, and a way to say
"put this module's code in code segment 1". That is what defines below.
Everything is little-endian, because the target is.

## 2. Object file

```
offset  size  field
0       4     magic, "B286"
4       2     version, 1
6       2     flags, 0
8       2     nsec
10      2     nsym
12      2     nreloc
14      2     nstr
16      4     symoff
20      4     reloff
24      4     stroff
28      4     secoff
32      16*nsec   section headers
...                section contents, each at its header's off, 2-aligned
```

### Section header (16 bytes)

```
0       2     name, offset in the string table
2       2     flags: 1 alloc, 2 exec, 4 write, 8 bss, 16 icall
4       4     size, bytes
8       4     off, file offset of the contents; 0 for .bss
12      2     align, a power of two
14      2     reserved, 0
```

A `.bss` section has a size and no contents; the linker gives it space
after `.data` in the data segment and the loader zeroes it.

The assembler sets **icall** on a section that contains a call through a
register or memory operand, a call through a function pointer. The
linker needs to know (section 5).

### Symbol (12 bytes)

```
0       2     name, offset in the string table
2       2     value: offset in the section, or size for a common
4       2     sec: 1..nsec, or 0 undefined, -1 absolute, -2 common
6       1     type: 1 object, 2 function, 3 section, 4 file
7       1     bind: 0 local, 1 global
8       2     align, for a common symbol
10      2     reserved, 0
```

Common symbols are the assembler's `common` and the compiler's
uninitialized globals: the linker allocates them in the data segment,
aligned to `align`, after all `.bss`, and any definition in an object
beats a common.
A definition in code does not: `ld` refuses a name that is a common in
one object and code in another, whichever comes first.

### Relocation (12 bytes)

```
0       2     off, offset in the section's contents
2       2     sym, symbol index
4       4     addend, signed
8       1     type
9       1     sec, section index the field is in
10      2     reserved, 0
```

| type | name | field | value |
|---|---|---|---|
| 1 | `R_ABS16` | word | `S + A`, an offset in the symbol's segment |
| 2 | `R_REL8` | byte | `S + A - P - 1` |
| 3 | `R_REL16` | word | `S + A - P - 2` |
| 4 | `R_SEG16` | word | the selector of the symbol's segment |
| 5 | `R_ABS8` | byte | `S + A` |

`P` is the **address of the field** in its segment; `S` is the symbol's
address in *its* segment; `A` is the addend. Because each segment starts
at offset 0, these are offsets, not physical addresses. The addend is in
the relocation and not in the field, so the field is written once, by the
linker, and no relocation needs to be undone to be redone.

The assembler writes `R_SEG16` for a `seg SYMBOL` expression and for the
segment half of a far `call` or `jmp`, `call far f:0`, whose offset half
must be a constant. It therefore supports far pointers such as
`dw _f, seg _f`, and `seg SYMBOL` may also be used as a `push` or `mov`
immediate. In an object, the relocation is independent of the machine
instruction or data item containing it.

Without a selector option, the linker writes the symbol's image segment
number. `ld -S base` instead resolves the field to
`base + 8*n + A`, where `n` is the image segment number and `A` is the
relocation addend. This is the protected-mode selector for a GDT with one
descriptor per image segment; `base` must be an aligned 16-bit selector.
The image segment records themselves continue to identify segments by
number.

## 3. What the assembler resolves itself

An expression is a constant and at most one symbol. The assembler
resolves, with no relocation, anything whose value cannot change when the
section is placed:

- a branch whose target is in the same section (both offsets move
  together), which is what makes short jumps and 127-byte range checks
  possible at assembly time;
- a word that holds a symbol's offset when the symbol is in the same
  section as the word (`dw L1` inside `.data`);
- any expression with no symbol at all (`equ` values, `$ - $$`).

Everything else gets a relocation, including a local label named from
another section, because that section may be placed anywhere.

## 4. Image

What the linker writes for a loader that sets up protected-mode segments
(`-f image`). One record per segment, then the contents, in record order.

```
offset  size  field
0       8     magic, "B286EXE\0"
8       2     version, 1
10      2     nseg
12      2     entry segment number
14      2     entry offset
16      20*nseg  segment records
```

### Segment record (20 bytes)

```
0       2     number, 0..nseg-1; a selector is this number (section 5)
2       2     flags: 1 alloc, 2 exec, 4 write, 8 bss
4       4     size, bytes in memory, bss included
8       4     filesz, bytes in the file: size without the bss
12      4     off, file offset of the contents; 0 for a bss segment
16      4     load, the physical address the loader copies it to
```

The data segment is written as one record whose `filesz` is its
initialized part: the loader copies `filesz` bytes and zeroes the rest.
Each nonempty payload starts on a 512-byte boundary, so a stage-1 loader
can pass complete sectors directly to the BIOS without reading through an
unrelated segment. A record with `filesz` zero has `off` zero.

After the last payload comes the symbol table, which no loader reads:
at the next 512-byte boundary, one 8-byte entry for each global symbol,
`nlist.h`'s file form (a long offset into the strings, a type byte, the
segment number where `a.out` has the overlay, and the value, an offset
in that segment); then the strings, after a long that counts itself and
them; and, as the file's last 16 bytes, a trailer: `"B286SYM\0"`, the
table's file offset and its size in bytes, both long.  `nlist(3)` and
`ps` read a kernel's image this way.

Code segments come first, then the data segment; code segments are
exec-only and the data segment is read/write, so a code segment cannot
overwrite the data. `entry` is a segment number and an offset in it, not
a physical address.

## 5. Segments and selectors

A segment's **number** is its index in the image. The kernel's GDT has
one descriptor per image segment, in the same order at a fixed base, so
number *n* is selector `SEL_SEG_BASE + 8*n`. Kernel links use
`ld -S SEL_SEG_BASE`: `R_SEG16` fields then contain selectors ready for
the GDT. Omitting `-S` leaves the historical segment numbers in the
fields, which is useful for inspecting an image or for a loader that has
not opted into a fixed GDT base. A program's selectors are fixed too
(section 6).

The linker's default is the user model: one code segment, one data
segment (`-f image` numbers 0 and 1; `-f flat` writes them as two
files). The kernel's middle model is a recipe:

```
# comment
segment 0 code
segment 1 code
module kernel/init_main.o 0
module kernel/ufs_bio.o 1
```

Every object not named goes in segment 0. A data reference is always
allowed: there is one data segment and it is in DS for every code
segment.

**Calls between segments.** A direct near call across a code-segment
boundary is redirected to a linker-generated 11-byte thunk in the
caller's segment. The thunk pushes a far return to a local continuation
and jumps through a selector:offset pointer in the shared data segment to
the callee's far entry in the callee's segment: 6 bytes, which push the
callee's address and jump to a 110-byte routine the segment has once.
That routine moves the far return and the caller's near return into a
shadow frame indexed by `_xcall_depth`, and enters the callee so that it
sees its arguments where a near callee does (`[bp+4]`) and returns to the
routine's second half, which puts the three words back and returns far;
the thunk's continuation makes the original near return. Every register
but the flags is kept, `bx` and `cx` included (`bx` is saved in the
frame), because the runtime helpers (`lmul` and the rest) promise c1
that, and segment 1 calls them in segment 0 through this path.

The shadow state is `_xcall_depth` and, after it, `_xcall_frames`, frames
of 8 bytes (far IP, far CS, near return, `bx`). `ld` generates 256 of
them in the data segment, unless an object defines the two symbols, as the
kernel does to keep its own 40 in its u area (`sys/ia16/locore.asm`);
they are a process's state, and a context switch saves and restores them.
A crossing past the last frame executes `int 3`. There may be 512 callees
and 512 thunks. The thunks, the far entries and their sizes appear in
`ld -m`.

**Function pointers are segment-0 offsets.** A pointer is 16 bits, so it
can only be an offset in one segment, and the call through it is made in
whatever segment the caller is in. The linker makes both ends agree: the
address of a function in another segment, wherever it is taken (in code,
`mov ax,_f`, or in a table, `dw _f`), is resolved to a segment-0 thunk
for it, so every function pointer is a segment-0 address; and a module
that calls through a pointer (its section has **icall**) may only be
placed in segment 0, where those addresses mean what they say. A module
in another segment that breaks this is refused at link time, as is the
address of a non-global function there (it has no thunk to stand for
it). The rule is by name: a symbol that begins with `_` is a C function;
the compiler's own labels (`L12`, the targets of a switch table, which is
in the data segment) are offsets in their module's segment and may be
used only by that module. Relative branches and jumps across segments
are refused: only direct near calls receive generated bridges.

A module that calls through pointers can be placed elsewhere if it is
assembled with `as -m`. Each such call (`call ax`, `call [bx+4]`) then
becomes `mov bx,<operand>` and `call ___icall`, a direct call to a
`jmp bx` that is linked into segment 0 (`sys/ia16/locore.asm`), and the
section is not marked **icall**. The linker bridges the direct call like
any other, so the call through the pointer is made from segment 0, and the
function returns by way of the bridge. A call that crosses this way takes
a shadow frame, and a second one if its target is itself outside segment
0.

So the kernel's recipe (`sys/Makefile`, `SEG1`) puts in segment 1 only
modules that make no call through a pointer; `bdevsw`, `linesw`,
`sysent` and a callout's function work from wherever they were filled in.

`tools/run286/imageboot.asm` reads the `imageload.asm` stage and the
B286EXE payload. With `-l` the linker declares the segments' load addresses
one after another from there, each on a 4K boundary. The payload is read
to 0x60000, so they must end below that. The stage 2 copies every record to
its declared physical load address, zeroes the remainder, creates the ordered GDT at selectors
`0x18 + 8*n`, and far-jumps to the image entry. `run286.py --image` uses
this path, and the assembler test checks that both loader stages build
identically with nasm and this project's `as`.

## 6. Executable and flat output

`-f aout` writes a 2.11BSD separate I&D executable, the 0411 format the
kernel's `exec` reads (`sys/h/exec.h`): the 16-byte header of eight
words (magic `0411`, text size, data size, bss size, symbol size 0, entry,
the data address of the floating-point helpers' state or 0, and flag 1, no
relocation), then the text, then the initialized
data, each padded to an even size. It is for the user model, one code
and one data segment; the data starts at offset 0 of its segment, as on
the PDP-11, and the program's text at offset 0 of its own.

The seventh word, unused on the PDP-11, is `fltstate`'s address in a
program that links `lib286/float.s`; the kernel saves the 100 bytes there
around a signal handler (ABI.md §8).  `ld` refuses a link in which
`fltstate_end` is not 100 bytes further on.

With a recipe (`-T`) that puts modules in further code segments, up to
three, it writes 0431, upstream's overlaid separate I&D: `struct ovlhdr`
(the largest further segment, then fifteen sizes) follows the header,
`a_text` is segment 0's size, and the others' text follows it, then the
data.  They are all in core at once.  Selector fields then hold the
program's selectors: 0x0b for code segment 0, 0x7b, 0x83 and 0x8b for
segments 1 to 3, 0x13 for the data (`sys/ia16/machine.h`).

The file is made executable, as far as the umask lets it.

`ld` defines the classic ends for a program that refers to them and does
not define them itself: `_etext`, the end of code segment 0; `_edata`,
the end of the initialized data; and `_end`, the end of the bss and
commons, which is where `sbrk` starts the break.

## 7. Archives

An argument that begins `!<arch>` is an archive in the common format, as
the host's `ar` and 2.11BSD's write it: 60-byte member headers, BSD's
`#1/len` long names and GNU's `name/` ones, and members padded to an
even offset. A `__.SYMDEF` member (a ranlib index) is skipped: `ld` finds
what a member defines by reading it. A member is linked if it defines a
global, or a common, that a linked object refers to and nothing linked
defines; that is repeated until no more members are wanted, so archives
may come anywhere on the command line and in any order, and need no
index or `lorder`. A linked member is an object like any other, named
`archive(member)` in messages. `cc/ld/test/ldtest.py` checks the choice.


`-f flat` writes the segments as separate files, for a loader that only
needs them contiguous — the test harness boots `OUT.text` at one segment
and `OUT.data` at another. `-f bin` in the assembler is the same idea for
a single section, and `org` makes its addresses absolute from the start.
