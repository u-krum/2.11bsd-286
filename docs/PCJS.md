# Running on PCjs

[PCjs](https://www.pcjs.org), Jeff Parsons's emulator of the IBM PCs, in
JavaScript, runs the system on its model of the PC AT: IBM's own BIOS,
disk controller and VGA, which QEMU's `pc` is not.

## Setting up

PCjs is not part of this tree.  Check it out beside it, or say where it is
with `PCJS=`.  What is needed is some 100MB:

```sh
cd ..       # beside this tree
git clone --depth 1 --filter=blob:none --sparse https://github.com/jeffpar/pcjs
git -C pcjs sparse-checkout set tools machines/pcx86 machines/modules
```

It was run with PCjs's commit 9c2f46e and Node 26.  Nothing in it is
installed or built.

## Running

| | |
|---|---|
| `make -C sys pcjs` | serve a page at <http://127.0.0.1:8286/>, with the machine's screen and keyboard; control-C stops serving |
| `make -C sys pcjs-serial` | PCjs under Node, the console this terminal by the serial port; Ctrl-A x leaves |
| `make -C sys pcjstest` | the boot test (`sys/test.script`) under Node |
| `make -C sys pcjsdisk` | start the disk again from the built root |
| `make -C sys pcjs-install-kernel` | put the new kernel on the disk as `/unix` (this runs QEMU) |

As with `make -C sys run`, the system comes up single-user; control-D goes
multi-user, and `halt` syncs the disk.

In the browser the processor runs at the AT's 8MHz, and the system's clock
is true.  The button beside the screen asks for twice the speed, and each
doubling makes the clock run that much faster than real time, since PCjs
drives the timers from the processor's cycles; when the machine cannot
keep up it goes back to 8MHz.  (PCjs's `scaleTimers` would keep the clock
true, but the BIOS fails its start-up checks with it above 8MHz, and
changing the speed once the kernel is running stalled it.)

What the system writes to its disk is in the page, and is lost when it is
reloaded.  Under Node the disk, `sys/build/pcjs.raw`, keeps
what is written, but only as the run ends: a run killed with `kill -9`
loses it.

## Putting it on a web server

`make -C sys pcjs-site` writes `sys/build/pcjs-site`: the page and every
file it asks for, with a new disk.  They are plain files, and their
addresses are relative, so the directory can be copied anywhere a web
server or CDN serves it from; the page is its `index.html`.  The disk is
21MB, mostly zeros: have the server compress `.img` files if it can.

`make -C sys pcjs-docker` puts the same files in an nginx image
(`tools/pcjs/Dockerfile`), named `bsd286-pcjs` or as `PCJSIMAGE=` says, run
with:

```sh
docker run --rm -p 8286:80 bsd286-pcjs
```

and then <http://127.0.0.1:8286/>.  (`DOCKER=podman` if that is what is
installed.)

Before publishing it: the two `.json5` files are IBM's BIOS and VGA ROMs,
which PCjs's MIT license (`LICENSE.txt`, copied too) leaves out: it covers
PCjs's own work, not what others made and PCjs keeps for the record.

## The machine

An IBM PC AT (5170) with the BIOS of 15 November 1985, an 80286, 4MB, IBM's
VGA, two 1.44MB floppy drives, a 20MB disk and COM1, with no coprocessor
and no network card.  `tools/pcjs/machine.mjs` describes it to Node, and
`tools/pcjs/index.html` to the browser, in the form PCjs's page templates
would make: PCjs's machine XML files need XSLT, which browsers are
dropping.  The browser's is PCjs's compiled release 2.30, and Node's its
source modules.

The kernel boots from a floppy made of it (`tools/run286`), as in QEMU.

## The disk

The AT's controller takes a cylinder, head and sector, and the disk must be
one of the BIOS's drive types.  PCjs's is type 2, 615 cylinders, 4 heads
and 17 sectors:

| partition | sectors | |
|---|---|---|
| a | 28672 | root, 14MB, about 4MB of it free |
| b | 8192 | swap |
| d | 4956 | room for another file system |

Building the system from its sources on it (README) needs more room than
this.

## What the kernel needed

None of this has been tried on real hardware.

- **Cylinder, head and sector** (`sys/ia16/ata.c`).  The AT's controller
  does not know IDENTIFY and takes no LBA.  A drive that gives no size to
  IDENTIFY is now addressed by the geometry in the BIOS's fixed disk
  parameter table (interrupt vector 41h), which the controller is told with
  INITIALIZE DRIVE PARAMETERS.  QEMU's disk is still addressed by LBA.
- **A busy drive at its interrupt** (`ata.c`).  PCjs's controller says BUSY
  on the first read of its status between a read's sectors, as IBM's first
  AT BIOS expects.  The driver waits briefly rather than ignore the
  interrupt.
- **The serial port** (`sys/ia16/cons.c`).  It was looked for with the
  scratch register, which an 8250 does not have, so the console went to the
  screen.  The line control register is used instead.

## Testing

`make -C sys pcjstest` is the QEMU boot test with this disk's sizes put in:
the `@...@` words of `sys/test.script`, among them `systest`'s arguments.

One of `systest`'s checks sends a program a signal over and over while it
computes in floating point.  It sent them about every clock tick, which at
8MHz is faster than the handler runs, so the computation never went on; it
now sends one every 50ms.
