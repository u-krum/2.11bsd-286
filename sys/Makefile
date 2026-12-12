# 2.11BSD kernel for the 80286.

CPU ?= 286
ifeq ($(CPU),8086)
OBJROOT = build/i8086
KERNEL = build/I8086.exe
PMOBJ = $(OBJROOT)/ia16/pm8086.o
C1FLAGS = -8086
LDCPU = -8086
LDSEG =
CPUDEF = -DI8086
else
OBJROOT = build
KERNEL = build/I286.exe
PMOBJ = $(OBJROOT)/ia16/pm286.o
C1FLAGS =
LDCPU =
LDSEG = -S 0x18
CPUDEF =
endif

ROOT = ..
CPP = $(ROOT)/cc/cpp/cpp
C0 = $(ROOT)/cc/c0/c0
C1 = $(ROOT)/cc/c1/c1
AS = $(ROOT)/cc/as/as
LD = $(ROOT)/cc/ld/ld
# The kernel is compiled again when its compiler changes.
TOOLS = $(CPP) $(C0) $(C1) $(AS)
GEN = build/gen/param.c build/gen/ioconf.c build/gen/fd.h \
	build/gen/hd.h build/gen/bk.h build/gen/ingres.h \
	build/gen/pty.h build/gen/sl.h build/gen/tb.h build/gen/ne.h \
	build/gen/loop.h build/gen/ether.h build/gen/imp.h \
	build/gen/hy.h
# What every kernel source is compiled with.
KDEFS = -DKERNEL -DINET -Di286 $(CPUDEF)
# The machine layer, in code segment 0 with everything that calls through
# a function pointer (ld refuses one elsewhere: docs/OBJECT.md section 5).
MACHINE_OBJS = $(OBJROOT)/ia16/locore.o $(PMOBJ) $(OBJROOT)/ia16/trap.o \
	$(OBJROOT)/ia16/vm286.o $(OBJROOT)/ia16/machdep.o $(OBJROOT)/ia16/cons.o \
	$(OBJROOT)/ia16/kbd.o $(OBJROOT)/ia16/mem.o $(OBJROOT)/ia16/conf.o \
	$(OBJROOT)/ia16/hd.o $(OBJROOT)/ia16/ata.o $(OBJROOT)/ia16/fd.o \
	$(OBJROOT)/ia16/libkern.o $(OBJROOT)/ia16/netglue.o $(OBJROOT)/ia16/netasm.o \
	$(OBJROOT)/ia16/if_ne.o $(OBJROOT)/ia16/in_cksum.o
