# 2.11BSD on amd64 — ABI and port decisions

The amd64 port mirrors the 80286 port's structure (`sys/ia16` →
`sys/amd64`, `docs/ABI.md` is the 286 counterpart) but not its ABI:
this is a fresh LP64 design, not a widening of the 286's. The plan of
record is `.kilo/plans/1796865833931-amd64-port-plan.md`; this file is
the contract the Phase 2+ code is written against, and it is written
*before* `trap.c` and the libc stubs so both follow it mechanically.

## 1. Toolchain and types

Host cross-compiler, no Ritchie toolchain retarget in phase 1
(self-hosting is the named follow-on): `x86_64-elf-gcc` (brew) or
clang `--target=x86_64-none-elf`, flags
`-std=gnu11 -fwrapv -fsigned-char -w -fno-stack-protector
-ffreestanding -mno-red-zone -mno-sse -mno-mmx`. `-mno-sse` is not
optional: without it GCC emits `pxor`/`movaps` for structure-zeroing
loops, which faults (#UD) before CR4.OSFXSR exists (found by probe
0.3, see §7).

| type | amd64 | note |
|---|---|---|
| int, unsigned int | 32 bit | unchanged width |
| long, unsigned long, pointers, size_t, ssize_t, off_t, time_t | 64 bit | LP64 |
| u32 / s32 (`sys/h/types.h`) | unsigned int / int | fixed-width names; on LP64 `long` would be 64 |
| daddr_t | long (64) | in-memory API type only; **on-disk fields are s32** (§4) |
| dev_t | int | major<<8 \| minor no longer fits a short reliably |
| ino_t, uid_t, gid_t, mode_t | u_short | inode numbers stay 16-bit (8192 inodes) |
| memaddr | unsigned long | a page-frame number (click) |
| label_t | 8 unsigned longs | rbx, rbp, r12–r15, rsp, rip (§2) |

`NBPG 4096`, `PGSHIFT 12`, click = page (`ctob(x) ((x)<<12)`).
`NBPW` stays `sizeof(int)` (syscall/exec layout uses int-sized words
where upstream does). `hiint`/`loint` are deleted; their two call
sites (`sys_net.c` excluded from the phase-1 build, `vm_swp.c` swap
dormant) are rewritten with shifts when those files enter the build.

## 2. Kernel-internal conventions

SysV AMD64 calling convention for kernel C. `setjmp`/`longjmp`
(`label_t` above) save the callee-saved set only: rbx, rbp, r12–r15,
rsp and the return rip. The kernel `save()`/`resume()` of 2.11BSD map
onto them directly.

The trapframe (`sys/amd64/reg.h`) is indexed from `u.u_ar0` in
8-byte slots, low address first: r15 r14 r13 r12 r11 r10 r9 r8 rbp
rdi rsi rdx rcx rbx rax, then vector, error, rip, cs, rflags, and
(for ring-3 traps) rsp, ss. The PDP-11 names R0 (rax) and R7/RIP are
kept for shared code. `psl.h` builds a `ps` value from rflags with
`PSL_CURMOD` set for ring-3 traps, as `ia16/psl.h` does.

Memory: identity map (phys == virt) for all RAM, kernel linked at
2MB. Four-level paging (CR3 → PML4 → PDPT → PD → PT); Phase 1 maps
0..4GB with 2MB leaves as the boot skeleton identity, with 4K pages
installed on demand for MMIO holes above RAM and (Phase 4) per-process
user tables sharing the kernel half. A 3-level (PAE) map is **wrong**
in long mode: the walk re-interprets PDPT entries as PML4/PDPT levels
and trips reserved-bit faults at high addresses (probe finding, §7).
`struct buf` keeps `b_phys` (64-bit phys for `B_PHYS`); `b_addr` is a
real pointer — there is no buffer window and no `seg.h` machinery.
`fork` copies pages, `exec` loads ELF64, `sbrk` zeroes new frames.
No demand paging, COW or swap in phase 1. `struct user` is *not*
limited to 1K the way the 286's `U_XCALL` check assumed; the
per-process kernel stack + u area live on USIZE (8) pages from
coremap, and the current-pointer switch is per-CPU (single CPU).

Varargs (`subr_prf.c`): `va_list` over the SysV register save area
(rdi rsi rdx rcx r8 r9 spill slots), never an `int *` walk.

## 3. System calls

Entry by the `syscall` instruction (`STAR`/`LSTAR`/`SFMASK` set in
Phase 2; `swapgs` with a per-CPU kernel stack). Convention:

- number in **rax** (2.11BSD numbering, `init_sysent.c`),
- args 1–6 in **rdi rsi rdx r10 r8 r9** (SysV order with r10 for arg4,
  as Linux `syscall` does — rcx is clobbered by the instruction),
