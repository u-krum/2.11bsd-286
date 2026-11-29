# The console

Character major 0, `/dev/console`, is the PC's own screen and keyboard: a
DEC VT100 on the VGA's text screen.

| file in `sys/i286` | what |
|---|---|
| `cons.c` | the tty, the kernel's `printf`, the bell, the serial console |
| `vt100.c` | what the output means: the terminal |
| `vga.c` | the screen: video memory and the cursor |
| `kbd.c` | the keyboard: scan codes to what a VT100 sends |

## Screen or serial port

The console is chosen at boot, by a byte of the boot sector
(`tools/run286/imageboot.asm`, offset 0x1f9, which the kernel reads at
physical address 0x7df9):

| byte | console |
|---|---|
| 0 | the screen and the keyboard |
| 1 | the first serial port, COM1, 9600 8N1 as set (115200 on the line); the keyboard types on it too |

`run286.build_image()` writes it: 0 unless asked with `serial=True`. A
machine that asks for a serial port and has none gets the screen. With the
console on the screen the serial port is left alone. Either way the
console's output also goes to QEMU's debug console, port 0xe9.

| | |
|---|---|
| `make -C sys run` | the screen, in QEMU's window |
| `make -C sys run QDISPLAY=curses` | the screen, drawn on this terminal; Esc 2 is QEMU's monitor, Esc 1 the screen again |
| `make -C sys run-serial` | the serial port on this terminal; Ctrl-A x leaves QEMU |

## The screen

The adapter is used in the 80 by 25 text mode the BIOS leaves it in; the
driver sets no mode. The BIOS data area says whether it is a colour
adapter (memory at 0xb8000) or a monochrome one (0xb0000). Only the
former has been tested. The memory is reached through a descriptor of its
own, `SEL_VGA`.

The terminal has 25 lines, one more than a VT100. The console's tty says
so to `TIOCGWINSZ`, which `vi`, `more`, `ls` and curses ask. termcap's
`vt100` says 24, so a program that goes by that alone uses the top 24, and
its initialization string (`is`) sets a 24-line scrolling region, which
`ESC [ r` or `ESC c` undoes.

What the terminal understands:

- the VT100's controls and sequences: cursor movement and addressing,
  erasing, scrolling regions, origin and wrap modes with the pending wrap
  after the last column, tab stops, the line drawing set, save and restore,
  reverse screen, new line mode, application cursor keys, and its reports
  (device attributes, status and cursor position);
- the VT102's inserting and deleting of characters and lines, and insert
  mode;
- ANSI's other cursor sequences, erasing characters, scrolling up and
  down, colours, and hiding the cursor;
- xterm's title strings and the like are read and ignored.

It does not have 132 columns (the mode only clears the screen), double
width or height lines, smooth scrolling, VT52 mode, the keypad's
application mode, or a printer. There is no scrolling back.

Bold is bright, blinking blinks, and underlined text is cyan, since the
colour text mode cannot underline (a monochrome adapter does). Characters
of 0x80 and up show as the adapter's own, code page 437; the tty passes
them only in 8-bit mode (`LITOUT` or `PASS8`).

## The keyboard

A US layout. Backspace sends DEL, the tty's erase character, and with
Control, `^H`. Alt puts ESC before a character.

| key | sends |
|---|---|
| arrows | `ESC [ A` to `D`; `ESC O A` to `D` in application cursor mode, as `vi` sets it |
| F1 to F4 | `ESC O P` to `S` |
| F5 to F12 | `ESC [ 15 ~`, 17, 18, 19, 20, 21, 23, 24 |
| Home, Insert, End, PageUp, PageDown | `ESC [ 1 ~`, 2, 4, 5, 6 |
| Delete | DEL |

The keypad types digits with Num Lock on, as the system starts, and moves
with it off or with Shift. The keyboard's lights are not set.

## Tests

`make -C sys vttest` builds `vt100.c` for the host, with an array for the
screen (`tools/vttest/vttest.c`), checks what each sequence does, and
pours random output in, checking that nothing reaches off the screen. Its
expectations are written from the terminals' behaviour as documented; they
have not been compared with a real VT100.

`make -C sys vgatest` boots the system to the screen in QEMU, types on its
keyboard and reads the screen from video memory
(`tools/run286/vgatest.py`): the kernel's messages, the cursor, the keys,
scrolling, a report, `vi`, a login and halt. It leaves a picture of `vi`'s
screen in `sys/build/vga.png`.

Neither has been run on real hardware.
