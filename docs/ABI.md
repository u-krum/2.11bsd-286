# The 286 C ABI

What the retargeted 2.11BSD compiler emits, and what the assembler, linker,
libc, kernel and hand-written assembly must agree with. Where this differs
from the PDP-11's ABI, the PDP-11's is shown alongside, because c0 and c1
were written for it and every difference is a change in one of them.

Decided 2026-11-27. The three choices that were open, and what was chosen:

| | chosen | instead of |
|---|---|---|
| floating point | IEEE format, operations as helper calls | 80287 code with a kernel emulator; leaving it out |
| `long` in memory | low word first | the PDP-11's high word first |
| assembly | a subset of nasm syntax | the PDP-11 `as` conventions |

## 1. Memory model

- **User programs: small model, separate code and data.** One code segment
  of up to 64K and one data segment of up to 64K, like 2.11BSD's `cc -i` on a
  PDP-11 with separate I and D space. `SS = DS = ES` always, so the address of
  an automatic is an ordinary data pointer.  Programs with more code are to
  have the kernel's middle model (docs/MEDIUM.md; not yet built).
- **The kernel: middle model, without the compiler knowing.** Several code
  segments share the one data segment, and only `CS` ever changes. The
  compiler emits near calls only; a call that crosses a segment goes through
  a stub pair the build generates (the earlier port's `docs/PORT.md` §3.1.3).
  Function pointers stay near, so a table of them and the functions it names
  share a segment (§3.1.6 there).
- **Every pointer is 16 bits**, data or function: an offset in `DS` or in the
  caller's `CS`.

## 2. Data

Sizes and alignment are the PDP-11's, so every structure has the size and
member offsets 2.11BSD's sources were written against.

| type | size | alignment | notes |
|---|---|---|---|
| `char` | 1 | 1 | signed, as on the PDP-11 |
| `unsigned char` | 1 | 1 | |
| `int`, `short`, `unsigned` | 2 | 2 | `short` is `int` (c0 treats it so) |
| pointer | 2 | 2 | |
| `long`, `unsigned long` | 4 | 2 | **low word first** |
| `float` | 4 | 2 | IEEE single |
| `double` | 8 | 2 | IEEE double, **low word first** |
| structure | rounded up to 2 | 2 | members aligned as above; bit-fields as upstream |

Word order is the one real change from the PDP-11 and it is the x86's own:
the low word of a `long` is at the lower address, and so are the low words of
a `double`, so a value is laid out as a little-endian 32- or 64-bit integer.
Nothing needs PDP-11 data read as-is: the 286 gets new file systems from its
own tools. What depends on the order in upstream code (`hiint`/`loint`, PDP-11
assembly that reads a `long` argument a word at a time) is changed as it is
ported, as the earlier port's `docs/PORT.md` §3.2 lists.

Floating point is IEEE because the host compiler is IEEE too, so a constant
is converted to exactly the same bits by the cross compiler and by the native
one. That removes the one difference the PDP-11 comparison could not: the
host's 53-bit doubles against the PDP-11's 56-bit ones.

**`unsigned long` is less unsigned than in C today**, because the compiler
is 2.11BSD's and does what the PDP-11's did:

- Mixing `long` and `unsigned long` gives the type of the **left** operand:
  `l / ul` divides signed, `ul / l` unsigned.
- A cast to `long` of an expression of unsigned longs retypes the
  expression itself, so `(long)(a / b)` and `(long)(a % b)` divide signed,
  and so does `(long)(a /= b)`. A second cast in between does not help.

Where the operation must be unsigned, assign its result to an
`unsigned long` variable and cast that. `int` and `unsigned` divide as
expected under a cast.

## 3. Registers

c1 numbers its registers; on the PDP-11 the number was the register's name.
On the 286 each number names one register:

| c1 | 286 | role | across a call |
|---|---|---|---|
| r0 | `ax` | scratch; `int` and pointer result; `mul`/`div` operand | not kept |
| r1 | `dx` | scratch; high word of a `long` result; `mul`/`div` | not kept |
| r2 | `cx` | scratch; variable shift count, as `cl` | not kept |
| r3 | `bx` | the address register: holds no value between operations | not kept |
| r4 | `si` | `register` variable | kept |
| r5 | `di` | `register` variable | kept |
| — | `bp` | frame pointer (the PDP-11's `r5`) | kept |
| — | `sp` | stack pointer | kept |
| — | `ds`, `es`, `ss` | the data segment, always | kept |
| — | direction flag | clear, always: string instructions count up | kept |

Consequences for c0 and c1:

- **Two register variables, not three.** c0's `goodreg()` gives out r5 then
  r4 (`di`, `si`); a third `register` declaration becomes an automatic, as a
  fourth did on the PDP-11. Only `int`, `unsigned` and pointer variables go in
  registers, as upstream: `si` and `di` have no byte halves.
- **Three scratch registers, always.** On the PDP-11 an unused register
  variable's register was also scratch. Here `si` and `di` are register
  variables or nothing, because neither can hold a byte, so c1's `nreg` is
  never more than 2. The PDP-11 had two scratch registers once all three
  register variables were in use, so c1 already copes with three.
- **`bx` is never given a value.** On the PDP-11 any register could hold a
  pointer that was then dereferenced; on the 286 only `bx`, `si`, `di` and
  `bp` can. If `bx` were an ordinary scratch register, every table entry
  that addresses through a computed pointer would have to work around
  whatever value `bx` might be holding, so instead it holds none: a
  pointer is computed in a scratch register, moved to `bx`, and used
  straight away. Register variables, being `si` and `di`, are base
  registers already, which is where most pointers in 2.11BSD's code live.
- **`mul`, `div` and variable shifts use fixed registers** (`dx:ax`, and
  `cl`), where the PDP-11 wanted an odd register or an even/odd pair. c1's
  `oddreg()` becomes the routine that steers those operations into place.
- **Bytes go through `al`, `bl`, `cl` or `dl`**, and signed widening is
  `cbw`, which only works on `al`. The 386's `movsx` and `movzx` are not
  available.

## 4. Calls

**Arguments** are pushed right to left and popped by the caller, so the first
argument has the lowest address and a K&R function can walk them, as
2.11BSD's `printf` does. Each takes a whole number of words:

| argument | words | layout |
|---|---|---|
| `char`, `int`, pointer | 1 | `char` widened to `int` |
| `long` | 2 | low word at the lower address |
| `float`, `double` | 4 | a `float` is widened to `double`, low word first |
| structure | its size, in words | copied, as upstream |

**The frame**, made by every function:

```nasm
	push	bp
	mov	bp,sp
	push	si
	push	di
	sub	sp,N		; N bytes of automatics, when there are any
```

```
	[bp+6]	second argument word
	[bp+4]	first argument word		c0's STARG, unchanged at 4
	[bp+2]	return address
	[bp+0]	caller's bp
	[bp-2]	caller's si
	[bp-4]	caller's di			c0's STAUTO: -4, was -8
	[bp-6]	first automatic
```

The PDP-11's `csv` saved `r4`, `r3` and `r2` and kept a word for the
overlay number, which is why its `STAUTO` was -8.

**The return** is `jmp cret`, as on the PDP-11. `cret` is one shared
epilogue, linked once into each code segment:

```nasm
cret:	lea	sp,[bp-4]
	pop	di
	pop	si
	pop	bp
	ret
```

**Results:**

| type | where |
|---|---|
| `char`, `int`, pointer | `ax` |
| `long` | `dx:ax`, `dx` the high word |
| `float`, `double` | `dx:cx:bx:ax`, `dx` the highest word (a `float` result is returned as a `double`) |
| structure | copied to a static buffer, its address in `ax`, as upstream |

The struct convention is upstream's and is not reentrant, as it was not on
the PDP-11.

## 5. Arithmetic the 286 does not have

- **`long` addition, subtraction, comparison, shifts and logic** are inline,
  with `adc`, `sbb` and `rcl`/`rcr`.
- **`long` multiplication, division and remainder** are helper calls, with
  upstream's names, in `cc/lib286/long.s`:

  | | arguments | result |
  |---|---|---|
  | `lmul`, `ldiv`, `lrem`, `uldiv`, `ulrem` | two `long`s, `a` then `b` | `a op b` |
  | `almul`, `aldiv`, `alrem`, `ualdiv`, `ualrem` | a pointer `p` to a `long`, then a `long` `b` | `*p = *p op b`, and that value |

  They follow §4: arguments on the stack, the caller pops them, the result
  in `dx:ax`, `si`, `di` and `bp` kept. They use `ax`, `bx`, `cx` and `dx`,
  so c1 treats them as it does calls, and keeps no value in a register
  across one. Multiplication gives the low 32 bits, the same signed or not;
  division truncates toward zero and a remainder has the dividend's sign.
- **All floating point** is helper calls on IEEE values: arithmetic,
  comparison, and conversion to and from integers, in `cc/lib286/float.s`.
  As in K&R C, arithmetic is done in `double`: a `float` is widened when it
  is loaded and narrowed when it is stored.

  The 286 has no floating-point registers, so a value c1 is working with
  lives in one of four 8-byte accumulators, `fltacc+0`, `+8`, `+16` and
  `+24`, numbered like c1's registers. Every operation is a call, with the
  accumulator's address as the first argument:

  | | arguments | result |
  |---|---|---|
  | `fadd`, `fsub`, `fmul`, `fdiv` | a pointer `a` to a `double`, then a `double` `v` by value | `*a = *a op v` |
  | `fcmp` | as above | -1, 0 or 1 at `fcmpres`, a word |
  | `fneg`, `fzero` | a pointer `a` | `*a = -*a`, `*a = 0.0` |
  | `fldd`, `fldf` | a pointer `a`, a pointer `p` to the value | `*a = *p`, a `float` widened |
  | `fstd`, `fstf` | the same, reversed | `*p = *a`, a `float` narrowed |
  | `fint`, `flng` | a pointer `a` | the `int` at `fres`, the `long` at `fres` and `fres+2` |
  | `fif`, `flf`, `fulf` | a pointer `a`, then an `int`, `long` or `unsigned long` | `*a = ` that value as a `double` |

  These helpers keep every register: `ax`, `bx`, `cx`, `dx`, `si`, `di` and
  `bp` are all as they were on return, and a result c1 needs beyond that is
  in memory. That is unlike the `long` helpers above, and it is deliberate:
  c1 keeps values in `ax`, `cx` and `dx` while it works through an
  expression, and a floating-point operation can fall anywhere in one, so a
  helper that clobbered them would have to be spilled around. Pushing the
  operands and calling is all a caller has to do; `bx` carries a pointer to
  an operand, since it holds no value between code table entries (§3).

  A caller pops the arguments as §4 says: 10 bytes for a binary operation
  or `fcmp` (a pointer and the second operand); 6 for `flf` and `fulf`;
  4 for `fldd`, `fldf`, `fstd`, `fstf` and `fif`; 2 for `fneg`, `fzero`,
  `fint` and `flng`.

  Arithmetic saturates to an infinity, underflows to zero or a subnormal,
  and rounds to nearest with ties to even, as IEEE does; `cc/lib286/test/
  fptest.py` checks every helper against the host's IEEE results. What IEEE
  makes a NaN, and any operation on one, gives a single quiet NaN; `fint`
  and `flng` of a NaN or an infinity give 0. Comparison is of the values,
  with `-0` equal to `+0`. A NaN compares unequal to everything, but c1
  has only the three results, and `fcmp` answers "greater": `x > nan` and
  `x >= nan` are true, where IEEE has them false. `printf` writes `inf`,
  `-inf` and `nan`.
- **Integer division by zero** raises the processor's divide error, which the
  kernel delivers as `SIGFPE`.

## 6. Instructions

Output is **80286 code**: no 386 instruction, no operand- or address-size
prefix, no `movsx`/`movzx`/`setcc`, and no near conditional jump (a
conditional jump past 127 bytes is a short inverted one over a `jmp`). The
186's additions are allowed and used: `push imm`, `imul r,r/m,imm`, shifts by
an immediate count, `enter`/`leave`, `pusha`/`popa`.

## 7. Assembly and symbols

c1 writes a subset of **nasm syntax**, so its output can be assembled,
disassembled and run with existing tools before this project's own assembler
exists; the assembler then implements exactly the subset c1 writes.

- A C name `x` is `_x` in assembly, as upstream; c1's own labels are `L123`.
- Sections are `.text`, `.data` and `.bss`.
- External names are declared `global`; uninitialized externals are common
  symbols, as upstream's `.comm`.
- `cpu 286` heads every file, so nasm itself refuses any 386 instruction.

The object format and the linker are in [OBJECT.md](OBJECT.md): a BSD286
object of sections, symbols and 286 relocations, and a linker that places
whole modules in code segments.

## 8. Kernel and libc interfaces

### System calls

User code enters the kernel with `int 0x80`, through a DPL 3 trap gate.
`ax` holds the syscall number. The arguments are at `user SP + 2`: the
software stub is a near C function, so its return address is at the
current SP and the right-to-left argument list is immediately above it.
The trap path copies the number of words the selected syscall declares
from that user-stack address into `u.u_arg`.

On success the kernel writes the primary result to `ax`, a second result
to `dx` when the call has one, and clears carry. On failure it sets carry
and writes the 2.11BSD error number to `ax`; the C library writes that
number to `errno` and returns -1. `EJUSTRETURN` leaves the saved registers
alone. `ERESTART` moves the saved IP back over the two-byte `int 0x80`.

`fork` returns the other process's ID in `ax` to both, and `dx` says
which one this is: 1 in the child, 0 in the parent (the non-PDP-11 path
of `sys/kern_fork.c`); the wrapper returns 0 in the child. `pipe` returns
the two descriptors in `ax` and `dx`.

A caught signal is delivered through a trampoline in the program that
libc hands the kernel as `sigaction`'s first argument (the kernel's
`sigaction` takes it before the signal number, `sys/kern_sig2.c`). The
kernel (`sys/ia16/machdep.c`, `sendsig`) pushes a frame on the user
stack, the handler's arguments (signal number, code, and a pointer to
the saved context) above the context itself, and resumes the process at
the trampoline with the handler's address in `ax`. The trampoline calls
`ax`, then makes `sigreturn` with the context's address, which restores
every register and flag (and refuses a context that would set IOPL or
NT). `lib/libc/i286/sys/sigaction.s` is the reference for all of this.

