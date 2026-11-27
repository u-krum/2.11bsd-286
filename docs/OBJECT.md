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
2       2     flags: 1 alloc, 2 exec, 4 write, 8 bss
4       4     size, bytes
8       4     off, file offset of the contents; 0 for .bss
12      2     align, a power of two
14      2     reserved, 0
```

A `.bss` section has a size and no contents; the linker gives it space
after `.data` in the data segment and the loader zeroes it.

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

`R_SEG16` writes the symbol's segment *number* in the image (section 4),
not a selector; section 5 says how one becomes the other. The assembler
writes one only for the segment half of a far `call` or `jmp`, `call far
f:0`, whose offset half must be a constant. Naming a symbol's segment and
its offset together, which a far pointer to a function in another segment
needs, is not in the assembler yet: the stub pair (section 5) is its
first user.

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

Code segments come first, then the data segment; code segments are
exec-only and the data segment is read/write, so a code segment cannot
overwrite the data. `entry` is a segment number and an offset in it, not
a physical address.

## 5. Segments and selectors

A segment's **number** is its index in the image. The kernel's GDT has
one descriptor per image segment, in the same order at a fixed base, so
number *n* is selector `SEL_SEG_BASE + 8*n`. The linker writes the number
(`R_SEG16`, section 2) and knows nothing of `SEL_SEG_BASE`; whatever uses
it as a selector (the stub pair, or the loader relocating it) adds the
base and multiplies. The loader fixes the base; user programs never see a
number, because they have one code and one data segment.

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
segment. A **code reference between segments is an error**, a jump or
call or the address of a function taken in code: c1 emits near calls,
and a near address is an offset in the segment that uses it. A function's
address in data is not refused, because the linker cannot know which
segment's code will use it; `docs/ABI.md` section 1 requires a table of
function pointers to share a segment with the functions it names. A call
across needs the stub pair of the earlier port
(`old-bsd-port/docs/PORT.md` section 3.1.3), which the linker will
generate — until that exists it refuses rather than mislink.

## 6. Flat output

`-f flat` writes the segments as separate files, for a loader that only
needs them contiguous — the test harness boots `OUT.text` at one segment
and `OUT.data` at another. `-f bin` in the assembler is the same idea for
a single section, and `org` makes its addresses absolute from the start.
