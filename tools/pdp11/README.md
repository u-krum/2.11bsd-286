# PDP-11 reference system

A real 2.11BSD running in SIMH, used as the oracle for the host-built
compiler: the same input goes through both, and the outputs must match
byte for byte. Nothing here is part of the port; it exists only to check it.

## Setting it up

Needs `pdp11` from Homebrew's `open-simh`, and `python3`.

```sh
brew install open-simh
mkdir -p ref/pdp11/dist && cd ref/pdp11/dist
U=https://mirrors.nycbug.org/pub/The_Unix_Archive/Distributions/UCB/2.11BSD
for f in README VERSION HOWTO maketape.data maketape.c mtboot boot \
         disklabel mkfs restor icheck root.dump file6.tar.gz; do
    curl -sSfO $U/$f
done
cd ../../..
python3 -I tools/pdp11/mktape.py ref/pdp11/dist ref/pdp11/211bsd.tap
python3 -I tools/pdp11/install.py ref/pdp11        # about a minute
```

`ref/pdp11/` is ignored by git. The files are 2.11BSD patch level 431
(April 2000). `ref/pdp11/dist/SHA256SUMS` records what was downloaded on
2026-11-27.

Only the root filesystem is installed, so `/usr` is empty: `/bin`, `/lib`
(with `c0`, `c1`, `c2`, `cpp`) and `/etc` are there, but tools like `basename`,
`tr`, `sleep` and `tail` are not.  A program that needs headers is
preprocessed on the host (`user/ktest/mkexpect.sh`).

## The scripts

| | |
|---|---|
| `mktape.py` | builds the boot tape image from the distribution files, following the distribution's own `maketape.data` |
| `install.py` | drives the standalone `disklabel`, `mkfs` and `restor` from that tape onto an RA81 image, then installs the bootstrap |
| `session.py` | boots the disk single-user and runs shell commands at the `#` prompt |
| `pdprun.py` | moves a directory in by tape, runs a command over it, moves `out/` back |
| `simexpect.py` | the expect-style pty driver the others use |

## Things that cost time to find out

- The console pads every newline with DEL (`\n\r\177`). `simexpect.py`
  strips padding and carriage returns before matching, and the transcript
  keeps the raw bytes.
- The standalone menus take a single keystroke with no Return. A stray
  Return answers the *next* prompt with its default.
- `restor` loads the filesystem but not the bootstrap. Without
  `dd if=/mdec/rauboot of=/dev/rra0a count=1` the disk halts at PC 2.
- In the GENERIC kernel `/dev/rmt0` is the TMSCP drive (major 23), which
  is SIMH's `tq0`, not the TM11 (`tm0`) the install boots from. A tape
  attached to `tm0` gives `rmt0: Input/output error`.