The gate, the trap handler, and libc's wrappers are the only places that
know this convention. User code and kernel syscall bodies continue to use
the ordinary §4 C call ABI.

### Non-local jumps

`si`, `di`, and `bp` are callee-saved, so `setjmp` must save them along
with `sp` and the return IP. A user `jmp_buf` contains:

```
word 0  bp
word 1  sp after the call to setjmp
word 2  return IP
word 3  si
word 4  di
word 5  signal-mask low word
word 6  signal-mask high word
word 7  return CS
word 8  cross-call depth
words 9..12  the four words of the shadow frame at depth - 1
words 13..15 reserved
```

`longjmp` substitutes 1 for a zero value, restores the mask, the shadow
stack and the registers, and returns far to the saved CS and IP, so a
program of several code segments (docs/MEDIUM.md) may jump between them,
for the reason given below for the kernel's labels.  In a program of one
segment the depth is 0, and `ld` gives libc a depth word that stays so.
The signal context has the interrupted CS too (`sc_cs`, its last member):
`sendsig` runs the handler in code segment 0, and `sigreturn` goes back to
`sc_cs` if it is one of the process's, else to segment 0.

The kernel's `label_t` is eleven words:

```
bp, sp, return IP, si, di, return CS, cross-call depth,
the four words of the shadow frame at depth - 1
```

