# 2.11BSD kernel for the 80286.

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
KDEFS = -DKERNEL -DINET -Di286
# The machine layer, in code segment 0 with everything that calls through
# a function pointer (ld refuses one elsewhere: docs/OBJECT.md section 5).
MACHINE_OBJS = build/ia16/locore.o build/ia16/pm286.o build/ia16/trap.o \
	build/ia16/vm286.o build/ia16/machdep.o build/ia16/cons.o \
	build/ia16/kbd.o build/ia16/mem.o build/ia16/conf.o \
	build/ia16/hd.o build/ia16/ata.o build/ia16/fd.o \
	build/ia16/libkern.o build/ia16/netglue.o build/ia16/netasm.o \
	build/ia16/if_ne.o build/ia16/in_cksum.o
# The machine layer's modules that are not in segment 0: the console's
# screen, which makes no call through a pointer.
SCREEN_OBJS = build/ia16/vt100.o build/ia16/vga.o
KERNEL = build/I286.exe
# syscalls.c is the calls' names, which nothing in the kernel reads.
KERNEL_SRCS = $(filter-out sys/ingreslock.c sys/sys_net.c sys/syscalls.c,\
	$(wildcard sys/*.c))
# The networking, assembled with -m: it calls through pointers (the
# protocol and interface switches) from whatever code segment it is in
# (docs/OBJECT.md section 5).
NET_SRCS = $(wildcard net/*.c netinet/*.c)
NET_OBJS = $(patsubst %.c,build/%.o,$(NET_SRCS))
SOCK_OBJS = $(patsubst %,build/sys/%.o,sys_socket uipc_domain uipc_mbuf \
	uipc_proto uipc_socket uipc_socket2 uipc_syscalls uipc_usrreq)
KERNEL_OBJS = $(patsubst sys/%.c,build/sys/%.o,$(KERNEL_SRCS)) \
	$(NET_OBJS) build/gen/param.o build/gen/ioconf.o
# tty_pty.c calls through pointers and is in segment 1, kern_sysctl.c in
# segment 2.
$(NET_OBJS) $(SOCK_OBJS) build/sys/tty_pty.o build/sys/kern_sysctl.o: \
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
	uipc_usrreq sys_socket kern_sysctl) $(SCREEN_OBJS:build/%.o=%)
SEG3 = $(filter netinet/%,$(NET_SRCS:.c=))
ROOTFS = build/root.fs
DISK = build/hd.raw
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

build/ia16:
	@mkdir -p $@

build/ia16/%.o: ia16/%.asm $(AS) | build/ia16
	$(AS) -o $@ $<

build/ia16/%.o: ia16/%.c $(GEN) $(HEADERS) $(TOOLS) build/include | build/ia16
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< build/ia16/$*.i
	$(C0) build/ia16/$*.i build/ia16/$*.1 build/ia16/$*.2
	$(C1) build/ia16/$*.1 build/ia16/$*.2 build/ia16/$*.s
	$(AS) -o $@ build/ia16/$*.s

build/I286.recipe: Makefile
	@mkdir -p build
	@printf 'segment %d code\n' 0 1 2 3 > $@
	@for o in $(SEG1); do echo "module build/sys/$$o.o 1" >> $@; done
	@for o in $(SEG2); do echo "module build/$$o.o 2" >> $@; done
	@for o in $(SEG3); do echo "module build/$$o.o 3" >> $@; done

build/long.o: $(ROOT)/cc/lib286/long.s $(AS)
	$(AS) -o $@ $<

# The kernel: B286EXE, code segments 0 to 3 and the data segment, with
# the loader's selectors (-S); each code segment must stop short of 64K
# (../tools/segcheck.py), as the programs' do (../tools/ldplace.py).
$(KERNEL): $(MACHINE_OBJS) $(SCREEN_OBJS) $(KERNEL_OBJS) build/long.o \
		build/I286.recipe $(LD)
	$(LD) -T build/I286.recipe -f image -S 0x18 -l 0x10000 \
		-e _start -o $@ -m build/I286.map \
		$(MACHINE_OBJS) $(SCREEN_OBJS) $(KERNEL_OBJS) build/long.o
	@grep '^segment [0-9]* [a-z]* size' build/I286.map
	@python3 -I $(ROOT)/tools/segcheck.py build/I286.map

kernel: $(KERNEL)

objects: $(KERNEL_OBJS)

build/sys:
	@mkdir -p $@

build/sys/%.o: sys/%.c $(GEN) $(HEADERS) $(TOOLS) build/include | build/sys
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< build/sys/$*.i
	$(C0) build/sys/$*.i build/sys/$*.1 build/sys/$*.2
	$(C1) build/sys/$*.1 build/sys/$*.2 build/sys/$*.s
	$(AS) $(MFLAG) -o $@ build/sys/$*.s

build/net build/netinet:
	@mkdir -p $@

$(NET_OBJS): build/%.o: %.c $(GEN) $(HEADERS) $(TOOLS) build/include | \
		build/net build/netinet
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< build/$*.i
	$(C0) build/$*.i build/$*.1 build/$*.2
	$(C1) build/$*.1 build/$*.2 build/$*.s
	$(AS) $(MFLAG) -o $@ build/$*.s

build/gen/%.o: build/gen/%.c $(GEN) $(HEADERS) $(TOOLS) build/include
	$(CPP) -P $(KDEFS) -Ibuild/include -Ih -I. -Iia16 -Ibuild/gen \
		$< $(@:.o=.i)
	$(C0) $(@:.o=.i) $(@:.o=.1) $(@:.o=.2)
	$(C1) $(@:.o=.1) $(@:.o=.2) $(@:.o=.s)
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
$(ROOTFS): userland $(KERNEL)
	python3 -I $(ROOT)/tools/mkfs211.py $@ $(ROOTBLOCKS) $(ROOTINODES) \
		../user/proto.build

userland:
	$(MAKE) -C ../user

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
RUN = python3 -I $(ROOT)/tools/run286/session.py --image $(KERNEL) \
	--hda $(DISK) $(NETFLAGS) -i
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

test: $(KERNEL) $(ROOTFS) build/test.script
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	dd if=/dev/zero of=$(TESTFD) bs=512 count=2880 2>/dev/null
	python3 -I $(ROOT)/tools/run286/session.py --image $(KERNEL) \
		--hda $(TESTDISK) --fdb $(TESTFD) \
		-s build/test.script -t 180 -w 30 \
		--debug build/test.debug > build/test.out; \
		status=$$?; cat build/test.out; \
		[ $$status = 0 ] || { echo "FAIL: boot test, exit $$status"; \
		exit 1; }
	python3 -I $(ROOT)/tools/fdcheck.py $(TESTFD)
	@echo "boot test passed"

# PCjs's IBM PC AT (docs/PCJS.md), whose AT controller takes a 20MB disk,
# drive type 2: 615 cylinders, 4 heads, 17 sectors.  The root is 14MB,
# swap 4MB, and d the rest.  PCjs is not part of this tree: PCJS says where
# it is checked out.
PCJS = $(abspath $(ROOT)/../pcjs)
PCJSFS = build/pcjs.fs
PCJSDISK = build/pcjs.raw
PCJSSECTORS = 41820
PCJSBLOCKS = 14336
PCJSINODES = 2048
PCJSPARTITIONS = a:28672:0:2.11BSD b:8192:28672:swap c:41820:0:unused \
	d:4956:36864:2.11BSD
MKPCJSDISK = dd if=/dev/zero of=$@ bs=512 count=$(PCJSSECTORS) 2>/dev/null && \
	dd if=$(PCJSFS) of=$@ conv=notrunc 2>/dev/null && \
	$(LABEL) $@ $(PCJSPARTITIONS)
PCJSRUN = PCJS=$(PCJS) python3 -I $(ROOT)/tools/run286/session.py \
	--image $(KERNEL) --pcjs

$(PCJSFS): userland $(KERNEL)
	python3 -I $(ROOT)/tools/mkfs211.py $@ $(PCJSBLOCKS) $(PCJSINODES) \
		../user/proto.build

# As $(DISK): kept, once made (make pcjsdisk starts it again).
$(PCJSDISK): | $(PCJSFS)
	$(MKPCJSDISK)

pcjsdisk:
	rm -f $(PCJSDISK)
	$(MAKE) $(PCJSDISK)

# As install-kernel, on PCjs's disk; QEMU runs the system that does it.
pcjs-install-kernel: $(KERNEL) $(PCJSDISK)
	$(DISKKERNEL) --install $(KERNEL) $(PCJSDISK)

# Boot it on PCjs for use, its console this terminal; Ctrl-A x leaves.
pcjs-serial: $(KERNEL) $(PCJSDISK)
	@$(DISKKERNEL) --check --target pcjs-install-kernel \
		$(KERNEL) $(PCJSDISK)
	PCJS=$(PCJS) python3 -I $(ROOT)/tools/run286/session.py \
		--image $(KERNEL) --pcjs --hda $(PCJSDISK) -i --serial

# Boot it on PCjs in a browser, its console the VGA screen: this serves
# the page until control-C.
PCJSPORT = 8286
pcjs: $(KERNEL) $(PCJSDISK)
	@$(DISKKERNEL) --check --target pcjs-install-kernel \
		$(KERNEL) $(PCJSDISK)
	python3 -I $(ROOT)/tools/pcjs/serve.py --image $(KERNEL) \
		--hda $(PCJSDISK) --pcjs $(PCJS) --port $(PCJSPORT)

# The browser's page and all it asks for, as plain files to put on a web
# server, with a disk made new from the root, not the one pcjs has used.
PCJSSITE = build/pcjs-site
pcjs-site: $(KERNEL) $(PCJSFS)
	rm -f build/pcjs-site.raw
	$(MAKE) build/pcjs-site.raw
	python3 -I $(ROOT)/tools/pcjs/serve.py --image $(KERNEL) \
		--hda build/pcjs-site.raw --pcjs $(PCJS) --export $(PCJSSITE)

build/pcjs-site.raw: | $(PCJSFS)
	$(MKPCJSDISK)

# That, in an nginx image (tools/pcjs/Dockerfile).
DOCKER = docker
PCJSIMAGE = bsd286-pcjs
pcjs-docker: pcjs-site
	$(DOCKER) build -f $(ROOT)/tools/pcjs/Dockerfile -t $(PCJSIMAGE) $(ROOT)

# The boot test on PCjs: test.script with this disk's sizes.
pcjstest: $(KERNEL) $(PCJSFS) build/pcjs.script
	rm -f build/pcjstest.raw
	$(MAKE) build/pcjstest.raw
	dd if=/dev/zero of=build/pcjs.fd bs=512 count=2880 2>/dev/null
	$(PCJSRUN) --hda build/pcjstest.raw --fdb build/pcjs.fd \
		-s build/pcjs.script -t 1800 -w 180 \
		--debug build/pcjs.debug > build/pcjs.out; \
		status=$$?; cat build/pcjs.out; \
		[ $$status = 0 ] || { echo "FAIL: PCjs boot test, exit $$status"; \
		exit 1; }
	python3 -I $(ROOT)/tools/fdcheck.py build/pcjs.fd
	@echo "PCjs boot test passed"

build/pcjstest.raw: | $(PCJSFS)
	$(MKPCJSDISK)

# test.script's @...@ words are what depends on the disk's partitions:
# the records dd reads from the root, swap's size and offset, and d's
# size in 1K blocks.
build/pcjs.script: test.script Makefile
	@mkdir -p build
	sed 's|@ROOTRECS@|1194\\+1|g; s|@SWAP@|8192 +28672|; s|@DBLOCKS@|2478|; \
		s|@SYSTEST@| disk 28672 8192 4956|' test.script > $@

build/test.script: test.script Makefile
	@mkdir -p build
	sed 's|@ROOTRECS@|8533\\+1|g; s|@SWAP@|8192 +204800|; s|@DBLOCKS@|16384|; \
		s|@SYSTEST@||' test.script > $@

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
		--hda $(TESTDISK) --shot build/vga.png > build/vga.out; \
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

# dpak: crypto.c on the host against hashlib and openssl, then the system,
# with a signed catalog of the test's own on the second floppy drive
# (../usr.bin/dpak/test). It needs no network.
dpaktest: $(KERNEL) $(ROOTFS)
	python3 -I $(ROOT)/usr.bin/dpak/test/dpaktests.py
	rm -f $(TESTDISK)
	$(MAKE) $(TESTDISK)
	python3 -I $(ROOT)/usr.bin/dpak/test/dpaktests.py \
		--image $(KERNEL) --hda $(TESTDISK) > build/dpak.out; \
		status=$$?; cat build/dpak.out; \
		[ $$status = 0 ] || { echo "FAIL: dpak test, exit $$status"; \
		exit 1; }
	@echo "dpak test passed"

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

.PHONY: all test pcjs pcjs-site pcjs-docker pcjstest pcjs-serial pcjsdisk pcjs-install-kernel vttest vgatest run-serial install-kernel nettest unziptest dpaktest fetchtest selftest maketest run disk kernel objects config sweep userland \
	header-smoke header-deps clean