# The machine layer's modules that are not in segment 0: the console's
# screen, which makes no call through a pointer.
SCREEN_OBJS = $(OBJROOT)/ia16/vt100.o $(OBJROOT)/ia16/vga.o
# syscalls.c is the calls' names, which nothing in the kernel reads.
KERNEL_SRCS = $(filter-out sys/ingreslock.c sys/sys_net.c sys/syscalls.c,\
	$(wildcard sys/*.c))
# The networking, assembled with -m: it calls through pointers (the
# protocol and interface switches) from whatever code segment it is in
# (docs/OBJECT.md section 5).
NET_SRCS = $(wildcard net/*.c netinet/*.c)
NET_OBJS = $(patsubst %.c,$(OBJROOT)/%.o,$(NET_SRCS))
SOCK_OBJS = $(patsubst %,$(OBJROOT)/sys/%.o,sys_socket uipc_domain uipc_mbuf \
	uipc_proto uipc_socket uipc_socket2 uipc_syscalls uipc_usrreq)
KERNEL_OBJS = $(patsubst sys/%.c,$(OBJROOT)/sys/%.o,$(KERNEL_SRCS)) \
	$(NET_OBJS) $(OBJROOT)/gen/param.o $(OBJROOT)/gen/ioconf.o
# tty_pty.c calls through pointers and is in segment 1, kern_sysctl.c in
# segment 2.
$(NET_OBJS) $(SOCK_OBJS) $(OBJROOT)/sys/tty_pty.o $(OBJROOT)/sys/kern_sysctl.o: \
	MFLAG = -m
# Code segment 1: modules that make no call through a pointer, but for
# those assembled with -m (below).
SEG1 = ufs_alloc ufs_bmap ufs_dsort ufs_fio ufs_inode ufs_namei \
	ufs_syscalls ufs_syscalls2 ufs_subr tty_subr tty_pty tty_tb \
	kern_synch kern_exec kern_exit kern_fork kern_sig kern_sig2 \
	kern_prot kern_prot2 kern_resource kern_time kern_proc kern_acct \
	vm_text vm_proc vm_sched vm_swap quota_kern quota_subr quota_sys \
	quota_ufs subr_rmap sys_pipe subr_log
# Code segment 2: the sockets, the interfaces and routing, the screen, and
# what of the kernel did not fit segment 1; code segment 3: the Internet
# protocols.
SEG2 = $(filter net/%,$(NET_SRCS:.c=)) $(patsubst %,sys/%,uipc_domain \
	uipc_mbuf uipc_proto uipc_socket uipc_socket2 uipc_syscalls \
	uipc_usrreq sys_socket kern_sysctl) ia16/vt100 ia16/vga
SEG3 = $(filter netinet/%,$(NET_SRCS:.c=))
ifeq ($(CPU),8086)
# The 8086's segment 0 holds its own machine layer too: ptrace moves out.
SEG2 += sys/sys_process
endif
ROOTFS = $(OBJROOT)/root.fs
DISK = $(OBJROOT)/hd.raw
ROOTPROTO = ../user/proto.build
ifeq ($(CPU),8086)
ROOTPROTO = $(OBJROOT)/proto8086
USER8086ROOT = ../user/build8086/root
endif
HEADERS = $(wildcard h/*.h ia16/*.h net/*.h netinet/*.h)

.PHONY: build/include

all: header-smoke config

header-smoke: $(GEN) header-deps build/include
	@mkdir -p build
	$(CPP) -P $(KDEFS) -Ibuild/include -I. -Ibuild/gen \
		header-smoke.c build/header-smoke.i
	$(C0) build/header-smoke.i build/header-smoke.1 build/header-smoke.2
	$(C1) build/header-smoke.1 build/header-smoke.2 build/header-smoke.s
	$(AS) -o build/header-smoke.o build/header-smoke.s
	python3 -I $(ROOT)/tools/run286/run286.py \
		--as $(abspath $(AS)) --ld $(abspath $(ROOT)/cc/ld/ld) \
		build/header-smoke.s

header-deps:
	sh header-deps.sh

config: $(GEN)

build/gen/.configured: conf/I286 conf/param.c conf/ioconf.c \
		tools/mkconf.sh tools/confread.sh
	@mkdir -p build/gen
	sh tools/mkconf.sh conf/I286 conf build/gen
	@touch $@

$(GEN): build/gen/.configured

build/gen/vers.c: conf/I286 tools/newvers.sh tools/confread.sh
	@mkdir -p build/gen
	sh tools/newvers.sh conf/I286 build/version $@

$(OBJROOT)/ia16:
	@mkdir -p $@

$(OBJROOT)/ia16/%.o: ia16/%.asm $(AS) | $(OBJROOT)/ia16
	$(CPP) -P $(CPUDEF) $< $(OBJROOT)/ia16/$*.asm
	$(AS) -o $@ $(OBJROOT)/ia16/$*.asm

$(OBJROOT)/ia16/%.o: ia16/%.c $(GEN) $(HEADERS) $(TOOLS) build/include | $(OBJROOT)/ia16
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< $(OBJROOT)/ia16/$*.i
	$(C0) $(OBJROOT)/ia16/$*.i $(OBJROOT)/ia16/$*.1 $(OBJROOT)/ia16/$*.2
	$(C1) $(OBJROOT)/ia16/$*.1 $(OBJROOT)/ia16/$*.2 $(OBJROOT)/ia16/$*.s $(C1FLAGS)
	$(AS) -o $@ $(OBJROOT)/ia16/$*.s

$(OBJROOT)/kernel.recipe: Makefile
	@mkdir -p build
	@mkdir -p $(OBJROOT)
	@printf 'segment %d code\n' 0 1 2 3 > $@
	@for o in $(SEG1); do echo "module $(OBJROOT)/sys/$$o.o 1" >> $@; done
	@for o in $(SEG2); do echo "module $(OBJROOT)/$$o.o 2" >> $@; done
	@for o in $(SEG3); do echo "module $(OBJROOT)/$$o.o 3" >> $@; done

$(OBJROOT)/long.o: $(ROOT)/cc/lib286/long.s $(AS)
	@mkdir -p $(OBJROOT)
	@if [ "$(CPU)" = 8086 ]; then \
		sed 's/^[[:space:]]*cpu[[:space:]]*286/cpu 8086/' $< > $(@:.o=.s); \
	else cp $< $(@:.o=.s); fi
	$(AS) -o $@ $(@:.o=.s)

# The kernel: B286EXE, code segments 0 to 3 and the data segment, with
# the loader's selectors (-S); each code segment must stop short of 64K
# (../tools/segcheck.py), as the programs' do (../tools/ldplace.py).
$(KERNEL): $(MACHINE_OBJS) $(SCREEN_OBJS) $(KERNEL_OBJS) $(OBJROOT)/long.o \
		$(OBJROOT)/kernel.recipe $(LD)
	$(LD) $(LDCPU) -T $(OBJROOT)/kernel.recipe -f image $(LDSEG) -l 0x10000 \
		-e _start -o $@ -m $(OBJROOT)/kernel.map \
		$(MACHINE_OBJS) $(SCREEN_OBJS) $(KERNEL_OBJS) $(OBJROOT)/long.o
	@grep '^segment [0-9]* [a-z]* size' $(OBJROOT)/kernel.map
	@python3 -I $(ROOT)/tools/segcheck.py $(OBJROOT)/kernel.map

kernel: $(KERNEL)

objects: $(KERNEL_OBJS)

$(OBJROOT)/sys:
	@mkdir -p $@

$(OBJROOT)/sys/%.o: sys/%.c $(GEN) $(HEADERS) $(TOOLS) build/include | $(OBJROOT)/sys
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< $(OBJROOT)/sys/$*.i
	$(C0) $(OBJROOT)/sys/$*.i $(OBJROOT)/sys/$*.1 $(OBJROOT)/sys/$*.2
	$(C1) $(OBJROOT)/sys/$*.1 $(OBJROOT)/sys/$*.2 $(OBJROOT)/sys/$*.s $(C1FLAGS)
	$(AS) $(MFLAG) -o $@ $(OBJROOT)/sys/$*.s

$(OBJROOT)/net $(OBJROOT)/netinet:
	@mkdir -p $@

$(NET_OBJS): $(OBJROOT)/%.o: %.c $(GEN) $(HEADERS) $(TOOLS) build/include | \
		$(OBJROOT)/net $(OBJROOT)/netinet
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< $(OBJROOT)/$*.i
	$(C0) $(OBJROOT)/$*.i $(OBJROOT)/$*.1 $(OBJROOT)/$*.2
	$(C1) $(OBJROOT)/$*.1 $(OBJROOT)/$*.2 $(OBJROOT)/$*.s $(C1FLAGS)
	$(AS) $(MFLAG) -o $@ $(OBJROOT)/$*.s

$(OBJROOT)/gen/%.o: build/gen/%.c $(GEN) $(HEADERS) $(TOOLS) build/include
	@mkdir -p $(OBJROOT)/gen
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< $(@:.o=.i)
	$(C0) $(@:.o=.i) $(@:.o=.1) $(@:.o=.2)
	$(C1) $(@:.o=.1) $(@:.o=.2) $(@:.o=.s) $(C1FLAGS)
	$(AS) -o $@ $(@:.o=.s)

build/include:
	@mkdir -p build/include
	@rm -f build/include/sys build/include/machine build/include/net \
		build/include/netinet
	@ln -s ../../net build/include/net
	@ln -s ../../netinet build/include/netinet
	@ln -s ../../h build/include/sys
	@ln -s ../../ia16 build/include/machine

# The root file system (../user builds what goes in it), on a 120MB disk
# whose label (../tools/disklabel.py) makes partition a the root, b swap,
# c the whole of it and d room for another file system. The root is made
# new every time; the disk is made from it only when there is none, and
# keeps what the system writes to it (make disk starts it again).
# The root is 100MB, swap 4MB, and d 16MB.  More inodes than this and
# fsck, in its 64K, needs a scratch file to check the root.
DISKSECTORS = 245760
ROOTBLOCKS = 102400
ROOTINODES = 8192
LABEL = python3 -I $(ROOT)/tools/disklabel.py
PARTITIONS = a:204800:0:2.11BSD b:8192:204800:swap c:245760:0:unused \
	d:32768:212992:2.11BSD
MKDISK = dd if=/dev/zero of=$@ bs=512 count=$(DISKSECTORS) 2>/dev/null && \
	dd if=$(ROOTFS) of=$@ conv=notrunc 2>/dev/null && \
	$(LABEL) $@ $(PARTITIONS)
$(ROOTFS): userland $(KERNEL) $(ROOTPROTO)
	python3 -I $(ROOT)/tools/mkfs211.py $@ $(ROOTBLOCKS) $(ROOTINODES) \
		$(ROOTPROTO)

userland:
ifeq ($(CPU),8086)
	$(MAKE) -C ../user CPU=8086 B=build8086 programs gamedata
else
	$(MAKE) -C ../user
endif

ifeq ($(CPU),8086)
# The full userland: user/proto with the 8086's differences (the 8086
# kernel as /unix, ia16/rc8086 as /etc/rc, the programs from
# user/build8086, and no cctest: its files are the 286 compiler's
# output), then the libraries and headers cc needs (tools/protodev.py),
# then the games (user/proto.games, without hack: user/Makefile).
# userland is a phony prerequisite so the programs exist before the
# proto's paths are taken.
$(ROOTPROTO): ../user/proto ../user/proto.games ia16/rc8086 $(KERNEL) userland
	@mkdir -p $(dir $@) $(USER8086ROOT)/etc
	python3 -I $(ROOT)/tools/mkerrlst.py \
		$(ROOT)/usr.lib/liberrlst/errlst.c $(USER8086ROOT)/etc/syserrlst
	sed -e 's|@R@|$(abspath $(USER8086ROOT))|g' \
		-e 's|@E@|$(abspath $(ROOT))/etc|g' \
		-e 's|/user/build/|/user/build8086/|g' \
		-e 's|^\(/unix[	 ]*f 644 0 0 \).*|\1$(abspath $(KERNEL))|' \
		-e 's|^\(/etc/rc[	 ]*f 755 0 0 \).*|\1$(abspath ia16/rc8086)|' \
		-e '/cctest/d' ../user/proto > $@
	python3 -I $(ROOT)/tools/protodev.py \
		$(abspath ../user/build8086) >> $@
	sed -e 's|@R@|$(abspath $(USER8086ROOT))|g' \
		-e 's|@B@|$(abspath ../user/build8086)|g' \
		-e 's|@T@|$(abspath $(ROOT))|g' \
		-e '/^\/usr\/games\/hack f/d' ../user/proto.games >> $@
endif

# After |: a newer root does not replace a disk that is there.
$(DISK): | $(ROOTFS)
	$(MKDISK)

disk:
	rm -f $(DISK)
	$(MAKE) $(DISK)

# Boot it for use: single-user first, as 2.11BSD comes up; end of file
# (control-D) goes multi-user, where root has no password and the network
# is up (docs/NETWORK.md). NETFLAGS="--net --hostfwd
# tcp:127.0.0.1:2323-:23" lets the host telnet in. The console is the VGA
# screen and the keyboard, in QEMU's window, or with QDISPLAY=curses on
# this terminal; run-serial puts it on this terminal by the serial port
# instead (docs/CONSOLE.md).
NETFLAGS = --net
QDISPLAY = window
ifeq ($(CPU),8086)
# The 8086: its loader in 1MB, and no network (its kernel runs without).
NETFLAGS =
RUNCPU = --8086
endif
RUN = python3 -I $(ROOT)/tools/run286/session.py --image $(KERNEL) \
	$(RUNCPU) --hda $(DISK) $(NETFLAGS) -i
DISKKERNEL = python3 -I $(ROOT)/tools/diskkernel.py
run: $(KERNEL) $(DISK)
	$(LABEL) --if-none $(DISK) $(PARTITIONS)
	@$(DISKKERNEL) --check $(KERNEL) $(DISK)
	$(RUN) --display $(QDISPLAY)

run-serial: $(KERNEL) $(DISK)
	$(LABEL) --if-none $(DISK) $(PARTITIONS)
	@$(DISKKERNEL) --check $(KERNEL) $(DISK)
	$(RUN) --serial

# Make the disk's /unix the kernel just built, keeping the rest of what the
# disk holds (../tools/diskkernel.py); the system must be halted.
install-kernel: $(KERNEL) $(DISK)
	$(LABEL) --if-none $(DISK) $(PARTITIONS)
	$(DISKKERNEL) --install $(KERNEL) $(DISK)

# The boot test: a fresh copy of the root, and the session test.script
# describes, on the console; every answer it expects must come.
TESTDISK = build/test.raw
# A blank floppy for the second drive; after the session the host checks
# what the system wrote to it (../tools/fdcheck.py).
TESTFD = build/test.fd

$(TESTDISK): $(ROOTFS)
	$(MKDISK)

test: $(KERNEL) $(ROOTFS) test.script
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	dd if=/dev/zero of=$(TESTFD) bs=512 count=2880 2>/dev/null
	python3 -I $(ROOT)/tools/run286/session.py --image $(KERNEL) \
		--hda $(TESTDISK) --fdb $(TESTFD) \
		-s test.script -t 180 -w 30 \
		--debug build/test.debug > build/test.out; \
		status=$$?; cat build/test.out; \
		[ $$status = 0 ] || { echo "FAIL: boot test, exit $$status"; \
		exit 1; }
	python3 -I $(ROOT)/tools/fdcheck.py $(TESTFD)
	@echo "boot test passed"

# Always under build/i8086: with OBJROOT's, a bare
# "make test-8086" (no CPU=8086) named a disk the sub-make, building
# for 8086, had no rule for.
TEST8086DISK = build/i8086/test8086.raw

$(TEST8086DISK): $(ROOTFS)
	$(MKDISK)

test-8086:
	$(MAKE) CPU=8086 test-8086-real

test-8086-real: $(KERNEL) $(ROOTFS) ia16/multiuser8086.script
	rm -f $(TEST8086DISK)
	$(MAKE) CPU=8086 $(TEST8086DISK)
	python3 -I $(ROOT)/tools/run286/session.py --8086 \
		--image $(KERNEL) --hda $(TEST8086DISK) \
		-s ia16/multiuser8086.script -t 180 -w 45 \
		--debug $(OBJROOT)/test8086.debug > $(OBJROOT)/test8086.out; \
		status=$$?; cat $(OBJROOT)/test8086.out; \
		[ $$status = 0 ] || { echo "FAIL: 8086 multiuser test, exit $$status"; \
			exit 1; }
	@echo "8086 multiuser test passed"

# The whole userland on the 8086: test.script's session (the commands, the
# editors, compiling, the floppy, multi-user) without its cctest and network
# steps, ia16/test8086.script; then the floppy checked as for test.  Slower
# than test-8086's boot, since the 8086 swaps.
TEST8086FD = build/i8086/test8086.fd

test-8086-full:
	$(MAKE) CPU=8086 test-8086-full-real

test-8086-full-real: $(KERNEL) $(ROOTFS) ia16/test8086.script
	rm -f $(TEST8086DISK)
	$(MAKE) CPU=8086 $(TEST8086DISK)
	dd if=/dev/zero of=$(TEST8086FD) bs=512 count=2880 2>/dev/null
	python3 -I $(ROOT)/tools/run286/session.py --8086 \
		--image $(KERNEL) --hda $(TEST8086DISK) --fdb $(TEST8086FD) \
		-s ia16/test8086.script -t 3000 -w 300 \
		--debug $(OBJROOT)/test8086full.debug \
		> $(OBJROOT)/test8086full.out; \
		status=$$?; cat $(OBJROOT)/test8086full.out; \
		[ $$status = 0 ] || { echo "FAIL: 8086 userland test, exit $$status"; \
			exit 1; }
	python3 -I $(ROOT)/tools/fdcheck.py $(TEST8086FD)
	@echo "8086 userland test passed"

.PHONY: kernel objects userland test-8086 test-8086-real \
	test-8086-full test-8086-full-real

# The VT100 emulator (ia16/vt100.c) on the host, with a screen of the
# host's in place of vga.c.
vttest: build/vttest
	build/vttest

build/vttest: $(ROOT)/tools/vttest/vttest.c $(ROOT)/tools/vttest/param.h \
		ia16/vt100.c ia16/vt.h
	@mkdir -p build
	cc -g -w -std=gnu89 -Wno-return-mismatch -fsanitize=undefined \
		-fno-sanitize-recover=all -I$(ROOT)/tools/vttest -Iia16 \
		-o $@ $(ROOT)/tools/vttest/vttest.c

# The console on the screen: the system booted as it is for use, typed at
# on QEMU's keyboard, and its screen read from the adapter's memory
# (../tools/run286/vgatest.py).
vgatest: $(KERNEL) $(ROOTFS)
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	python3 -I $(ROOT)/tools/run286/vgatest.py --image $(KERNEL) \
		$(RUNCPU) --hda $(TESTDISK) --shot build/vga.png > build/vga.out; \
		status=$$?; cat build/vga.out; \
		[ $$status = 0 ] || { echo "FAIL: console test, exit $$status"; \
		exit 1; }
	@echo "console test passed"

# The network test: the system on QEMU's network with a card, through the
# session net.script describes, with the host at its other end
# (../tools/run286/nettest.py). It reaches nothing outside this machine.
nettest: $(KERNEL) $(ROOTFS) net.script
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	python3 -I $(ROOT)/tools/run286/nettest.py --image $(KERNEL) \
		--hda $(TESTDISK) -s net.script > build/net.out; \
		status=$$?; cat build/net.out; \
		[ $$status = 0 ] || { echo "FAIL: network test, exit $$status"; \
		exit 1; }
	@echo "network test passed"

# unzip(1): on the host against zlib, then in the system, from an archive
# on the second floppy drive (../usr.bin/unzip/test).
unziptest: $(KERNEL) $(ROOTFS)
	python3 -I $(ROOT)/usr.bin/unzip/test/unziptest.py
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	python3 -I $(ROOT)/usr.bin/unzip/test/unziptest.py \
		--image $(KERNEL) --hda $(TESTDISK) > build/unzip.out; \
		status=$$?; cat build/unzip.out; \
		[ $$status = 0 ] || { echo "FAIL: unzip test, exit $$status"; \
		exit 1; }
	@echo "unzip test passed"

# fetch(1) against GitHub: its cryptography against the host's first
# (../usr.bin/fetch/test), then the system, on QEMU's network, copying
# files of FETCHREPO, which fetch.script names.  Unlike nettest, it needs
# the Internet.
FETCHREPO = $(shell git -C $(ROOT) remote get-url origin | \
	sed 's|.*github\.com[:/]||; s|\.git$$||')
fetchtest: $(KERNEL) $(ROOTFS) fetch.script
	python3 -I $(ROOT)/usr.bin/fetch/test/cryptotest.py
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	sed 's|@REPO@|$(FETCHREPO)|g' fetch.script > build/fetch.script
	python3 -I $(ROOT)/tools/run286/session.py --image $(KERNEL) \
		--hda $(TESTDISK) --net -s build/fetch.script -t 180 -w 30 \
		--debug build/fetch.debug > build/fetch.out; \
		status=$$?; cat build/fetch.out; \
		[ $$status = 0 ] || { echo "FAIL: fetch test, exit $$status"; \
		exit 1; }
	@echo "fetch test passed"

# The system fetches this tree, as getsrc does from GitHub but from here,
# unpacks it, and builds from it its own toolchain, each part of which must
# come out as the host built it, and what else a build runs, whose output
# must be the host's too (../tools/selfbuild.sh, ../tools/selfbuild.py).
SELF = build/self
selftest: $(KERNEL) $(ROOTFS) $(ROOT)/tools/selfbuild.py
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	@mkdir -p $(SELF)
	python3 -I $(ROOT)/tools/selfbuild.py --image $(KERNEL) \
		--hda $(TESTDISK) $(SELF) > $(SELF)/out; \
		status=$$?; grep -v warning: $(SELF)/out; \
		[ $$status = 0 ] || { echo "FAIL: self-build, exit $$status"; \
		exit 1; }
	@echo "self-build passed"

# 2.11BSD's own Makefiles, run by the system's make on its copy of this tree,
# build the programs (../tools/makefiles.py).
maketest: $(KERNEL) $(ROOTFS) $(ROOT)/tools/makefiles.py
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	python3 -I $(ROOT)/tools/makefiles.py --image $(KERNEL) \
		--hda $(TESTDISK) build/makefiles
	@echo "Makefile test passed"

sweep: $(GEN)
	python3 -I $(ROOT)/tools/kernsweep.py .

clean:
	rm -rf build

.PHONY: all test vttest vgatest run-serial install-kernel nettest unziptest fetchtest selftest maketest run disk kernel objects config sweep userland \
	header-smoke header-deps clean