The kernel form includes the code selector because a label may be
resumed in another code segment, and the cross-segment state because the
stubs `ld` generates for calls between segments keep their returns in a
shadow stack (OBJECT.md section 5): `_xcall_depth`, and 40 eight-byte
frames in `_xcall_frames`, 322 bytes the kernel keeps in its u area and
switches with it. A `setjmp` reached through a stub has its own return
in the frame at depth - 1, which later calls at that depth overwrite
before the `longjmp`; the label keeps a copy and `longjmp` puts it back.
(Reached directly, the frame there belongs to an outer call that is
still live, and the copy is the words already there.)

### Software floating-point state and signals

The helpers' state from `fltstate` through `fltstate_end` is one
100-byte contiguous BSS range in every program that links them.  The
executable header's seventh word is its address, 0 without it (OBJECT.md
§6), and `exec` keeps that in the u area.  Delivering a signal, `sendsig`
copies the range to the top of the signal frame and sets the context's
last member, `sc_fpstate`, to the copy's address; `sigreturn` copies it
back from there.  This is a requirement, not a best-effort optimization:
a handler may perform floating point while it interrupts a floating
expression, a helper, or another helper call.  A program without the
helpers gets a frame without the copy and `sc_fpstate` 0, and a context a
program builds itself must set it, to 0 to leave the state alone.
`MINSIGSTKSZ` is 256, so that the smallest signal stack holds the frame.

`label_t`, `setjmp`, and `longjmp` do not save this range. A normal
non-local jump deliberately leaves the helper state as it was at the
jump, matching the PDP-11 behavior described below.

One consequence of §5 to keep in mind for these: the accumulators, the
helpers' results (`fres`, `fcmpres`, `fptr`) and the helpers' own work
areas are each one copy for the whole program. A signal handler that
does floating point corrupts any floating-point expression or helper it
interrupts, unless whatever delivers the signal saves and restores them,
and a `longjmp` out of one leaves them as they were. The PDP-11's
floating-point registers were shared the same way.

`cc/lib286/float.s` is linked into every program, so c1 no longer emits
the PDP-11's reference to `fltused`, which is how upstream's libc chose
the `printf` that formats floating point. Porting that `printf` needs
another way to choose, or to always include it.

- Profiling (`mcount`).