- result in **rax**; on error rax = **−errno** (small negative),
  libc stubs convert: `if ((unsigned long)rax >= -4095UL) { errno =
  -rax; rax = -1; }`,
- a syscall interrupted by a signal returns −EINTR unless the kernel
  restarts it: restart sets the frame's rip slot back to the
  user rip the `syscall` instruction saved in rcx (no adjustable
  `rip -= 2` trick; `syscall`'s return rip is rcx, not on a stack).

`ptrace` (`sys_process.c`) is stubbed `EINVAL` in phase 1, following
the `ucall` precedent — its word-index arithmetic over `struct user`
does not survive LP64 and is not on the boot path.

## 4. On-disk formats (unchanged byte layouts)

The filesystem format is 2.11BSD's, byte for byte: 1K blocks, 64-byte
dinodes, 446-byte superblock, 216-byte disklabel. What changes is
only how C types spell the fields, so an LP64 compiler's padding and
`long` width cannot move them:

- block numbers and times in `struct fs` are `s32`, the struct is
  `packed` (the 286 lays `fs_fsize` at byte 2; natural amd64
  alignment would pad it to 4);
- `dinode`: `ic_size` and the three times are `s32` (via
  `ic_off_t`/`ic_time_t`), `di_addr` is `s32[7]` — natural alignment
  then reproduces every offset (size@8, addr@12, times@52..60);
- `disklabel`: `u_long` fields are `u32` (`dl_long_t`), `partition`
  included — all offsets land naturally;
- `stat` keeps a 32-bit layout (size/times `s32`, dev `int`);
  `acct`'s `ac_btime` is `s32`;
- `NINDIR` is `DEV_BSIZE/sizeof(s32)` = 256 on amd64.

`sys/header-smoke64.c` asserts every offset at compile time and
`tools/checkfs64.py` reads an `mkfs211.py` + `disklabel.py` image by
exactly those constants (Phase 1 gate, passing). In-core `ic_size`
being `s32` caps files at 2GB; the 120MB disk cannot grow one.

## 5. Signals

`sendsig` builds, on the user stack, a `struct sigcontext`
(all GPRs, 64-bit — plus mask and onstack state) with the handler
address in rax and the trampoline's `sigreturn` (syscall 103) as the
return path: libc's trampoline calls `*rax` with rdi = signo, rsi =
0 (no siginfo in 2.11BSD), rdx = &context, then issues `sigreturn`.
`sigreturn` restores registers and **validates privilege**: the
saved rflags must have IOPL 0 and PSL_CURMOD-only ring bits clear,
rip must be canonical user code, excluding the kernel half —
a process chooses its own pc (the 286 lesson), so the kernel checks
it. Floating-point state: amd64 has no 286-style software FP state;
`sc_fpstate` stays 0 in phase 1 (SSE state across signals is a
Phase 4+ question, and kernels built `-mno-sse` may not need it).

## 6. Console, disk, boot

- Boot: Multiboot2 (ELF64 kernel linked at 2MB, 32-bit entry stub
  builds page tables and enters long mode). **QEMU `-kernel` does
  not load ELF64 Multiboot2 kernels** (`Error loading uncompressed
  kernel without PVH ELF Note` — empirical, §7); the test path is a
  GRUB i386-pc disk/ISO image (`multiboot2 /boot/kernel.elf`), which
  the probe uses. `run64` will boot that image.
- Console ladder: VGA text if the bootloader/firmware set one
  (default GRUB BIOS → 80×25 at 0xB8000, Multiboot2 FB tag pitch
  160 / 80×25), else kernel-programmed 132×43 CRTC (mechanism open,
  §7), else 80×25, COM1 always available (`console=serial` cmdline),
  debugcon 0xE9 mirrors boot output. `TIOCGWINSZ` reports the real
  geometry. Cursor is programmed through CRTC 0x3D4/0x3D5.
- Disk: AHCI single port, polled completion in phase 1 (q35 routes
  interrupts via IOAPIC; no ACPI parsing yet). PCI class 01:06:01,
  BAR5 MMIO (4K-mapped above RAM), command list/table/PRDT from
  coremap-aligned identity memory, READ/WRITE DMA EXT, FIFO queue
  and watchdog in `hd.c`'s shape. Majors unchanged from ia16:
  block 1 / char 3 = disk, so `user/proto` device nodes carry over.
  Disk: 120MB, `a:204800:0:2.11BSD b:8192:204800:swap
  c:245760:0:unused d:32768:212992:2.11BSD` (512-byte sectors).
- Interrupts: single CPU, legacy 8259 + PIT 100Hz (`LINEHZ 100`).
  `spl*` = CLI/STI levels. CMOS `toyclk` ports from ia16.

## 7. Phase 0 probe findings (tools/probe64, all empirical)

- **0.1 PASS**: Multiboot2 + long mode via GRUB ISO on q35: serial
  and VGA text (0xB8000 scrape) both show output from 64-bit C.
  Two gotchas: (a) `.equ` absolute symbols for page tables assemble
  to garbage `movabs` addressing — use real labels + register
  addressing; (b) QEMU `-kernel` rejects ELF64 Multiboot2 (above).
- **0.3 PASS**: PCI scan finds 8086:2922 at bus0 dev3, BAR5
  0xfebd5000; IDENTIFY gives `QEMU HARDDISK`, 32768 LBA48 sectors
  (word 83 = 0x7400); DMA READ sector 0 returns the marker pattern;
  WRITE/READ round-trip at LBA1 compares clean. AHCI facts that
  bit: FIS goes at cmdtable offset 0, PRDT at 0x80; stop the port
  (PxCMD.ST=0, wait FR=0) before rewriting PxCLB/PxFB; the port
  arrives already running (PxCMD 0xc017) — GRUB/BIOS touched it.
- **0.2 partially open**: requesting a framebuffer via Multiboot2
  header tag type 5 makes GRUB i386-pc 2.12 abort (`error:
  unsupported tag: 0x8`) and boot nothing. Without the request,
  GRUB hands us an 80×25 text framebuffer tag at 0xB8000 which the
  probe writes and cursors correctly. 132×43 remains: kernel CRTC
  programming with an 8px-class font (43×16px = 688 scanlines
  exceeds classic timings). The ladder above is the design; the
  132×43 rung is unproven on QEMU stdvga and must not block boot.
- **SSE**: see §1. **4-level paging**: see §2.
- `PxSSTS` reads 0x113 and `PxTFD` 0x50 with a device present;
  `PxCMD` before init is 0xc017 (ST|FRE already set).

## 8. Phase status

Phase 0 probes pass (0.2 recorded best-available). Phase 1 header
sweep + smoke64 + cross-read gate done (this document is the ABI
gate for Phase 2). Phase 2 gate reached: locore entry, IDT/trap
report, PIC/PIT clock, startup() coremap seeding, generated
param.c/ioconf.c, SysV-varargs printf (subr_prf vprf), and
init_main's main() running its table-init chain to mountfs()'s
failure panic (`panic: iinit`) for want of the AHCI driver
(`make -C sys -f Makefile64 run64`); `sweep64` compiles 65/68
sys/sys files LP64 (networking and vm_swp excluded by plan). Phases 3 (serial console), 4 (vm64, syscall,
ELF exec, fork, signals), 5 (AHCI) and 6 (userland) are done far
enough to boot multiuser to an interactive shell on the serial
console: real `sbin/init` runs the trimmed `user/amd64/rc`, forks
`libexec/getty` on `/dev/console`, and `bin/login` (root, empty
password from `user/amd64/passwd`) execs `/bin/sh`; core utilities
(cat/cp/mv/rm/mkdir/rmdir/ln/chmod/chgrp/date/pwd/kill/sync/tee/
who/ls/test/stty/echo/true/false/sleep/tty/basename/cmp/dd/df/du/
grep/od/pr/tar/nice/time/find/xargs/sort/diff/ps/tsort/m4/expr/
ed/sed/su/hostname/pagesize/mail/size/nm/passwd (passwd uses a
no-DBM makedb: master.passwd is the flat file our getpwnam reads),
printf, awk (grammar/lexer adapted at build time by
tools/mkawkgram.py + tools/mkawklex.py: %union-typed values for
bison, flex for the V7 lex dialect), chpass (same no-DBM makedb
as passwd), make (gram.y action syntax modernized for bison;
builtin rule lines copied out of rodata before mutation), ar
(archive.c ranlib-index writing is a.out-format; the plain
q/t/x/p operations are format-identical), usr/bin touch/uniq/comm/rev/sum/cal/id/join/look/tr/split/uname, mount/umount/
mknod/fsck/newfs/mkfs; find bigram/code + diffh helpers in the
libexec dirs; AF_UNIX datagram sockets are in (uipc linked,
INET still off) and rc starts `syslogd` on /dev/log with klog
messages flowing to /var/log/messages) are built from upstream
sources into the rootfs; `/dev/mem`, `/dev/kmem`, `/dev/null` and
`/dev/entropy`
are real (amd64/mem.c), raw disks work through a bounce-buffer
physio (`sys/amd64/physio.c`: buffer-cache blocks, DEV_BSIZE
read-modify-write), and rc starts
the upstream `update` daemon (setitimer wrappers in libc), so
delayed writes reach disk within 30s with no manual `sync`.
`tools/run64.py` (default:
login as root, `echo hello-amd64`, variable probe, `ls /`, `who`)
reports SHELL PASS. Verified additionally: shell `exit` returns
to a fresh getty login prompt; a file written in one boot reads
back in the next boot on the same disk image both after `sync`
and sync-free (via `update`); login's "Last login" line and `who`
print correctly (`vfmt` now consumes `*` width/precision, and
crt0 exits through libc `exit()` so buffered output flushes);
local `date` is correct (PST from the configured kernel tz;
named `TZ=` values work two ways: TZif files generated by
`tools/mktzif.py` into `/usr/share/zoneinfo` (UTC/GMT/US zones/
CET/London/Tokyo, old-format headers ctime.c reads), and POSIX
TZ strings parsed in ctime.c as a fallback (`UTC`, `EST5`,
`PST8PDT,M3.2.0/2,M11.1.0/2` verified)).
Regression gates green: amd64 clean build, `sweep64` (66/68),
`checkfs64`, `probe64`, and the i286 `header-smoke` + full kernel
build. Remaining: VGA/keyboard console (A0.2 ladder), fuller
libc/utilities (inetd waits on INET). Ring-3 #PF/#UD now
deliver SIGSEGV/SIGILL to the process (trap_common swapgs's for
ring-3 like syscall_entry) instead of halting the kernel — a
latent Bourne-sh allocator crash on some exits now kills only
the shell and getty respawns (its root cause in blok.c's
sentinel arithmetic is still open; setbrk.c's implicit-int
sbrk() truncation is fixed). Known remaining defect: after
~40 execs in one boot, execve starts failing ENOMEM at the
args-buffer allocation with the coremap segment list reading
as all-zero entries (CMAPSIZ raised to 65536 and malloc taught
to skip zero-size entries postpones it; the zeroing writer is
still unidentified — a reboot (or the single-user fallback)
recovers cleanly. Also fixed: elfload and kern_exit
freed shared text frames for ELF images (skip was 0 instead of
vm64_textpages), corrupting the parent's text and the coremap;
and libc pwfield() zeroed
the colon before computing its advance, so every field after an
empty one repeated it (gid/gecos/home read back wrong), and
wait1 copied 4 bytes from the short P_xstat (struct padding
garbage leaked into caller status words, breaking chpass's
raw-status check). SSE works in ring 3 after all: the
stub set CR4 bit5 (PAE), not OSFXSR (bit9) — pxor faulted #UD
until `orl $0x220` + CR0.EM/TS clear + fninit. %f/%e/%g live in
an SSE-built printf TU (user/amd64/printf.c: vfmt/fmt_float/atof);
the rest of libc stays -mno-sse.
AF_UNIX lessons: `struct socket` (144B) no longer fits an mbuf
(MLEN 102) on LP64, so soalloc uses coremap malloc on amd64;
`stackbas()` now shifts by PGSHIFT and elfload sets u.u_ssize
(1 page otherwise made sendsig SIGILL every caught signal past
~1 page of stack — syslogd died on its first SIGHUP reload).
`ps` works via
an ELF64 `.symtab` walk in its `nlist()` (kernel installed as
`/unix`; comm-only command display — the PDP stack walk is
guarded out, and ps's own comm reads stale from its home frame).
`alarm()` is real now (setitimer-based;
login's 300s prompt timeout arms correctly). tar works via a
minimal libc scanf family (%o/%lo/%s etc.) + `system()`; the
wait4 status copyout now uses `sizeof(int)` (was
`sizeof(uap->status)`, an 8-byte overrun on LP64 that stack
locals after the status word could not survive).

Lessons recorded: kern_sig2.c's sigaction args are
`{sigtramp, signum, nsa, osa}` (ia16 hidden first stack arg), so
the amd64 libc wrapper must pass the trampoline as arg0. Passing
it fourth made every user `sigaction`/`signal` fail EINVAL,
leaving SIGHUP at SIG_DFL: getty then died on its own vhangup
and init respawned it forever (visible as repeated `sleep(2)`
select timeouts, then init's 30s backoff). Class fix: amd64
syscall args arrive one per 8-byte `u_ap` slot, so handler arg
structs with two `int` fields (`fcntl`, `setpgrp`,
get/setpriority, `ptrace`, `open` crtmode, `mknod` dev,
chown/fchown gid, `getfsstat` flags, `profil`, `quota`,
`shutdown`) misread the second int from the first slot's high
half; those structs now use `long` fields under `__amd64__`
(open's crtmode read 0, so guest-created files were mode 000).
Also: `I_rdev` in inode.h is `u_short` on amd64 so the on-disk
dinode layout (high short of `di_addr[0]`) is preserved despite
the LP64 `dev_t`. The i286 build stays
green throughout (full kernel build after shared-source changes).
Self-hosting with a retargeted Ritchie c0/c1 is the named
follow-on project, not a phase-1 gate.
